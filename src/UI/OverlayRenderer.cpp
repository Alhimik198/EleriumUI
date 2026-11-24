#include "UI/OverlayRenderer.h"
#include "API/EleriumApiServer.h"
#include "Core/Config.h"
#include "Core/PatchGuard.h"
#include "Core/PerfMonitor.h"
#include "Game/CombatTracker.h"
#include "Game/CompassTracker.h"
#include "Game/GameTelemetry.h"
#include "Game/ProfileAutoSwitcher.h"
#include "Game/VanillaHudSuppressor.h"
#include "HUD/HudCanvasRenderer.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/TextureManager.h"
#include "HUD/WorldHudRenderer.h"
#include "UI/EditorWindow.h"
#include "UI/FastImGuiDX11.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Elerium::UI
{
	OverlayRenderer* OverlayRenderer::GetSingleton()
	{
		static OverlayRenderer instance;
		return &instance;
	}

	OverlayRenderer::ScopedContext::ScopedContext(ImGuiContext* a_ours)
	{
		if (!a_ours) return;
		previous_ = ImGui::GetCurrentContext();
		if (previous_ != a_ours) {
			ImGui::SetCurrentContext(a_ours);
			switched_ = true;
		}
	}

	OverlayRenderer::ScopedContext::~ScopedContext()
	{
		if (switched_) {
			ImGui::SetCurrentContext(previous_);
		}
	}

	void OverlayRenderer::Install()
	{
		if (hookInstalled_) return;
		try {
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(75461, 77246), 0x9 };
			if (!Core::IsRelCallSite(target.address())) {
				logger::error("[OverlayRenderer] Renderer::End+0x9 is not a valid CALL on this build; overlay disabled.");
				return;
			}
			EndFrameHook::orig = SKSE::GetTrampoline().write_call<5>(target.address(), EndFrameHook::thunk);
			hookInstalled_ = true;
			logger::info("[OverlayRenderer] Hooked BSGraphics::Renderer::End+0x9 (0x{:X}).", target.address());
		} catch (const std::exception& e) {
			logger::error("[OverlayRenderer] Install exception: {}", e.what());
		}
	}

	void OverlayRenderer::SetEditorOpen(bool a_open)
	{
		const bool wasOpen = editorOpen_.exchange(a_open, std::memory_order_release);
		pendingWheel_.store(0.0f, std::memory_order_release);
		if (wasOpen && !a_open) {
			if (imguiInitialized_) {
				saveIniRequested_.store(true, std::memory_order_release);
			}
			Core::ConfigManager::GetSingleton()->FlushIfDirty();
			HUD::HudLayoutEngine::GetSingleton()->FlushPresetIfDirty();
		}
	}

	void OverlayRenderer::AddMouseWheel(float a_delta)
	{
		float expected = pendingWheel_.load(std::memory_order_relaxed);
		while (!pendingWheel_.compare_exchange_weak(expected, expected + a_delta, std::memory_order_relaxed)) {
		}
	}

	void OverlayRenderer::LockGameControls(bool a_lock)
	{
		auto* cm = RE::ControlMap::GetSingleton();
		if (!cm) return;

		using UEFlag = RE::UserEvents::USER_EVENT_FLAG;
		constexpr std::uint32_t kBlockMask =
			static_cast<std::uint32_t>(UEFlag::kMovement) |
			static_cast<std::uint32_t>(UEFlag::kLooking) |
			static_cast<std::uint32_t>(UEFlag::kActivate) |
			static_cast<std::uint32_t>(UEFlag::kMenu) |
			static_cast<std::uint32_t>(UEFlag::kConsole) |
			static_cast<std::uint32_t>(UEFlag::kPOVSwitch) |
			static_cast<std::uint32_t>(UEFlag::kFighting) |
			static_cast<std::uint32_t>(UEFlag::kSneaking) |
			static_cast<std::uint32_t>(UEFlag::kMainFour) |
			static_cast<std::uint32_t>(UEFlag::kWheelZoom) |
			static_cast<std::uint32_t>(UEFlag::kJumping);

		if (a_lock) {
			const auto enabled = cm->GetRuntimeData().enabledControls.underlying();
			const auto toDisable = enabled & kBlockMask;
			if (toDisable != 0) {
				cm->ToggleControls(static_cast<UEFlag>(toDisable), false, true);
				disabledControlFlags_ |= toDisable;
			}
		} else if (disabledControlFlags_ != 0) {
			cm->ToggleControls(static_cast<UEFlag>(disabledControlFlags_), true, true);
			disabledControlFlags_ = 0;
		}
	}

	void OverlayRenderer::ResetGameControlsOnLoad()
	{
		editorOpen_.store(false, std::memory_order_release);
		pendingWheel_.store(0.0f, std::memory_order_release);
		disabledControlFlags_ = 0;
	}

	void OverlayRenderer::ResetRendererCaches()
	{
		cachedRtvPtr_ = nullptr;
		cachedRtvW_ = 0;
		cachedRtvH_ = 0;
	}

	void OverlayRenderer::SaveUiIniAsync()
	{
		if (uiIniPath_.empty()) return;
		std::size_t len = 0;
		const char* data = ImGui::SaveIniSettingsToMemory(&len);
		if (!data || len == 0) return;

		std::thread([path = uiIniPath_, text = std::string(data, len)]() {
			static std::mutex s_writeMutex;
			std::scoped_lock  lk(s_writeMutex);
			FormUtils::WriteTextFileAtomic(path, text);
		}).detach();
	}

	bool OverlayRenderer::InitImGui()
	{
		if (imguiInitialized_) return true;

		auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
		if (!data) return false;

		device_ = reinterpret_cast<ID3D11Device*>(data->forwarder);
		context_ = reinterpret_cast<ID3D11DeviceContext*>(data->context);
		hwnd_ = reinterpret_cast<HWND>(data->renderWindows[0].hWnd);
		if (!device_ || !context_ || !hwnd_) return false;

		IMGUI_CHECKVERSION();
		imguiContext_ = ImGui::CreateContext();
		ScopedContext ctx(imguiContext_);

		ImGuiIO& io = ImGui::GetIO();
		static std::string s_uiIniPath;
		{
			const auto uiIniFs = std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "EleriumUI_UI.ini";
			std::error_code ec;
			if (uiIniFs.has_parent_path()) {
				std::filesystem::create_directories(uiIniFs.parent_path(), ec);
			}
			s_uiIniPath = FormUtils::PathToUtf8(uiIniFs);
			uiIniPath_ = uiIniFs;
			io.IniFilename = nullptr;
			if (std::filesystem::exists(uiIniFs, ec)) {
				ImGui::LoadIniSettingsFromDisk(s_uiIniPath.c_str());
			}
		}
		io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

		constexpr const char* fontPath = "C:\\Windows\\Fonts\\segoeui.ttf";
		constexpr const char* symFontPath = "C:\\Windows\\Fonts\\seguisym.ttf";
		const float uiScale = std::clamp(Core::ConfigManager::GetSingleton()->Get().uiScale, 0.6f, 2.5f);
		std::error_code ec;
		if (std::filesystem::exists(fontPath, ec)) {
			io.Fonts->AddFontFromFileTTF(fontPath, 17.5f * uiScale, nullptr, io.Fonts->GetGlyphRangesCyrillic());
			if (std::filesystem::exists(symFontPath, ec)) {
				static constexpr ImWchar kSymbolRanges[] = {
					0x2190, 0x21FF,
					0x25A0, 0x26FF,
					0
				};
				ImFontConfig symCfg;
				symCfg.MergeMode = true;
				symCfg.PixelSnapH = true;
				io.Fonts->AddFontFromFileTTF(symFontPath, 17.0f * uiScale, &symCfg, kSymbolRanges);
			}
		} else {
			io.Fonts->AddFontDefault();
			io.FontGlobalScale = uiScale;
		}

		Theme::ApplyEleriumStyle(ImGui::GetStyle());
		if (std::abs(uiScale - 1.0f) > 0.01f) {
			ImGui::GetStyle().ScaleAllSizes(uiScale);
		}

		if (!ImGui_ImplWin32_Init(hwnd_) || !FastImGuiDX11::Init(device_, context_)) {
			logger::error("[OverlayRenderer] ImGui backend init failed.");
			return false;
		}

		HUD::TextureManager::GetSingleton()->Initialize(device_);

		if (!origWndProc_) {
			origWndProc_ = reinterpret_cast<WNDPROC>(
				::SetWindowLongPtrW(hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WndProcHook)));
		}

		lastRenderTp_ = std::chrono::steady_clock::now();
		lastHookTp_ = lastRenderTp_;
		imguiInitialized_ = true;
		logger::info("[OverlayRenderer] ImGui initialized ({}x{}).",
			data->renderWindows[0].windowWidth, data->renderWindows[0].windowHeight);
		return true;
	}

	void OverlayRenderer::RenderFrame(bool a_editorOpen, bool a_hudEnabled)
	{
		if (!imguiInitialized_ || !context_) return;

		const auto t0 = std::chrono::steady_clock::now();
		const float dt = std::clamp(
			std::chrono::duration<float>(t0 - lastRenderTp_).count(), 0.0001f, 0.10f);
		lastRenderTp_ = t0;

		UINT width = cachedRtvW_;
		UINT height = cachedRtvH_;
		if (width == 0 || height == 0) {
			if (auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton(); data) {
				width = static_cast<UINT>(data->renderWindows[0].windowWidth);
				height = static_cast<UINT>(data->renderWindows[0].windowHeight);
			}
		}
		if (width == 0 || height == 0) return;
		targetWidth_ = width;
		targetHeight_ = height;

		const auto& snap = Game::GameTelemetry::GetSingleton()->GetLatestSnapshot();

		// Skip rendering if only passive HUD is active while inside loading/main menu
		if (!a_editorOpen && (!a_hudEnabled || !snap.inGame)) {
			return;
		}

		std::uint64_t dx11Us = 0;
		std::uint64_t worldHudUs = 0;
		std::uint64_t canvasHudUs = 0;
		std::uint64_t editorUs = 0;
		int           vtxCount = 0;
		int           cmdCount = 0;
		int           activeWorldBars = 0;
		int           activeDamagePopups = 0;

		{
			ScopedContext ctx(imguiContext_);
			ImGuiIO&      io = ImGui::GetIO();

			const bool hasFocus = a_editorOpen ? (::GetForegroundWindow() == hwnd_) : false;
			io.MouseDrawCursor = a_editorOpen;

			FastImGuiDX11::NewFrame();
			ImGui_ImplWin32_NewFrame();
			io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));

			if (a_editorOpen && hasFocus) {
				POINT cursor{};
				RECT  client{};
				if (::GetCursorPos(&cursor) && ::ScreenToClient(hwnd_, &cursor) && ::GetClientRect(hwnd_, &client)) {
					const float clientW = static_cast<float>(client.right - client.left);
					const float clientH = static_cast<float>(client.bottom - client.top);
					if (clientW > 0.0f && clientH > 0.0f) {
						io.AddMousePosEvent(
							static_cast<float>(cursor.x) * (static_cast<float>(width) / clientW),
							static_cast<float>(cursor.y) * (static_cast<float>(height) / clientH));
					}
				}
				const bool swapped = ::GetSystemMetrics(SM_SWAPBUTTON) != 0;
				const int  vkPrimary = swapped ? VK_RBUTTON : VK_LBUTTON;
				const int  vkSecondary = swapped ? VK_LBUTTON : VK_RBUTTON;
				io.AddMouseButtonEvent(0, (::GetAsyncKeyState(vkPrimary) & 0x8000) != 0);
				io.AddMouseButtonEvent(1, (::GetAsyncKeyState(vkSecondary) & 0x8000) != 0);
				io.AddMouseButtonEvent(2, (::GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0);

				const float wheel = pendingWheel_.exchange(0.0f, std::memory_order_relaxed);
				if (wheel != 0.0f) io.AddMouseWheelEvent(0.0f, wheel);
			} else {
				pendingWheel_.store(0.0f, std::memory_order_relaxed);
				io.AddMouseButtonEvent(0, false);
				io.AddMouseButtonEvent(1, false);
				io.AddMouseButtonEvent(2, false);
			}

			ImGui::NewFrame();

			auto* engine = HUD::HudLayoutEngine::GetSingleton();
			const auto pub = engine->GetPublished();
			const bool preview = a_editorOpen && engine->IsPreviewMode();

			if (a_editorOpen) {
				const auto et0 = std::chrono::steady_clock::now();
				EditorWindow::GetSingleton()->Render();
				editorUs = static_cast<std::uint64_t>(
					std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - et0).count());
			}
			const bool canDrag = a_editorOpen && !EditorWindow::GetSingleton()->ShouldSuppressCanvasDrag();
			if (a_hudEnabled || a_editorOpen) {
				if (pub) {
					const auto wt0 = std::chrono::steady_clock::now();
					HUD::WorldHudRenderer::GetSingleton()->Render(
						ImGui::GetBackgroundDrawList(), snap, pub->preset.worldHud,
						io.DisplaySize, dt, preview, activeWorldBars, activeDamagePopups);
					worldHudUs = static_cast<std::uint64_t>(
						std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - wt0).count());
				}
				const auto ct0 = std::chrono::steady_clock::now();
				HUD::HudCanvasRenderer::GetSingleton()->Render(snap, io.DisplaySize, dt, a_editorOpen, canDrag);
				canvasHudUs = static_cast<std::uint64_t>(
					std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - ct0).count());
			}

			ImGui::Render();

			if (io.WantSaveIniSettings || saveIniRequested_.exchange(false, std::memory_order_acq_rel)) {
				io.WantSaveIniSettings = false;
				SaveUiIniAsync();
			}

			const auto* drawData = ImGui::GetDrawData();
			if (drawData && drawData->TotalVtxCount > 0) {
				vtxCount = drawData->TotalVtxCount;
				for (int i = 0; i < drawData->CmdListsCount; ++i) {
					cmdCount += drawData->CmdLists[i]->CmdBuffer.Size;
				}
				const auto dt0 = std::chrono::steady_clock::now();

				ID3D11RenderTargetView* boundRTV = nullptr;
				ID3D11DepthStencilView* boundDSV = nullptr;
				context_->OMGetRenderTargets(1, &boundRTV, &boundDSV);

				bool                    usedFallbackRTV = false;
				ID3D11RenderTargetView* fallbackRTV = nullptr;
				if (!boundRTV) {
					if (auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton(); data) {
						fallbackRTV = reinterpret_cast<ID3D11RenderTargetView*>(data->renderWindows[0].renderView);
					}
					if (fallbackRTV) {
						usedFallbackRTV = true;
						context_->OMSetRenderTargets(1, &fallbackRTV, nullptr);
					}
				}

				if (auto* rtvForSize = boundRTV ? boundRTV : fallbackRTV; rtvForSize) {
					if (rtvForSize != cachedRtvPtr_ || cachedRtvW_ == 0 || cachedRtvH_ == 0) {
						ID3D11Resource* resource = nullptr;
						rtvForSize->GetResource(&resource);
						if (resource) {
							ID3D11Texture2D* tex = nullptr;
							if (SUCCEEDED(resource->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&tex))) && tex) {
								D3D11_TEXTURE2D_DESC desc{};
								tex->GetDesc(&desc);
								if (desc.Width > 0 && desc.Height > 0) {
									cachedRtvPtr_ = rtvForSize;
									cachedRtvW_ = desc.Width;
									cachedRtvH_ = desc.Height;
								}
								tex->Release();
							}
							resource->Release();
						}
					}

					FastImGuiDX11::RenderDrawData(const_cast<ImDrawData*>(drawData));

					if (usedFallbackRTV) {
						if (boundRTV) context_->OMSetRenderTargets(1, &boundRTV, boundDSV);
						else context_->OMSetRenderTargets(0, nullptr, nullptr);
					}
				}

				if (boundRTV) boundRTV->Release();
				if (boundDSV) boundDSV->Release();

				dx11Us = static_cast<std::uint64_t>(
					std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - dt0).count());
			}
		}

		const auto totalUs = lastTelemetryUs_ + static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
		auto* pm = Core::PerfMonitor::GetSingleton();
		pm->RecordStageTimings(lastTelemetryUs_, worldHudUs, canvasHudUs, editorUs, activeWorldBars, activeDamagePopups);
		pm->RecordEndFrame(totalUs, dx11Us, vtxCount, cmdCount);
	}

	void OverlayRenderer::EndFrameHook::thunk(std::uint32_t a_windowID)
	{
		Core::PerfMonitor::GetSingleton()->OnFrameTick();
		Core::ConfigManager::GetSingleton()->MaybeAutoSave();
		HUD::HudLayoutEngine::GetSingleton()->MaybeAutoSavePreset();

		auto*      self = GetSingleton();
		const bool editorOpen = self->IsEditorOpen();
		const bool hudEnabled = Core::ConfigManager::GetSingleton()->IsHudEnabledFast();

		// Lock-free fast exit when completely disabled
		if (!editorOpen && !hudEnabled) {
			Game::VanillaHudSuppressor::GetSingleton()->ApplyOnMainThread({}, false);
			if (self->imguiInitialized_ && self->saveIniRequested_.exchange(false, std::memory_order_acq_rel) && self->imguiContext_) {
				ScopedContext ctx(self->imguiContext_);
				self->SaveUiIniAsync();
			}
			orig(a_windowID);
			return;
		}

		// Sync vanilla HUD visibility and gather telemetry + combat world data on main/render thread
		const auto hookNow = std::chrono::steady_clock::now();
		const float dt = self->lastHookTp_.time_since_epoch().count() > 0
		                     ? std::clamp(std::chrono::duration<float>(hookNow - self->lastHookTp_).count(), 0.0001f, 0.10f)
		                     : 0.016f;
		self->lastHookTp_ = hookNow;

		const auto tel0 = std::chrono::steady_clock::now();
		auto*      engine = HUD::HudLayoutEngine::GetSingleton();
		const auto pub = engine->GetPublished();
		if (pub) {
			Game::VanillaHudSuppressor::GetSingleton()->ApplyOnMainThread(pub->preset.vanillaHud, hudEnabled);
			auto* tel = Game::GameTelemetry::GetSingleton();
			tel->CollectOnMainThread(pub->preset, editorOpen);
			const auto& snap = tel->GetLatestSnapshot();
			Game::CombatTracker::GetSingleton()->UpdateOnMainThread(
				dt, pub->preset.worldHud, snap.targetFormId, snap.inGame, snap.isPaused,
				pub->needsWorldActors, pub->needsCompanions, pub->needsBoss);
			Game::CompassTracker::GetSingleton()->UpdateOnMainThread(
				pub->activeCompassOpts, snap.inGame, pub->needsCompass);
			Game::ProfileAutoSwitcher::GetSingleton()->UpdateOnMainThread(dt, snap, editorOpen);
			API::EleriumApiServer::GetSingleton()->TickDemoWidget(dt);
		}
		self->lastTelemetryUs_ = static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tel0).count());

		try {
			if (!self->imguiInitialized_) {
				self->InitImGui();
			}
			if (self->imguiInitialized_) {
				self->RenderFrame(editorOpen, hudEnabled);
			}
		} catch (const std::exception& e) {
			logger::error("[OverlayRenderer] Render exception: {}", e.what());
		} catch (...) {
		}

		orig(a_windowID);
	}

	LRESULT CALLBACK OverlayRenderer::WndProcHook(HWND a_hwnd, UINT a_msg, WPARAM a_wParam, LPARAM a_lParam)
	{
		auto* self = GetSingleton();

		if (self->imguiInitialized_ && self->editorOpen_.load(std::memory_order_acquire)) {
			if (a_msg == WM_MOUSEWHEEL || a_msg == WM_MOUSEHWHEEL) {
				return TRUE;
			}
			{
				ScopedContext ctx(self->imguiContext_);
				if (ImGui_ImplWin32_WndProcHandler(a_hwnd, a_msg, a_wParam, a_lParam)) {
					return TRUE;
				}
			}
			switch (a_msg) {
			case WM_MOUSEMOVE:
			case WM_LBUTTONDOWN:
			case WM_LBUTTONUP:
			case WM_LBUTTONDBLCLK:
			case WM_RBUTTONDOWN:
			case WM_RBUTTONUP:
			case WM_MBUTTONDOWN:
			case WM_MBUTTONUP:
			case WM_CHAR:
			case WM_KEYDOWN:
			case WM_KEYUP:
				return TRUE;
			default:
				break;
			}
		}

		if (a_msg == WM_KILLFOCUS && self->imguiInitialized_) {
			ScopedContext ctx(self->imguiContext_);
			ImGui::GetIO().ClearInputKeys();
		}

		return ::CallWindowProcW(origWndProc_, a_hwnd, a_msg, a_wParam, a_lParam);
	}
}
