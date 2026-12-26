#include "Game/MagicModel.h"
#include "Utils/ThreadLog.h"
#include "Utils/GpuGraveyard.h"
#include "Game/AlchemyModel.h"
#include "Game/TrueHudBridge.h"
#include "Game/InventoryModel.h"
#include "UI/MenuSkin.h"
#include "UI/LootPanel.h"
#include "UI/OverlayRenderer.h"
#include <imgui_internal.h>
#include "UI/InventoryMenu.h"
#include "UI/TweenWindow.h"
#include "UI/UiItems.h"
#include "HUD/ItemCapture.h"
#include "UI/InventoryWindow.h"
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
#include "UI/SetupWizard.h"
#include "UI/FastImGuiDX11.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Elerium::UI
{
	OverlayRenderer* OverlayRenderer::GetSingleton()
	{
		static OverlayRenderer instance;
		return &instance;
	}

	OverlayRenderer::ScopedContext::ScopedContext(ImGuiContext* a_ours, int a_waitMs)
	{
		if (!a_ours) return;
		static auto* s_mtx = new std::recursive_timed_mutex;  // never destroyed: used up to the process' end
		lock_ = std::unique_lock(*s_mtx, std::defer_lock);
		if (a_waitMs < 0) lock_.lock();
		else if (!lock_.try_lock_for(std::chrono::milliseconds(a_waitMs))) return;
		ok_ = true;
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

	bool OverlayRenderer::GameMessageBoxUp() noexcept
	{
		// a script's message box, a mod's list / wheel / text entry, a book or container a script opened...
		if (InventoryMenu::OtherMenuOnTop()) return true;
		auto* ui = RE::UI::GetSingleton();
		return ui && ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME);
	}

	void OverlayRenderer::SetSetupOpen(bool a_open)
	{
		const bool wasOpen = setupOpen_.exchange(a_open, std::memory_order_acq_rel);
		pendingWheel_.store(0.0f, std::memory_order_release);
		if (wasOpen && !a_open && imguiInitialized_) {
			saveIniRequested_.store(true, std::memory_order_release);
		}
	}

	void OverlayRenderer::SetInventoryOpen(bool a_open)
	{
		const bool wasOpen = inventoryOpen_.exchange(a_open, std::memory_order_acq_rel);
		pendingWheel_.store(0.0f, std::memory_order_release);
		if (wasOpen && !a_open && imguiInitialized_) {
			saveIniRequested_.store(true, std::memory_order_release);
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
		inventoryOpen_.store(false, std::memory_order_release);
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
			static auto* s_writeMutex = new std::mutex;  // never destroyed: a write may still run at exit
			std::scoped_lock lk(*s_writeMutex);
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
			const auto uiIniFs = UserFiles::Find("EleriumUI_UI.ini");
			std::error_code ec;
			s_uiIniPath = FormUtils::PathToUtf8(uiIniFs);
			uiIniPath_ = UserFiles::Own("EleriumUI_UI.ini");
			io.IniFilename = nullptr;
			if (std::filesystem::exists(uiIniFs, ec)) {
				ImGui::LoadIniSettingsFromDisk(s_uiIniPath.c_str());
			}
		}
		io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
		// letters are added to the font picture as they are first seen; one that starts small is made anew, twice
		// the size and all of it sent to the card, in the middle of play
		io.Fonts->TexMinWidth = 1024;
		io.Fonts->TexMinHeight = 1024;

		// the system font folder: Windows is not always on C: (ImGui opens UTF-8 paths as wide on Windows)
		const std::filesystem::path fontDir = [] {
			wchar_t win[MAX_PATH]{};
			const UINT n = ::GetWindowsDirectoryW(win, MAX_PATH);
			return (n > 0 && n < MAX_PATH ? std::filesystem::path(win) : std::filesystem::path(L"C:\\Windows")) / L"Fonts";
		}();
		auto font = [&](const char* a_file) { return FormUtils::PathToUtf8(fontDir / a_file); };
		const std::string fontPathS = font("segoeui.ttf");
		const std::string symFontPathS = font("seguisym.ttf");
		const char* fontPath = fontPathS.c_str();
		const char* symFontPath = symFontPathS.c_str();
		const float uiScale = std::clamp(Core::ConfigManager::GetSingleton()->Get().uiScale, 0.6f, 2.5f);
		std::error_code ec;
		if (std::filesystem::exists(fontDir / L"segoeui.ttf", ec)) {
			static constexpr ImWchar kTextRanges[] = {
				0x0020, 0x00FF,  // Latin + Latin-1
				0x0100, 0x017F,  // Latin Extended-A
				0x0370, 0x03FF,  // Greek
				0x0400, 0x052F,  // Cyrillic + supplement
				0x2000, 0x206F,  // punctuation: dashes, quotes, ellipsis
				0x20A0, 0x20CF,  // currency
				0x2100, 0x214F,  // letterlike (No.)
				0x2DE0, 0x2DFF, 0xA640, 0xA69F,
				0
			};
			textFont_ = io.Fonts->AddFontFromFileTTF(fontPath, kTextSize * uiScale, nullptr, kTextRanges) != nullptr;
			if (std::filesystem::exists(fontDir / L"seguisym.ttf", ec)) {
				static constexpr ImWchar kSymbolRanges[] = {
					0x2190, 0x21FF,
					0x2200, 0x22FF,  // math (×, ±, ≤)
					0x2300, 0x23FF,  // technical (⌂, ⏵)
					0x25A0, 0x26FF,
					0x2700, 0x27BF,  // dingbats (✕, ✓, ✦)
					0x2B00, 0x2BFF,  // arrows / stars
					0
				};
				ImFontConfig symCfg;
				symCfg.MergeMode = true;
				symCfg.PixelSnapH = true;
				io.Fonts->AddFontFromFileTTF(symFontPath, 17.0f * uiScale, &symCfg, kSymbolRanges);
			}
			// Chinese / Japanese / Korean names and translations: merged fallbacks without ranges. The atlas is
			// dynamic (the backend has RendererHasTextures), so only the glyphs actually drawn are rasterised.
			// The first merged font that has a glyph draws it, so the UI language's own font goes first: kanji
			// drawn by a Chinese font look wrong to a Japanese reader, and so on. One font per group (the first
			// that exists); a language change takes effect for this on the next start.
			using Group = std::array<const char*, 3>;
			static constexpr Group kSimplified{ "msyh.ttc", "simsun.ttc", nullptr };     // YaHei, SimSun
			static constexpr Group kTraditional{ "msjh.ttc", "mingliu.ttc", nullptr };   // JhengHei, MingLiU
			static constexpr Group kJapanese{ "YuGothM.ttc", "meiryo.ttc", "msgothic.ttc" };
			static constexpr Group kKorean{ "malgun.ttf", "gulim.ttc", nullptr };
			const std::string lang = Core::ConfigManager::GetSingleton()->Get().language;
			std::vector<const Group*> order;
			if (lang == "ja") order = { &kJapanese, &kSimplified, &kKorean };
			else if (lang == "zh_tw" || lang == "zh_hk") order = { &kTraditional, &kSimplified, &kJapanese, &kKorean };
			else if (lang == "ko") order = { &kKorean, &kSimplified, &kJapanese };
			else order = { &kSimplified, &kKorean };
			for (const Group* g : order) {
				for (const char* cjk : *g) {
					if (!cjk || !std::filesystem::exists(fontDir / cjk, ec)) continue;
					ImFontConfig cjkCfg;
					cjkCfg.MergeMode = true;
					cjkCfg.PixelSnapH = true;
					if (io.Fonts->AddFontFromFileTTF(font(cjk).c_str(), kTextSize * uiScale, &cjkCfg)) break;
				}
			}
		} else {
			io.Fonts->AddFontDefault();
			io.FontGlobalScale = uiScale;
		}

		Theme::SetPalette(Core::ConfigManager::GetSingleton()->Get().uiTheme == 1 ? Theme::Palette::Slate : Theme::Palette::Hearth);
		Theme::ApplyEleriumStyle(ImGui::GetStyle());
		MenuSkinManager::GetSingleton()->Init();
		HUD::TextureManager::GetSingleton()->SetIconPack(Core::ConfigManager::GetSingleton()->Get().iconPack);
		if (std::abs(uiScale - 1.0f) > 0.01f) {
			ImGui::GetStyle().ScaleAllSizes(uiScale);
		}

		if (!ImGui_ImplWin32_Init(hwnd_) || !FastImGuiDX11::Init(device_, context_)) {
			logger::error("[OverlayRenderer] ImGui backend init failed.");
			return false;
		}

		HUD::TextureManager::GetSingleton()->Initialize(device_);

		if (!origWndProc_.load(std::memory_order_acquire)) {
			// the old procedure is known before ours is in: a message may reach ours at once (main thread)
			origWndProc_.store(reinterpret_cast<WNDPROC>(::GetWindowLongPtrW(hwnd_, GWLP_WNDPROC)), std::memory_order_release);
			const auto prev = reinterpret_cast<WNDPROC>(::SetWindowLongPtrW(hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WndProcHook)));
			if (prev) origWndProc_.store(prev, std::memory_order_release);
		}

		lastRenderTp_ = std::chrono::steady_clock::now();
		lastHookTp_ = lastRenderTp_;
		imguiInitialized_ = true;
		logger::info("[OverlayRenderer] ImGui initialized ({}x{}).",
			data->renderWindows[0].windowWidth, data->renderWindows[0].windowHeight);
		return true;
	}

	void OverlayRenderer::RenderFrame(bool a_editorOpen, bool a_hudEnabled, bool a_mainThread)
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
		Utils::LogThreadOnce(snap.inGame ? "the overlay frame (in game)" : "the overlay frame (main menu / loading)");
		// off the main thread the inventory, the loot list and the HUD are not drawn: they read the game
		const bool  inventoryOpen = a_mainThread && IsInventoryOpen();
		const bool  setupOpen = IsSetupOpen();
		// as IsInteractive(): a window over ours (a script's box, a mod's list) has the pointer, not us
		const bool  interactive = a_editorOpen || setupOpen || (inventoryOpen && !GameMessageBoxUp());

		// the inventory / magic snapshots the UI thread rebuilds: this frame draws from pinned copies
		// (only on the main thread, where they are drawn: the pins follow one thread)
		if (a_mainThread) {
			Game::InventoryModel::GetSingleton()->PinForRender();
			Game::MagicModel::GetSingleton()->PinForRender();
			Game::AlchemyModel::GetSingleton()->PinForRender();
		}
		const auto lt0 = std::chrono::steady_clock::now();
		const bool lootShown = a_mainThread && !interactive && !inventoryOpen && snap.inGame && LootPanel::GetSingleton()->Update(dt);  // never under our window
		std::uint64_t lootUs = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - lt0).count());

		// Skip rendering if only passive HUD is active while inside loading/main menu
		if (!interactive && !lootShown && (!a_hudEnabled || !snap.inGame || !a_mainThread)) {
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

			const bool hasFocus = interactive ? (::GetForegroundWindow() == hwnd_) : false;
			io.MouseDrawCursor = interactive;
			// Our windows get the keys only while they are up. One closed by a key down (Tab, Esc, E)
			// never sees that key go up, and ImGui would keep it held: a held Tab cycled the focus through
			// every widget the next time a window was up. A fresh key state each time ours opens or closes.
			if (static bool s_wasInteractive = false; std::exchange(s_wasInteractive, interactive) != interactive) {
				io.ClearInputKeys();
			}

			if (themeApply_.exchange(false, std::memory_order_acq_rel)) {
				const auto c = Core::ConfigManager::GetSingleton()->Get();
				Theme::SetPalette(c.uiTheme == 1 ? Theme::Palette::Slate : Theme::Palette::Hearth);
				// from a fresh style: ScaleAllSizes over an already scaled one would add up each time
				ImGuiStyle fresh;
				fresh.FontSizeBase = ImGui::GetStyle().FontSizeBase;
				ImGui::GetStyle() = fresh;
				Theme::ApplyEleriumStyle(ImGui::GetStyle());
				const float sc = std::clamp(c.uiScale, 0.6f, 2.5f);
				if (std::abs(sc - 1.0f) > 0.01f) ImGui::GetStyle().ScaleAllSizes(sc);
				// the text follows at once: the font atlas is dynamic, glyphs are drawn at the size asked for
				if (textFont_) ImGui::GetStyle().FontSizeBase = kTextSize * sc;
				else ImGui::GetIO().FontGlobalScale = sc;
			}

			FastImGuiDX11::NewFrame();
			ImGui_ImplWin32_NewFrame();
			io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));

			if (DrivePointer(io, interactive, inventoryOpen && !a_editorOpen)) {
				pendingWheel_.store(0.0f, std::memory_order_relaxed);
			} else if (interactive && hasFocus) {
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
				ctrlWheel_ = 0.0f;
				if (wheel != 0.0f) {
					if (inventoryOpen && !a_editorOpen && (::GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) ctrlWheel_ = wheel;  // the cells' size, not a scroll
					else io.AddMouseWheelEvent(0.0f, wheel);
				}
			} else {
				ctrlWheel_ = 0.0f;
				pendingWheel_.store(0.0f, std::memory_order_relaxed);
				io.AddMouseButtonEvent(0, false);
				io.AddMouseButtonEvent(1, false);
				io.AddMouseButtonEvent(2, false);
			}

			ImGui::NewFrame();

			auto* engine = HUD::HudLayoutEngine::GetSingleton();
			const auto pub = engine->GetPublished();
			const bool preview = a_editorOpen && engine->IsPreviewMode();

			if (setupOpen) SetupWizard::GetSingleton()->Render();
			if (inventoryOpen && !a_editorOpen && !setupOpen && !GameMessageBoxUp()) {
				const auto et0 = std::chrono::steady_clock::now();
				InventoryWindow::GetSingleton()->Render(dt);
				editorUs = static_cast<std::uint64_t>(
					std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - et0).count());
			}
			if (a_editorOpen) {
				const auto et0 = std::chrono::steady_clock::now();
				EditorWindow::GetSingleton()->Render();
				editorUs = static_cast<std::uint64_t>(
					std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - et0).count());
			}
			const bool canDrag = a_editorOpen && !EditorWindow::GetSingleton()->ShouldSuppressCanvasDrag();
			const bool apiHidden = !a_editorOpen && API::EleriumApiServer::GetSingleton()->HudHiddenByApi();
			if (setupOpen && HUD::HudCanvasRenderer::GetSingleton()->IsShowcase()) {
				HUD::HudCanvasRenderer::GetSingleton()->Render(snap, io.DisplaySize, dt, false, false);  // the wizard's HUD step
			} else if ((a_hudEnabled || a_editorOpen) && a_mainThread && !inventoryOpen && !setupOpen && !apiHidden) {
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

			if (lootShown) {
				const auto lr0 = std::chrono::steady_clock::now();
				LootPanel::GetSingleton()->Render(io.DisplaySize);
				lootUs += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - lr0).count());
			}

			ReadPointer();
			ImGui::Render();
			wantsTextInput_.store(io.WantTextInput, std::memory_order_release);

			if (io.WantSaveIniSettings ||saveIniRequested_.exchange(false, std::memory_order_acq_rel)) {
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
						// the game's depth target goes back too (it was bound without a colour one)
						context_->OMSetRenderTargets(0, nullptr, boundDSV);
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

		// a frame of ours that costs a lot is written down (at most every 3 s), with where it went
		{
			if (totalUs > 6000) {
				pm->RecordSlow(totalUs, [&]() {
					return std::format("telemetry {:.1f}{}, world HUD {:.1f}, HUD {:.1f}, inventory/Studio {:.1f}, loot panel {:.1f}, draw {:.1f} ms",
						lastTelemetryUs_ / 1000.0, TelemetryParts(), worldHudUs / 1000.0, canvasHudUs / 1000.0, editorUs / 1000.0, lootUs / 1000.0, dx11Us / 1000.0);
				});
			}
			static auto s_lastSlowLog = std::chrono::steady_clock::time_point{};
			const auto  now = std::chrono::steady_clock::now();
			if (totalUs > 6000 && now - s_lastSlowLog > std::chrono::seconds(3)) {
				s_lastSlowLog = now;
				logger::warn("[Perf] slow overlay frame {:.1f} ms: telemetry {:.1f}{}, world HUD {:.1f}, HUD {:.1f}, inventory/Studio {:.1f}, loot panel {:.1f}, draw {:.1f} ms; {} bars, {} popups, {} vtx.",
					totalUs / 1000.0, lastTelemetryUs_ / 1000.0, TelemetryParts(), worldHudUs / 1000.0, canvasHudUs / 1000.0, editorUs / 1000.0, lootUs / 1000.0, dx11Us / 1000.0,
					activeWorldBars, activeDamagePopups, vtxCount);
				if (dx11Us > 3000) {
					// "elsewhere": finding the target; a thread that had to wait shows in whatever stage it was in
					const auto& d = FastImGuiDX11::LastStages();
					const auto  known = static_cast<std::uint64_t>(d.texturesUs) + d.buffersUs + d.saveUs + d.commandsUs + d.restoreUs;
					logger::warn("[Perf]   its draw: textures {:.1f} ({} made, {} parts), buffers {:.1f}{}, state saved {:.1f}, {} commands {:.1f}, state put back {:.1f}, elsewhere {:.1f} ms.",
						d.texturesUs / 1000.0, d.texturesMade, d.textureParts, d.buffersUs / 1000.0, d.fresh ? " (begun anew)" : "", d.saveUs / 1000.0, cmdCount, d.commandsUs / 1000.0,
						d.restoreUs / 1000.0, (dx11Us > known ? dx11Us - known : 0) / 1000.0);
				}
			}
		}
	}

	void OverlayRenderer::QueuePointer(std::vector<PointerStep> a_steps)
	{
		if (!pointer_.held) ::GetCursorPos(&pointerReal_);
		pointer_.held = true;
		pointerUntil_ = std::chrono::steady_clock::now() + 30s;
		pointerSettle_ = 3;  // what a click did shows a frame or two later
		for (auto& s : a_steps) pointerSteps_.push_back(std::move(s));
	}

	void OverlayRenderer::ReleasePointer(ImGuiIO& a_io)
	{
		for (int b = 0; b < 3; ++b) {
			if (std::exchange(pointerDown_[static_cast<std::size_t>(b)], false)) a_io.AddMouseButtonEvent(b, false);
		}
		for (const auto k : pointerKeys_) a_io.AddKeyEvent(k, false);
		pointerKeys_.clear();
		for (const auto m : { ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiMod_Alt }) {
			if (pointerMods_ & m) a_io.AddKeyEvent(m, false);
		}
		pointerMods_ = 0;
		pointerSteps_.clear();
		pointerSettle_ = 0;
		pointer_.held = false;
	}

	bool OverlayRenderer::DrivePointer(ImGuiIO& a_io, bool a_interactive, bool a_inventory)
	{
		UiItems::GetSingleton()->BeginFrame();
		if (!pointer_.held) return false;
		POINT real{};
		const bool moved = pointerSteps_.empty() && ::GetForegroundWindow() == hwnd_ && ::GetCursorPos(&real) &&
		                   (std::abs(real.x - pointerReal_.x) > 3 || std::abs(real.y - pointerReal_.y) > 3);
		if (!a_interactive || moved || std::chrono::steady_clock::now() > pointerUntil_) {
			ReleasePointer(a_io);
			return false;
		}
		ctrlWheel_ = 0.0f;
		PointerStep s;
		if (!pointerSteps_.empty()) {
			s = std::move(pointerSteps_.front());
			pointerSteps_.pop_front();
			::GetCursorPos(&pointerReal_);  // a mouse pushed while we click takes over only by moving on
		} else if (pointerSettle_ > 0) {
			--pointerSettle_;
		}
		if (s.pos) pointer_.pos = *s.pos;
		a_io.AddMousePosEvent(pointer_.pos.x * a_io.DisplaySize.x, pointer_.pos.y * a_io.DisplaySize.y);
		if (s.mods) {
			for (const auto m : { ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiMod_Alt }) {
				if ((*s.mods & m) != (pointerMods_ & m)) a_io.AddKeyEvent(m, (*s.mods & m) != 0);
			}
			pointerMods_ = *s.mods;
		}
		if (s.button >= 0 && s.button < 3) {
			pointerDown_[static_cast<std::size_t>(s.button)] = s.down;
			a_io.AddMouseButtonEvent(s.button, s.down);
		}
		if (s.wheel != 0.0f) {
			if (a_inventory && (pointerMods_ & ImGuiMod_Ctrl)) ctrlWheel_ = s.wheel;  // the cells' size, as with the real one
			else a_io.AddMouseWheelEvent(0.0f, s.wheel);
		}
		if (s.key != ImGuiKey_None) {
			a_io.AddKeyEvent(s.key, s.down);
			std::erase(pointerKeys_, s.key);
			if (s.down) pointerKeys_.push_back(s.key);
		}
		if (!s.text.empty()) a_io.AddInputCharactersUTF8(s.text.c_str());
		return true;
	}

	void OverlayRenderer::ReadPointer()
	{
		UiItems::GetSingleton()->EndFrame();
		if (!pointer_.held) return;
		const auto& g = *ImGui::GetCurrentContext();
		pointer_.window = g.HoveredWindow ? g.HoveredWindow->Name : "";
		pointer_.root = g.HoveredWindow && g.HoveredWindow->RootWindow ? g.HoveredWindow->RootWindow->Name : "";
		pointer_.item = g.HoveredId ? g.HoveredId : g.HoveredIdPreviousFrame;
		pointer_.active = g.ActiveId;
		pointer_.textField = g.IO.WantTextInput;
		pointer_.popup = g.OpenPopupStack.Size > 0;
	}

	std::string OverlayRenderer::TelemetryParts() const
	{
		if (lastTelemetryUs_ < 1000) return {};
		constexpr const char* kNames[] = { "vanilla HUD", "player", "actors", "compass", "profiles", "APIs" };
		std::string out;
		for (std::size_t i = 0; i < telemetryPartsUs_.size(); ++i) {
			if (telemetryPartsUs_[i] >= 100) out += std::format("{}{} {:.1f}", out.empty() ? "" : ", ", kNames[i], telemetryPartsUs_[i] / 1000.0);
		}
		return out.empty() ? out : " (" + out + ")";
	}

	void OverlayRenderer::EndFrameHook::thunk(std::uint32_t a_windowID)
	{
		if (!GetSingleton()->gameReady_.load(std::memory_order_acquire)) {  // the game's data is not loaded yet
			orig(a_windowID);
			return;
		}
		Core::PerfMonitor::GetSingleton()->OnFrameTick();
		Core::ConfigManager::GetSingleton()->MaybeAutoSave();
		HUD::HudLayoutEngine::GetSingleton()->MaybeAutoSavePreset();

		auto*      self = GetSingleton();
		const bool editorOpen = self->IsEditorOpen();
		const bool hudEnabled = Core::ConfigManager::GetSingleton()->IsHudEnabledFast();
		// The engine draws its main menu, its loading screens and the frame right after one on a thread of
		// its own (seen on AE 1.6.1170 and SE). That frame must not read or change the game: the main
		// thread may be loading a save meanwhile. There only our own windows are drawn.
		const bool onMain = ::GetCurrentThreadId() == Utils::MainThreadId().load(std::memory_order_relaxed);
		if (!onMain) Utils::LogThreadOnce("an overlay frame off the main thread (only our windows drawn there)");
		Utils::CollectGpuGarbage();  // textures dropped a few frames ago: no draw list holds them now
		HUD::ItemCapture::GetSingleton()->TickAlways(onMain);

		if (onMain) {
			InventoryMenu::Watchdog();  // also with the HUD off (the early return below)
			TweenWindow::GetSingleton()->Tick();
		}
		SetupWizard::GetSingleton()->Tick();  // the first start: opens it at the main menu
		// Lock-free fast exit when completely disabled
		if (!editorOpen && !hudEnabled && !self->IsInventoryOpen() && !self->IsSetupOpen() && Core::ConfigManager::GetSingleton()->Get().lootMode != 2) {
			if (onMain) {
				Game::VanillaHudSuppressor::GetSingleton()->ApplyOnMainThread({}, false);
				LootPanel::GetSingleton()->ApplyQuickLootMode();  // [Loot] mode changed while nothing else runs
			}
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
		self->telemetryPartsUs_ = {};
		if (pub && onMain) {
			auto last = tel0;
			auto part = [&](std::size_t a_i) {
				const auto now = std::chrono::steady_clock::now();
				self->telemetryPartsUs_[a_i] = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::microseconds>(now - last).count());
				last = now;
			};
			Game::VanillaHudSuppressor::GetSingleton()->SetMeasuring(editorOpen && Core::ConfigManager::GetSingleton()->Get().studioOtherHuds);
			Game::VanillaHudSuppressor::GetSingleton()->ApplyOnMainThread(pub->preset.vanillaHud, hudEnabled);
			part(0);
			auto* tel = Game::GameTelemetry::GetSingleton();
			tel->CollectOnMainThread(pub->preset, editorOpen);
			part(1);
			const auto& snap = tel->GetLatestSnapshot();
			Game::CombatTracker::GetSingleton()->UpdateOnMainThread(
				dt, pub->preset.worldHud, snap.targetFormId, snap.inGame, snap.isPaused,
				pub->needsWorldActors, pub->needsCompanions, pub->needsBoss);
			part(2);
			Game::CompassTracker::GetSingleton()->UpdateOnMainThread(
				pub->activeCompassOpts, snap.inGame, pub->needsCompass);
			part(3);
			Game::ProfileAutoSwitcher::GetSingleton()->UpdateOnMainThread(dt, snap, editorOpen);
			part(4);
			Game::TrueHudBridge::GetSingleton()->UpdateOnMainThread();
			API::EleriumApiServer::GetSingleton()->TickDemoWidget(dt);
			part(5);
		}
		self->lastTelemetryUs_ = static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tel0).count());

		try {
			if (!self->imguiInitialized_) {
				self->InitImGui();
			}
			if (self->imguiInitialized_) {
				self->RenderFrame(editorOpen, hudEnabled, onMain);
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

		if (self->imguiInitialized_ && self->IsInteractive()) {
			if (a_msg == WM_MOUSEWHEEL || a_msg == WM_MOUSEHWHEEL) {
				return TRUE;
			}
			{
				// the frame may be drawn on another thread right now: wait for it a little, never long
				ScopedContext ctx(self->imguiContext_, 50);
				if (ctx.Ok() && ImGui_ImplWin32_WndProcHandler(a_hwnd, a_msg, a_wParam, a_lParam)) {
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

		// a key going up always reaches ImGui (harmless, and no key is left held when ours closed on its press)
		if (self->imguiInitialized_ && (a_msg == WM_KEYUP || a_msg == WM_SYSKEYUP)) {
			ScopedContext ctx(self->imguiContext_, 50);
			if (ctx.Ok()) ImGui_ImplWin32_WndProcHandler(a_hwnd, a_msg, a_wParam, a_lParam);
		}

		if (a_msg == WM_KILLFOCUS && self->imguiInitialized_) {
			ScopedContext ctx(self->imguiContext_, 50);
			if (ctx.Ok()) ImGui::GetIO().ClearInputKeys();
		}

		const WNDPROC prev = origWndProc_.load(std::memory_order_acquire);
		return prev ? ::CallWindowProcW(prev, a_hwnd, a_msg, a_wParam, a_lParam) : ::DefWindowProcW(a_hwnd, a_msg, a_wParam, a_lParam);
	}
}
