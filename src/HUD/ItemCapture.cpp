#include "HUD/ItemCapture.h"
#include "HUD/IconStore.h"
#include "HUD/NifIconRenderer.h"
#include "Utils/GpuGraveyard.h"
#include "Utils/FormUtils.h"
#include "Utils/SafeStage.h"

#include <d3d11_1.h>
#include <wrl/client.h>

namespace Elerium::HUD
{
	namespace
	{
		constexpr int   kLoadTimeoutFrames = 240;
		constexpr int   kTeardownFrames = 300;
		constexpr int   kSettleFrames = 3;
		constexpr int   kBgGapFrames = 4;    // a background capture at most every this many frames
		constexpr std::size_t kBgBacklog = 3; // ...and only while the disk thread keeps up
		constexpr float kCaptureMargin = 1.08f;

		// A model the engine dies on (a broken mesh in a mod) must not kill the game again and again. Its key
		// is written down before the model goes into the scene and wiped when its capture is over; a key
		// still there at the next start is the item the game went down on: it goes to the skip list. A crash
		// logger (.NET Script Framework) ends the game before any __except of ours, so this is the guard.
		namespace CrashGuard
		{
			std::filesystem::path Dir() { return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "ItemIcons" / "v4"; }
			std::filesystem::path ArmedPath() { return Dir() / "capturing.txt"; }
			std::filesystem::path SkipPath() { return Dir() / "skip.txt"; }

			HANDLE                          s_file = INVALID_HANDLE_VALUE;
			std::string                     s_armed;
			std::unordered_set<std::string> s_skip;

			void Load()
			{
				std::error_code ec;
				std::filesystem::create_directories(Dir(), ec);
				std::string crashed;
				if (std::ifstream in(ArmedPath(), std::ios::binary); in) std::getline(in, crashed);
				while (!crashed.empty() && (crashed.back() == '\r' || crashed.back() == '\n' || crashed.back() == ' ')) crashed.pop_back();
				if (!crashed.empty()) {
					logger::warn("[ItemCapture] the game ended while '{}' was in the icon scene: it is skipped from now on (ItemIcons/v4/skip.txt; the re-capture button clears it).", crashed);
					if (std::ofstream out(SkipPath(), std::ios::app | std::ios::binary); out) out << crashed << "\n";
				}
				if (std::ifstream in(SkipPath(), std::ios::binary); in) {
					for (std::string line; std::getline(in, line);) {
						while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
						if (!line.empty()) s_skip.insert(line);
					}
				}
				if (!s_skip.empty()) logger::info("[ItemCapture] {} item(s) on the skip list (their model crashed the game once).", s_skip.size());
				s_file = ::CreateFileW(ArmedPath().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			}

			// the write goes to the system's file cache: it outlives the process going down
			void Write(const std::string& a_text)
			{
				if (s_file == INVALID_HANDLE_VALUE) return;
				::SetFilePointer(s_file, 0, nullptr, FILE_BEGIN);
				DWORD n = 0;
				if (!a_text.empty()) ::WriteFile(s_file, a_text.data(), static_cast<DWORD>(a_text.size()), &n, nullptr);
				::SetEndOfFile(s_file);
			}

			void Arm(const std::string& a_key)
			{
				if (a_key.empty() || a_key == s_armed) return;
				s_armed = a_key;
				Write(a_key);
			}

			void Disarm()
			{
				if (s_armed.empty()) return;
				s_armed.clear();
				Write({});
			}

			void ClearSkip()
			{
				s_skip.clear();
				std::error_code ec;
				std::filesystem::remove(SkipPath(), ec);
			}
		}
		constexpr float kMatteBlack[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		constexpr float kMatteWhite[4] = { 1.0f, 1.0f, 1.0f, 0.0f };

		const char* ModelPathOf(const RE::TESBoundObject* a_obj)
		{
			if (!a_obj) return nullptr;
			const char* path = nullptr;
			try {
				if (const auto* armo = a_obj->As<RE::TESObjectARMO>(); armo) {
					path = armo->worldModels[0].GetModel();
					if (!path || !*path) path = armo->worldModels[1].GetModel();
				} else if (const auto* mdl = skyrim_cast<const RE::TESModel*>(a_obj); mdl) {
					path = mdl->GetModel();
				}
			} catch (...) {
				return nullptr;
			}
			return (path && *path) ? path : nullptr;
		}

		// the model a form shows on the ground / in the inventory (an armour: its world model)
		RE::TESModel* GroundModelOf(RE::TESBoundObject* a_obj)
		{
			if (!a_obj) return nullptr;
			if (auto* armo = a_obj->As<RE::TESObjectARMO>(); armo) {
				RE::TESModel* m = &armo->worldModels[0];
				const char*   p = m->GetModel();
				if (!p || !*p) m = &armo->worldModels[1];
				return m;
			}
			return skyrim_cast<RE::TESModel*>(a_obj);
		}

		// Engine-owned form pointers in loadedModels can be stale during model swaps: every
		// RTTI walk on them is guarded.
		const char* SafeModelPathOfForm(RE::TESForm* a_form)
		{
			if (!a_form) return nullptr;
			const char* out = nullptr;
			Utils::SafeStage("ItemCapture.ModelPath", 0, [&]() {
				try {
					if (auto* bound = a_form->As<RE::TESBoundObject>(); bound) out = ModelPathOf(bound);
				} catch (...) {
					out = nullptr;
				}
			});
			return out;
		}

		bool IsSupportedFormat(DXGI_FORMAT a_fmt)
		{
			switch (a_fmt) {
			case DXGI_FORMAT_R8G8B8A8_UNORM:
			case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
			case DXGI_FORMAT_B8G8R8A8_UNORM:
			case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
			case DXGI_FORMAT_B8G8R8X8_UNORM:
			case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
			case DXGI_FORMAT_R10G10B10A2_UNORM:
				return true;
			default:
				return false;
			}
		}

		template <class T>
		void SafeRelease(T*& a_p)
		{
			if (a_p) {
				a_p->Release();
				a_p = nullptr;
			}
		}

		ID3D11Device* GetDevice()
		{
			auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
			return data ? reinterpret_cast<ID3D11Device*>(data->forwarder) : nullptr;
		}

		ID3D11DeviceContext* GetContext()
		{
			auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
			return data ? reinterpret_cast<ID3D11DeviceContext*>(data->context) : nullptr;
		}

		void ClearRect(ID3D11DeviceContext* a_ctx, ID3D11RenderTargetView* a_rtv, const float a_color[4], const D3D11_RECT& a_rect)
		{
			Microsoft::WRL::ComPtr<ID3D11DeviceContext1> ctx1;
			if (SUCCEEDED(a_ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void**>(ctx1.GetAddressOf()))) && ctx1) {
				ctx1->ClearView(a_rtv, a_color, &a_rect, 1);
			}
		}

	}

	ItemCapture* ItemCapture::GetSingleton()
	{
		static ItemCapture instance;
		return &instance;
	}

	std::string ItemCapture::MakeKey(const RE::TESForm* a_form)
	{
		if (!a_form) return {};
		const auto* file = a_form->GetFile(0);
		if (!file || (a_form->GetFormID() >> 24) == 0xFF) return {};
		return std::format("{}_{:06x}", FormUtils::ToLower(file->GetFilename()), a_form->GetLocalFormID());  // lower case: matches the disk scan
	}

	bool ItemCapture::CanCapture(const RE::TESBoundObject* a_obj)
	{
		if (!a_obj) return false;
		switch (a_obj->GetFormType()) {
		case RE::FormType::Weapon:
		case RE::FormType::Armor:
		case RE::FormType::Ammo:
		case RE::FormType::Misc:
		case RE::FormType::AlchemyItem:
		case RE::FormType::Ingredient:
		case RE::FormType::Book:
		case RE::FormType::Scroll:
		case RE::FormType::KeyMaster:
		case RE::FormType::SoulGem:
		case RE::FormType::Light:
		case RE::FormType::Apparatus:
		case RE::FormType::Static:         // a spell / shout menu display object (what the vanilla magic menu shows)
		case RE::FormType::MovableStatic:
			break;
		default:
			return false;  // LeveledItem etc. would crash inside the engine load task
		}
		return ModelPathOf(a_obj) != nullptr;
	}

	// ------------------------------------------------------------------ scene lifecycle

	void ItemCapture::OnMenuOpen()
	{
		std::scoped_lock lk(mtx_);
		menuOpen_ = true;
		if (disabled_) return;
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr) {
			logger::warn("[ItemCapture] Inventory3DManager unavailable; 3D icons disabled for this session.");
			return;
		}
		if (sceneUp_ && !OwnsScene()) {
			// a vanilla menu opened in between (the container / magic / inventory menu we replace opens
			// for a moment first) and ended our scene: it is not ours to reuse or to end
			LoseScene("a vanilla item menu ended it");
		}
		bool adopt = sceneUp_ && teardownPending_;
		if (adopt && sceneWorld_ != world_) {
			// begun before a load / a new game: that world is gone, the scene is never used again
			const char* why = nullptr;
			if (SceneSafeToTearDown(&why)) {
				mgr->End3D();
				sceneUp_ = false;
				sceneRef_ = nullptr;
				adopt = false;
				logger::info("[ItemCapture] the scene of the previous game ended; a new one is begun.");
			} else {
				disabled_ = true;
				logger::warn("[ItemCapture] the scene of the previous game is still busy ({}): 3D icons are not captured until the game restarts (icons on disk still show).",
					why ? why : "?");
				return;
			}
		}
		teardownPending_ = false;
		teardownFrames_ = 0;
		loaded_ = nullptr;
		rotatedNode_ = nullptr;
		liveShown_ = nullptr;
		job_ = {};
		if (adopt) {
			// Our own scene is still waiting for its teardown: keep using it (no second Begin3D).
			logger::info("[ItemCapture] reusing the scene left from the previous open.");
		} else if (!native_) {
			BeginOwnScene();  // the own renderer begins it only for the live preview (PostDisplay)
		}
		if (!sceneUp_) return;
		logger::info("[ItemCapture] Begin3D (queue {}).", queue_.size());
	}

	bool ItemCapture::OwnsScene() const
	{
		if (!sceneUp_ || !sceneRef_) return false;
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		// A Begin3D of someone else replaces the reference and never frees ours, so the same address
		// cannot come back for another scene while ours is not the one in the manager.
		return mgr && mgr->tempRef == sceneRef_;
	}

	void ItemCapture::BeginOwnScene()
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr) return;
		mgr->Begin3D(RE::INTERFACE_LIGHT_SCHEME::kInventory);
		sceneRef_ = mgr->tempRef;
		sceneWorld_ = world_;
		sceneUp_ = sceneRef_ != nullptr;
		if (!sceneRef_) logger::warn("[ItemCapture] Begin3D made no scene reference; no 3D icons for now.");
	}

	void ItemCapture::LoseScene(const char* a_why)
	{
		logger::warn("[ItemCapture] our item scene is gone ({}); it is not ended again, a new one is begun when needed.", a_why);
		if (job_.obj) {
			if (job_.background) {
				if (bgQueued_.insert(job_.obj).second) bg_.push_front(job_.obj);
			} else if (queued_.insert(job_.obj).second) {
				queue_.push_front(job_.obj);
			}
			job_ = {};
		}
		CrashGuard::Disarm();
		sceneUp_ = false;
		sceneRef_ = nullptr;
		teardownPending_ = false;
		teardownFrames_ = 0;
		loaded_ = nullptr;
		rotatedNode_ = nullptr;  // its node belongs to a scene we no longer have
		liveShown_ = nullptr;
	}

	void ItemCapture::OnMenuClose()
	{
		std::scoped_lock lk(mtx_);
		menuOpen_ = false;
		if (job_.obj) {
			// retry next time
			if (job_.background) {
				if (bgQueued_.insert(job_.obj).second) bg_.push_front(job_.obj);
			} else if (queued_.insert(job_.obj).second) {
				queue_.push_front(job_.obj);
			}
			job_ = {};
		}
		CrashGuard::Disarm();
		// Hand the node its own rotation back while it is still in the scene.
		if (rotatedNode_ && OwnsScene() && NodeInScene(rotatedNode_)) {
			rotatedNode_->local.rotate = savedRotate_;
		}
		rotatedNode_ = nullptr;
		liveObj_ = nullptr;
		liveShown_ = nullptr;
		loaded_ = nullptr;
		if (sceneUp_) {
			teardownPending_ = true;
			teardownFrames_ = 0;
			TryEndScene();
		}
	}

	bool ItemCapture::SceneSafeToTearDown(const char** a_why) const
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr) return false;
		auto& rt = mgr->GetRuntimeData();
		const char* why = nullptr;
		if (rt.loadTask) {
			why = "a load is still in flight";
		} else {
			for (auto& lm : rt.loadedModels) {
				if (!lm.spModel) { why = "an entry has no model yet"; break; }
				if (lm.spModel->worldBound.radius <= 0.0f) { why = "an entry has no geometry yet"; break; }
				if (!lm.itemBase || !lm.modelObj) { why = "an entry is half built"; break; }
			}
		}
		if (a_why) *a_why = why;
		return why == nullptr;
	}

	bool ItemCapture::TryEndScene()
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr || !sceneUp_) {
			teardownPending_ = false;
			sceneUp_ = false;
			sceneRef_ = nullptr;
			return true;
		}
		if (!OwnsScene()) {
			// ended (or replaced) by a vanilla menu while we waited: End3D now would end theirs, or run on a
			// scene without its reference (the crash on the first armor in it)
			LoseScene("a vanilla item menu ended it while it waited for its teardown");
			if (std::exchange(disabled_, false)) logger::info("[ItemCapture] the old scene is gone: icons are captured again.");
			return true;
		}
		const char* why = nullptr;
		if (!SceneSafeToTearDown(&why)) {
			// Keep trying until the load lands (it needs unpaused frames); never give up and leave
			// an unpaired Begin3D behind. The next open adopts the scene if it is still pending.
			if (++teardownFrames_ == kTeardownFrames) {
				logger::warn("[ItemCapture] scene still busy after {} frames ({}); still waiting.", kTeardownFrames, why ? why : "?");
			}
			return false;
		}
		// NOTE: no UnloadInventoryItem() here - Clear3D right before End3D is a known CTD.
		mgr->End3D();
		sceneUp_ = false;
		sceneRef_ = nullptr;
		teardownPending_ = false;
		logger::info("[ItemCapture] End3D (waited {} frame(s)).", teardownFrames_);
		if (std::exchange(disabled_, false)) logger::info("[ItemCapture] the old scene has ended at last: icons are captured again.");
		return true;
	}

	bool ItemCapture::ResetSceneIfFull()
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr || !sceneUp_) return false;
		if (!OwnsScene()) {
			LoseScene("replaced by another item scene");
			return false;
		}
		if (mgr->GetRuntimeData().loadedModels.size() < 5) return true;
		if (!SceneSafeToTearDown(nullptr)) return false;
		mgr->End3D();
		sceneUp_ = false;
		sceneRef_ = nullptr;
		BeginOwnScene();
		loaded_ = nullptr;
		rotatedNode_ = nullptr;
		liveShown_ = nullptr;
		return sceneUp_;
	}

	RE::NiAVObject* ItemCapture::FindModel(RE::TESBoundObject* a_obj) const
	{
		if (!a_obj) return nullptr;
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr) return nullptr;
		auto& models = mgr->GetRuntimeData().loadedModels;
		for (auto& lm : models) {
			if (lm.spModel && (lm.itemBase == a_obj || lm.modelObj == a_obj)) return lm.spModel.get();
		}
		// The engine dedupes loads that share a .nif (enchanted variants): match by path.
		const char* path = ModelPathOf(a_obj);
		if (!path) return nullptr;
		for (auto& lm : models) {
			if (!lm.spModel) continue;
			for (RE::TESForm* src : { lm.itemBase, static_cast<RE::TESForm*>(lm.modelObj) }) {
				const char* p2 = SafeModelPathOfForm(src);
				if (p2 && _stricmp(p2, path) == 0) return lm.spModel.get();
			}
		}
		return nullptr;
	}

	void ItemCapture::LoadModel(RE::TESBoundObject* a_obj)
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr || !a_obj) return;
		if (!ResetSceneIfFull()) return;  // retried next frame once the pending load lands
		if (rotatedNode_ && NodeInScene(rotatedNode_)) {
			rotatedNode_->local.rotate = savedRotate_;
		}
		rotatedNode_ = nullptr;

		// Same .nif as the model already in the scene: reuse it, the picture is identical.
		if (loaded_) {
			const char* a = ModelPathOf(a_obj);
			const char* b = ModelPathOf(loaded_);
			if (a && b && _stricmp(a, b) == 0 && FindModel(loaded_)) {
				loaded_ = a_obj;
				return;
			}
		}
		{
			std::string key = MakeKey(a_obj);
			CrashGuard::Arm(key.empty() ? std::format("runtime_{:08X}", a_obj->GetFormID()) : key);
		}
		Utils::SafeStage("ItemCapture.Load", a_obj->GetFormID(), [&]() {
			mgr->UnloadInventoryItem();
			mgr->LoadInventoryItem(a_obj, nullptr);
		});
		loaded_ = a_obj;
	}

	bool ItemCapture::NodeInScene(const RE::NiAVObject* a_node) const
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr || !a_node) return false;
		for (auto& lm : mgr->GetRuntimeData().loadedModels) {
			if (lm.spModel.get() == a_node) return true;
		}
		return false;
	}

	RE::NiAVObject* ItemCapture::FindLoadedModel(RE::TESBoundObject* a_obj) const
	{
		if (auto* m = FindModel(a_obj)) return m;
		// Some records land under a different form than the one we asked for (armor addons,
		// templates). Once the engine is idle the newest entry is the one we requested.
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr || a_obj != loaded_) return nullptr;
		auto& rt = mgr->GetRuntimeData();
		if (rt.loadTask || rt.loadedModels.empty()) return nullptr;
		auto& last = rt.loadedModels.back();
		return last.spModel ? last.spModel.get() : nullptr;
	}

	bool ItemCapture::ModelReady(RE::NiAVObject* a_model) const
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr || !a_model) return false;
		// Do NOT wait for loadTask to clear: while the game is paused the engine only finishes a
		// load when Render() runs (see PumpRender). Waiting for it first deadlocks: v0.4.0 bug.
		return a_model->worldBound.radius > 0.0f;
	}

	bool ItemCapture::PumpRender()
	{
		// Lets a pending load land: draws the scene once and puts the whole surface back, so
		// nothing of it is ever visible.
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		auto* ctx = GetContext();
		auto* dev = GetDevice();
		if (!mgr || !ctx || !dev) return false;
		Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
		ctx->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
		if (!rtv) return false;
		Microsoft::WRL::ComPtr<ID3D11Resource>  res;
		Microsoft::WRL::ComPtr<ID3D11Texture2D> bb;
		rtv->GetResource(res.GetAddressOf());
		if (!res || FAILED(res.As(&bb)) || !bb) return false;
		D3D11_TEXTURE2D_DESC bd{};
		bb->GetDesc(&bd);
		if (!EnsureSurfaceTextures(dev, bd)) return false;
		ctx->CopyResource(scratch_, bb.Get());
		const bool ok = Utils::SafeStage("ItemCapture.Pump", 0, [&]() { mgr->Render(); });
		ctx->CopyResource(bb.Get(), scratch_);
		return ok;
	}

	bool ItemCapture::ProjectModel(RE::NiAVObject* a_model, ImVec2& a_center, float& a_radiusPx) const
	{
		auto* scn = RE::UI3DSceneManager::GetSingleton();
		if (!scn || !a_model) return false;
		const auto sz = RE::BSGraphics::Renderer::GetScreenSize();
		if (sz.width == 0 || sz.height == 0) return false;
		const auto& vf = scn->viewFrustum;
		const float ty = a_model->local.translate.y;
		const float worldMinX = -vf.fLeft * ty;
		const float worldMinZ = -vf.fBottom * ty;
		const float worldW = -vf.fRight * ty - worldMinX;
		const float worldH = -vf.fTop * ty - worldMinZ;
		const float rx = worldW / static_cast<float>(sz.width);
		const float rz = worldH / static_cast<float>(sz.height);
		if (std::fabs(rx) < 1e-6f || std::fabs(rz) < 1e-6f) return false;
		const auto& c = a_model->worldBound.center;
		a_center = ImVec2(-(c.x + worldMinX) / rx, -(c.z + worldMinZ) / rz);
		a_radiusPx = a_model->worldBound.radius / std::fabs(rx);
		return std::isfinite(a_center.x) && std::isfinite(a_center.y) && std::isfinite(a_radiusPx);
	}

	void ItemCapture::ParkModelAtScreenCenter(RE::NiAVObject* a_model)
	{
		auto* scn = RE::UI3DSceneManager::GetSingleton();
		if (!scn || !a_model) return;
		const auto sz = RE::BSGraphics::Renderer::GetScreenSize();
		if (sz.width == 0 || sz.height == 0) return;
		RE::NiUpdateData ud;
		a_model->Update(ud);
		ImVec2 c;
		float  r;
		if (!ProjectModel(a_model, c, r)) return;
		const auto& vf = scn->viewFrustum;
		const float ty = a_model->local.translate.y;
		const float rx = (-vf.fRight * ty + vf.fLeft * ty) / static_cast<float>(sz.width);
		const float rz = (-vf.fTop * ty + vf.fBottom * ty) / static_cast<float>(sz.height);
		const float dsx = static_cast<float>(sz.width) * 0.5f - c.x;
		const float dsy = static_cast<float>(sz.height) * 0.5f - c.y;
		if (std::fabs(dsx) > 0.5f || std::fabs(dsy) > 0.5f) {
			a_model->local.translate.x += -dsx * rx;
			a_model->local.translate.z += -dsy * rz;
			a_model->Update(ud);
		}
	}

	// ------------------------------------------------------------------ GPU resources

	bool ItemCapture::EnsureSurfaceTextures(ID3D11Device* a_dev, const D3D11_TEXTURE2D_DESC& a_bb)
	{
		if (!a_dev) return false;
		if (scratch_ && surfDesc_.Width == a_bb.Width && surfDesc_.Height == a_bb.Height && surfDesc_.Format == a_bb.Format) {
			return true;
		}
		ReleaseSurfaceTextures();
		ReleaseStaging();
		if (a_bb.SampleDesc.Count != 1 || !IsSupportedFormat(a_bb.Format)) {
			if (!unsupportedSurface_) {
				logger::warn("[ItemCapture] back buffer format {} / {} samples is not supported; 3D icons disabled.",
					static_cast<int>(a_bb.Format), a_bb.SampleDesc.Count);
			}
			unsupportedSurface_ = true;
			return false;
		}
		unsupportedSurface_ = false;

		D3D11_TEXTURE2D_DESC d{};
		d.Width = a_bb.Width;
		d.Height = a_bb.Height;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.Format = a_bb.Format;
		d.SampleDesc.Count = 1;
		d.Usage = D3D11_USAGE_DEFAULT;
		if (FAILED(a_dev->CreateTexture2D(&d, nullptr, &scratch_))) return false;

		d.Width = kCapMax;
		d.Height = kCapMax;
		d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		if (FAILED(a_dev->CreateTexture2D(&d, nullptr, &liveTex_)) ||
		    FAILED(a_dev->CreateShaderResourceView(liveTex_, nullptr, &liveSrv_))) {
			ReleaseSurfaceTextures();
			return false;
		}
		surfDesc_ = a_bb;
		logger::info("[ItemCapture] capture surface {}x{} format {}.", a_bb.Width, a_bb.Height, static_cast<int>(a_bb.Format));
		return true;
	}

	void ItemCapture::ReleaseSurfaceTextures()
	{
		// the live view may be in a draw list of this frame: released a few frames later
		Utils::DeferRelease(liveSrv_);
		Utils::DeferRelease(liveTex_);
		liveSrv_ = nullptr;
		liveTex_ = nullptr;
		SafeRelease(scratch_);
		SafeRelease(capBlack_);
		SafeRelease(capWhite_);
		surfDesc_ = {};
	}

	bool ItemCapture::EnsureStaging(ID3D11Device* a_dev, int, int, DXGI_FORMAT a_fmt)
	{
		if (rb_.stageBlack && rb_.stageWhite && rb_.fmt == a_fmt) return true;
		ReleaseStaging();
		D3D11_TEXTURE2D_DESC d{};
		d.Width = kCapMax;
		d.Height = kCapMax;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.Format = a_fmt;
		d.SampleDesc.Count = 1;
		d.Usage = D3D11_USAGE_STAGING;
		d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (FAILED(a_dev->CreateTexture2D(&d, nullptr, &rb_.stageBlack)) ||
		    FAILED(a_dev->CreateTexture2D(&d, nullptr, &rb_.stageWhite))) {
			ReleaseStaging();
			return false;
		}
		rb_.fmt = a_fmt;
		return true;
	}

	void ItemCapture::ReleaseStaging()
	{
		SafeRelease(rb_.stageBlack);
		SafeRelease(rb_.stageWhite);
		rb_.pending = false;
		rb_.fmt = DXGI_FORMAT_UNKNOWN;
	}

	// ------------------------------------------------------------------ capture

	bool ItemCapture::CaptureFrame(RE::NiAVObject* a_model, bool a_matte, const float a_backdrop[4])
	{
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		auto* ctx = GetContext();
		auto* dev = GetDevice();
		if (!mgr || !ctx || !dev) return false;

		// Whatever is bound now is the surface the UI pass draws into (with upscalers this is
		// not necessarily renderWindows[0]).
		Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
		ctx->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
		if (!rtv) {
			if (auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton(); data && data->renderWindows[0].renderView) {
				rtv = reinterpret_cast<ID3D11RenderTargetView*>(data->renderWindows[0].renderView);
			}
		}
		if (!rtv) return false;
		Microsoft::WRL::ComPtr<ID3D11Resource>  res;
		Microsoft::WRL::ComPtr<ID3D11Texture2D> bb;
		rtv->GetResource(res.GetAddressOf());
		if (!res || FAILED(res.As(&bb)) || !bb) return false;
		D3D11_TEXTURE2D_DESC bd{};
		bb->GetDesc(&bd);
		if (!EnsureSurfaceTextures(dev, bd)) return false;

		ImVec2 center;
		float  radiusPx = 0.0f;
		if (!ProjectModel(a_model, center, radiusPx)) return false;
		const auto  scr = RE::BSGraphics::Renderer::GetScreenSize();
		const float sx = scr.width ? static_cast<float>(bd.Width) / static_cast<float>(scr.width) : 1.0f;
		const float sy = scr.height ? static_cast<float>(bd.Height) / static_cast<float>(scr.height) : 1.0f;
		const float half = std::clamp(radiusPx * kCaptureMargin, 8.0f, static_cast<float>(kCapMax) * 0.5f);
		int left = static_cast<int>((center.x - half) * sx);
		int top = static_cast<int>((center.y - half) * sy);
		int right = static_cast<int>((center.x + half) * sx);
		int bottom = static_cast<int>((center.y + half) * sy);
		left = std::max(left, 0);
		top = std::max(top, 0);
		right = std::min(right, static_cast<int>(bd.Width));
		bottom = std::min(bottom, static_cast<int>(bd.Height));
		right = std::min(right, left + kCapMax);
		bottom = std::min(bottom, top + kCapMax);
		const int w = right - left;
		const int h = bottom - top;
		if (w < 8 || h < 8) return false;

		if (a_matte && !EnsureStaging(dev, w, h, bd.Format)) return false;

		D3D11_BOX box{};
		box.left = static_cast<UINT>(left);
		box.top = static_cast<UINT>(top);
		box.right = static_cast<UINT>(right);
		box.bottom = static_cast<UINT>(bottom);
		box.front = 0;
		box.back = 1;
		const D3D11_RECT rect{ left, top, right, bottom };

		bool ok = true;
		ctx->CopyResource(scratch_, bb.Get());  // the model can draw outside the rect: save everything
		if (a_matte) {
			ClearRect(ctx, rtv.Get(), kMatteBlack, rect);
			ok = Utils::SafeStage("ItemCapture.Render", 0, [&]() { mgr->Render(); });
			ctx->CopySubresourceRegion(rb_.stageBlack, 0, 0, 0, 0, bb.Get(), 0, &box);
			ClearRect(ctx, rtv.Get(), kMatteWhite, rect);
			ok = ok && Utils::SafeStage("ItemCapture.Render", 0, [&]() { mgr->Render(); });
			ctx->CopySubresourceRegion(rb_.stageWhite, 0, 0, 0, 0, bb.Get(), 0, &box);
			rb_.w = w;
			rb_.h = h;
			rb_.waitFrames = 0;
			rb_.pending = ok;
		} else {
			ClearRect(ctx, rtv.Get(), a_backdrop, rect);
			ok = Utils::SafeStage("ItemCapture.Render", 0, [&]() { mgr->Render(); });
			ctx->CopySubresourceRegion(liveTex_, 0, 0, 0, 0, bb.Get(), 0, &box);
			liveUv1_ = ImVec2(static_cast<float>(w) / kCapMax, static_cast<float>(h) / kCapMax);
			liveAspect_ = static_cast<float>(w) / static_cast<float>(h);
		}
		ctx->CopyResource(bb.Get(), scratch_);  // nothing of the capture is ever visible
		return ok;
	}

	bool ItemCapture::FinishReadback()
	{
		// never waits for the video card: a pass not ready yet is tried again next frame
		if (!rb_.pending) return true;
		auto* ctx = GetContext();
		if (!ctx) return false;
		auto giveUp = [&]() {
			failed_.insert(rb_.key);
			rb_.pending = false;
			return true;
		};
		D3D11_MAPPED_SUBRESOURCE mb{};
		const HRESULT            hrB = ctx->Map(rb_.stageBlack, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mb);
		if (hrB == DXGI_ERROR_WAS_STILL_DRAWING) return ++rb_.waitFrames > 120 ? giveUp() : false;
		if (FAILED(hrB)) return giveUp();
		D3D11_MAPPED_SUBRESOURCE mw{};
		const HRESULT            hrW = ctx->Map(rb_.stageWhite, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mw);
		if (FAILED(hrW)) {
			ctx->Unmap(rb_.stageBlack, 0);
			if (hrW == DXGI_ERROR_WAS_STILL_DRAWING) return ++rb_.waitFrames > 120 ? giveUp() : false;
			return giveUp();
		}
		// only the rows of the capture rect, packed; the rest of the work is the disk thread's
		IconStore::CaptureData c;
		c.key = rb_.key;
		c.w = rb_.w;
		c.h = rb_.h;
		c.fmt = rb_.fmt;
		c.iconSize = iconSize_;
		c.brightness = brightness_;
		c.save = !rb_.key.starts_with("runtime_");
		const std::size_t row = static_cast<std::size_t>(c.w) * 4;
		c.black.resize(row * c.h);
		c.white.resize(row * c.h);
		for (int y = 0; y < c.h; ++y) {
			std::memcpy(c.black.data() + row * y, static_cast<const std::uint8_t*>(mb.pData) + static_cast<std::size_t>(mb.RowPitch) * y, row);
			std::memcpy(c.white.data() + row * y, static_cast<const std::uint8_t*>(mw.pData) + static_cast<std::size_t>(mw.RowPitch) * y, row);
		}
		ctx->Unmap(rb_.stageWhite, 0);
		ctx->Unmap(rb_.stageBlack, 0);
		rb_.pending = false;
		making_.insert(c.key);
		IconStore::SubmitCapture(std::move(c));
		return true;
	}

	// ------------------------------------------------------------------ icons in video memory

	bool ItemCapture::Wanted(const std::string& a_key) const
	{
		return !a_key.empty() && !CrashGuard::s_skip.contains(a_key) && !icons_.contains(a_key) && !diskKeys_.contains(a_key) && !reading_.contains(a_key) && !making_.contains(a_key) &&
		       !failed_.contains(a_key) && job_.key != a_key && !(rb_.pending && rb_.key == a_key);
	}

	const ItemSprite* ItemCapture::Lookup(const std::string& a_key)
	{
		if (const auto it = icons_.find(a_key); it != icons_.end()) {
			it->second.lastUsed = frame_;
			return &it->second.sprite;
		}
		if (diskKeys_.contains(a_key) && reading_.insert(a_key).second) IconStore::RequestRead(a_key);
		return nullptr;
	}

	void ItemCapture::Drop(const std::string& a_key)
	{
		if (const auto it = icons_.find(a_key); it != icons_.end()) {
			atlas_.Free(it->second.slot);
			icons_.erase(it);
		}
	}

	bool ItemCapture::EvictOldest(int a_sizeClass)
	{
		// the least recently shown of that size; never one drawn in the last frames (its cell is reused now)
		auto oldest = icons_.end();
		for (auto it = icons_.begin(); it != icons_.end(); ++it) {
			if (IconAtlas::SizeClass(it->second.sprite.width, it->second.sprite.height) != a_sizeClass || it->second.lastUsed >= frame_ - 2) continue;
			if (oldest == icons_.end() || it->second.lastUsed < oldest->second.lastUsed) oldest = it;
		}
		if (oldest == icons_.end()) return false;
		atlas_.Free(oldest->second.slot);
		icons_.erase(oldest);
		return true;
	}

	bool ItemCapture::Place(const std::string& a_key, const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h)
	{
		Drop(a_key);
		IconAtlas::Placed p;
		if (!atlas_.Put(a_rgba.data(), a_w, a_h, p)) {
			if (!EvictOldest(IconAtlas::SizeClass(a_w, a_h)) || !atlas_.Put(a_rgba.data(), a_w, a_h, p)) return false;
		}
		Entry e;
		e.slot = p.slot;
		e.lastUsed = frame_;
		e.sprite.texId = p.tex;
		e.sprite.srv = reinterpret_cast<ID3D11ShaderResourceView*>(p.tex);
		e.sprite.uv0 = p.uv0;
		e.sprite.uv1 = p.uv1;
		e.sprite.width = a_w;
		e.sprite.height = a_h;
		icons_.insert_or_assign(a_key, e);
		return true;
	}

	void ItemCapture::DrainReady()
	{
		// what is on disk: known once the pack is read (no capture is queued before that)
		const bool indexed = IconStore::IndexReady();
		for (auto& k : IconStore::TakeNewDiskKeys()) diskKeys_.insert(std::move(k));
		if (indexed) indexSeen_ = true;

		for (auto& r : IconStore::TakeReady(16)) {
			reading_.erase(r.key);
			making_.erase(r.key);
			if (!r.ok) {
				if (r.captured) failed_.insert(r.key);
				else diskKeys_.erase(r.key);  // gone or broken on disk: may be captured again
				continue;
			}
			if (r.captured && !r.key.starts_with("runtime_")) diskKeys_.insert(r.key);
			if (Place(r.key, r.rgba, r.w, r.h)) ++perfUploads_;
		}
	}

	// ------------------------------------------------------------------ public API

	void ItemCapture::Startup()
	{
		IconStore::Start();
		std::scoped_lock lk(GetSingleton()->mtx_);
		CrashGuard::Load();
	}

	bool ItemCapture::IsItem(const RE::TESBoundObject* a_obj)
	{
		if (!a_obj) return false;
		switch (a_obj->GetFormType()) {
		case RE::FormType::Weapon:
		case RE::FormType::Armor:
		case RE::FormType::Ammo:
			return a_obj->GetPlayable();  // not skins, bodies, creature weapons
		case RE::FormType::Light:
			{
				const auto* l = a_obj->As<RE::TESObjectLIGH>();
				return l && l->CanBeCarried();  // a torch, not a lamp of the room
			}
		case RE::FormType::Misc:
		case RE::FormType::AlchemyItem:
		case RE::FormType::Ingredient:
		case RE::FormType::Book:
		case RE::FormType::Scroll:
		case RE::FormType::KeyMaster:
		case RE::FormType::SoulGem:
		case RE::FormType::Apparatus:
			return true;
		default:
			return false;  // statics, furniture, the world's own meshes: never into the icon scene uninvited
		}
	}

	const ItemSprite* ItemCapture::GetSprite(RE::TESBoundObject* a_obj, bool a_queue)
	{
		std::scoped_lock lk(mtx_);
		if (!a_obj) return nullptr;
		std::string key = MakeKey(a_obj);
		if (key.empty()) key = std::format("runtime_{:08X}", a_obj->GetFormID());
		if (const auto* s = Lookup(key)) return s;
		if (a_queue && indexSeen_ && (native_ || !disabled_) && !queued_.contains(a_obj) && Wanted(key) && CanCapture(a_obj)) {
			queue_.push_back(a_obj);
			queued_.insert(a_obj);
		}
		return nullptr;
	}

	std::string ItemCapture::Want(RE::TESBoundObject* a_obj)
	{
		std::scoped_lock lk(mtx_);
		if (!a_obj || !CanCapture(a_obj)) return {};
		std::string key = MakeKey(a_obj);
		if (key.empty()) key = std::format("runtime_{:08X}", a_obj->GetFormID());
		if (native_ && indexSeen_ && Wanted(key)) {
			if (queued_.insert(a_obj).second) {
				queue_.push_front(a_obj);
			} else if (const auto it = std::ranges::find(queue_, a_obj); it != queue_.end() && it != queue_.begin()) {
				queue_.erase(it);
				queue_.push_front(a_obj);
			}
		}
		return key;
	}

	const ItemSprite* ItemCapture::Find(const std::string& a_key, bool& a_coming)
	{
		std::scoped_lock lk(mtx_);
		a_coming = false;
		if (a_key.empty()) return nullptr;
		if (const auto* s = Lookup(a_key)) return s;
		// the engine's way makes icons in the inventory only: what is not on the disk is not coming
		a_coming = reading_.contains(a_key) || making_.contains(a_key) || (native_ && !failed_.contains(a_key) && !CrashGuard::s_skip.contains(a_key));
		return nullptr;
	}

	const ItemSprite* ItemCapture::GetSpriteByKey(std::string_view a_plugin, RE::FormID a_localId)
	{
		std::scoped_lock lk(mtx_);
		if (a_plugin.empty() || a_localId == 0) return nullptr;
		return Lookup(std::format("{}_{:06x}", FormUtils::ToLower(a_plugin), a_localId));
	}

	void ItemCapture::Prioritize(RE::TESBoundObject* a_obj)
	{
		std::scoped_lock lk(mtx_);
		if (!a_obj || !queued_.contains(a_obj) || job_.obj == a_obj) return;
		if (const auto it = std::ranges::find(queue_, a_obj); it != queue_.end() && it != queue_.begin()) {
			queue_.erase(it);
			queue_.push_front(a_obj);
		}
	}

	bool ItemCapture::QueueBackground(RE::TESBoundObject* a_obj, bool a_front)
	{
		std::scoped_lock lk(mtx_);
		// forms made at runtime (0xFF) may go with the cell or the save: only the plugins' own; only items
		if (!a_obj || !indexSeen_ || (disabled_ && !native_) || a_obj->IsDynamicForm() || bgQueued_.contains(a_obj) || queued_.contains(a_obj) || !IsItem(a_obj) ||
		    !CanCapture(a_obj)) {
			return false;
		}
		if (!Wanted(MakeKey(a_obj))) return false;
		if (a_front) bg_.push_front(a_obj);
		else bg_.push_back(a_obj);
		bgQueued_.insert(a_obj);
		return true;
	}

	std::size_t ItemCapture::BackgroundSize() const
	{
		std::scoped_lock lk(mtx_);
		return bg_.size();
	}

	void ItemCapture::ClearBackground()
	{
		std::scoped_lock lk(mtx_);
		bg_.clear();
		bgQueued_.clear();
	}

	std::size_t ItemCapture::QueueSize() const
	{
		std::scoped_lock lk(mtx_);
		return queue_.size() + (job_.obj ? 1 : 0);
	}

	std::size_t ItemCapture::CachedCount() const
	{
		std::scoped_lock lk(mtx_);
		return icons_.size();
	}

	std::size_t ItemCapture::QueueAllInventory()
	{
		std::scoped_lock lk(mtx_);
		auto*            player = RE::PlayerCharacter::GetSingleton();
		if (!player) return 0;
		std::size_t n = 0;
		for (auto& [obj, data] : player->GetInventory()) {
			if (data.first <= 0 || !obj) continue;
			const auto before = queue_.size();
			GetSprite(obj, true);
			n += queue_.size() - before;
		}
		return n;
	}

	void ItemCapture::ResetCache(bool a_deleteDisk)
	{
		std::scoped_lock lk(mtx_);
		atlas_.Clear();
		icons_.clear();
		failed_.clear();
		reading_.clear();
		if (a_deleteDisk) {
			CrashGuard::ClearSkip();
			IconStore::ResetAll();
			NifIconRenderer::ClearTextureCache();
			diskKeys_.clear();
		}
	}


	void ItemCapture::RequestLive(RE::TESBoundObject* a_obj, float a_yawDeg, float a_pitchDeg, ImVec4 a_backdrop)
	{
		std::scoped_lock lk(mtx_);
		if (!a_obj || !CanCapture(a_obj) || CrashGuard::s_skip.contains(MakeKey(a_obj))) {
			liveObj_ = nullptr;
			return;
		}
		if (a_obj != liveObj_) liveSettle_ = 0;
		liveObj_ = a_obj;
		liveYaw_ = a_yawDeg;
		livePitch_ = a_pitchDeg;
		liveBackdrop_[0] = a_backdrop.x;
		liveBackdrop_[1] = a_backdrop.y;
		liveBackdrop_[2] = a_backdrop.z;
		liveBackdrop_[3] = 1.0f;
		liveRequestFrame_ = frame_;
	}

	bool ItemCapture::GetLive(RE::TESBoundObject* a_obj, ImTextureID& a_tex, ImVec2& a_uv0, ImVec2& a_uv1, float& a_aspect) const
	{
		std::scoped_lock lk(mtx_);
		if (!a_obj || a_obj != liveShown_ || !liveSrv_) return false;
		a_tex = reinterpret_cast<ImTextureID>(liveSrv_);
		a_uv0 = ImVec2(0.0f, 0.0f);
		a_uv1 = liveUv1_;
		a_aspect = liveAspect_;
		return true;
	}

	// ------------------------------------------------------------------ the own renderer

	void ItemCapture::SetNativeRenderer(bool a_native)
	{
		const bool ok = a_native && NifIconRenderer::Start();
		std::scoped_lock lk(mtx_);
		if (ok == native_) return;
		native_ = ok;
		logger::info("[ItemCapture] icons: {}.", native_ ? "the own renderer (no engine scene)" : "the engine's item scene");
	}

	bool ItemCapture::SubmitNative(RE::TESBoundObject* a_obj, const std::string& a_key)
	{
		NifIconRenderer::Request r;
		r.key = a_key;
		r.iconSize = iconSize_;
		r.brightness = brightness_;
		r.save = !a_key.starts_with("runtime_");
		bool ok = false;
		Utils::SafeStage("ItemCapture.NativeRequest", a_obj->GetFormID(), [&]() {
			RE::TESModel* m = GroundModelOf(a_obj);
			const char*   path = m ? m->GetModel() : nullptr;
			if (!path || !*path) return;
			r.model = path;
			if (auto* sw = m->GetAsModelTextureSwap(); sw && sw->alternateTextures) {
				for (std::uint32_t i = 0; i < sw->numAlternateTextures; ++i) {
					const auto& alt = sw->alternateTextures[i];
					if (!alt.textureSet) continue;
					NifIconRenderer::TextureSwap t;
					const char* shape = alt.name3D.c_str();
					t.shape = shape ? shape : "";
					for (std::size_t k = 0; k < t.textures.size(); ++k) {
						const char* tex = alt.textureSet->textures[k].textureName.c_str();
						t.textures[k] = tex ? tex : "";
					}
					r.swaps.push_back(std::move(t));
				}
			}
			ok = true;
		});
		if (!ok) {
			failed_.insert(a_key);
			return false;
		}
		CrashGuard::Arm(a_key);  // a crash on the renderer's thread names the item at the next start too
		nativeKey_ = a_key;
		making_.insert(a_key);
		NifIconRenderer::Submit(std::move(r));
		return true;
	}

	void ItemCapture::DispatchNative()
	{
		for (auto& d : NifIconRenderer::TakeDone()) {
			if (d.key == nativeKey_) {
				nativeKey_.clear();
				CrashGuard::Disarm();
			}
			if (!d.ok) {
				making_.erase(d.key);
				if (NifIconRenderer::Available()) failed_.insert(d.key);  // else: the engine path may try it
			}
		}
		if (!NifIconRenderer::Available()) {
			native_ = false;
			logger::warn("[ItemCapture] the own renderer could not start: icons come from the engine's item scene.");
			return;
		}
		// one at a time; the disk thread keeps up
		if (!indexSeen_ || !nativeKey_.empty() || NifIconRenderer::Pending() > 0 || IconStore::Backlog() >= kBgBacklog * 2) return;
		while (!queue_.empty()) {
			auto* obj = queue_.front();
			queue_.pop_front();
			queued_.erase(obj);
			std::string key = MakeKey(obj);
			if (key.empty()) key = std::format("runtime_{:08X}", obj->GetFormID());
			if (CrashGuard::s_skip.contains(key) || !Wanted(key) || !CanCapture(obj)) continue;
			if (SubmitNative(obj, key)) return;
		}
		// the background: what is on screen always comes first
		if (frame_ - lastNativeBgFrame_ < 2 || IconStore::Backlog() >= kBgBacklog) return;
		while (!bg_.empty()) {
			auto* obj = bg_.front();
			bg_.pop_front();
			bgQueued_.erase(obj);
			const std::string key = MakeKey(obj);
			if (CrashGuard::s_skip.contains(key) || !Wanted(key) || !IsItem(obj) || !CanCapture(obj)) continue;
			if (SubmitNative(obj, key)) {
				lastNativeBgFrame_ = frame_;
				return;
			}
		}
	}

	// ------------------------------------------------------------------ per frame

	void ItemCapture::OnRevert()
	{
		std::scoped_lock lk(mtx_);
		// another save or a new game: a scene begun now belongs to another world (OnMenuOpen never reuses
		// one across this); forms created at runtime (0xFF) are gone and their ids are reused
		++world_;
		queue_.clear();
		queued_.clear();
		bg_.clear();
		bgQueued_.clear();
		job_ = {};
		liveObj_ = nullptr;
		liveShown_ = nullptr;
		std::vector<std::string> runtime;
		for (const auto& [k, e] : icons_) {
			if (k.starts_with("runtime_")) runtime.push_back(k);
		}
		for (const auto& k : runtime) Drop(k);
		std::erase_if(failed_, [](const std::string& a_k) { return a_k.starts_with("runtime_"); });
		// a read-back still in flight for one of them would put it back as an icon
		if (rb_.pending && rb_.key.starts_with("runtime_")) rb_.pending = false;
		if (!sceneUp_) {
			loaded_ = nullptr;
			rotatedNode_ = nullptr;
		}
	}

	void ItemCapture::TickAlways(bool a_mainThread)
	{
		std::scoped_lock lk(mtx_);
		const auto t0 = std::chrono::steady_clock::now();
		++frame_;
		DrainReady();
		if (native_ && a_mainThread) DispatchNative();  // forms are read here: the game's thread only
		if (!menuOpen_) {
			if (rb_.pending) FinishReadback();
			if (teardownPending_ && a_mainThread) TryEndScene();  // End3D is the game's: never from the loading thread
		}
		perfUs_ += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
		// what the icons cost (captures, uploads) - written down when a second of it is heavy
		static auto s_since = std::chrono::steady_clock::now();
		if (const auto now = std::chrono::steady_clock::now(); now - s_since >= std::chrono::seconds(1)) {
			if (perfUs_ > 20000) {
				logger::warn("[Perf] icons: {:.1f} ms in the last second ({} upload(s), {} reading, {} in the making, {} queued, {} background, disk thread backlog {}).",
					perfUs_ / 1000.0, perfUploads_, reading_.size(), making_.size(), queue_.size(), bg_.size(), IconStore::Backlog());
			}
			perfUs_ = 0;
			perfUploads_ = 0;
			s_since = now;
		}
	}

	void ItemCapture::PostDisplay()
	{
		std::scoped_lock lk(mtx_);
		const auto t0 = std::chrono::steady_clock::now();
		struct Timer
		{
			ItemCapture* self;
			std::chrono::steady_clock::time_point t0;
			~Timer() { self->perfUs_ += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()); }
		} timer{ this, t0 };
		if (!menuOpen_ || unsupportedSurface_ || disabled_) return;
		auto* mgr = RE::Inventory3DManager::GetSingleton();
		if (!mgr) return;
		if (native_ && !sceneUp_) {
			// the icons are drawn elsewhere: the engine's scene only for the live preview, only when asked
			if (!liveObj_ || frame_ - liveRequestFrame_ > 3 || mgr->tempRef) return;
			BeginOwnScene();
			if (!sceneUp_) return;
			logger::info("[ItemCapture] Begin3D for the live preview.");
		}
		if (!sceneUp_) return;
		if (!OwnsScene()) {
			// never load into a scene that is not ours (one without its reference crashes at End3D)
			LoseScene("replaced by another item scene while our window is open");
			if (mgr->tempRef) return;  // someone else's scene is up: wait for the next open
			BeginOwnScene();           // nobody's: begin ours again
			if (!sceneUp_) return;
			logger::info("[ItemCapture] Begin3D again (queue {}).", queue_.size());
		}

		if (rb_.pending && !FinishReadback()) return;

		// Self-heal: a load that never landed (scene reset on the same frame etc.).
		{
			auto& rt = mgr->GetRuntimeData();
			if (loaded_ && rt.loadedModels.empty() && !rt.loadTask) {
				Utils::SafeStage("ItemCapture.Reload", loaded_->GetFormID(), [&]() { mgr->LoadInventoryItem(loaded_, nullptr); });
			}
		}

		// ---- icon queue first (the own renderer takes them in TickAlways instead) ----
		while (!native_ && !job_.obj && !queue_.empty()) {
			auto* obj = queue_.front();
			queue_.pop_front();
			queued_.erase(obj);
			std::string key = MakeKey(obj);
			if (key.empty()) key = std::format("runtime_{:08X}", obj->GetFormID());
			if (!Wanted(key) || !CanCapture(obj)) continue;
			job_ = Job{ obj, std::move(key), 0, 0, false };
		}
		// ---- then the background, while nothing on screen waits (no live preview either) ----
		// one now and then (not every frame), and only while the disk thread keeps up with the last ones
		const bool liveWanted = liveObj_ && frame_ - liveRequestFrame_ <= 3;
		const bool bgTurn = frame_ - lastBgFrame_ >= kBgGapFrames && IconStore::Backlog() < kBgBacklog && !rb_.pending;
		while (!native_ && !job_.obj && queue_.empty() && !liveWanted && bgTurn && !bg_.empty()) {
			auto* obj = bg_.front();
			bg_.pop_front();
			bgQueued_.erase(obj);
			const std::string key = MakeKey(obj);
			if (!Wanted(key) || !IsItem(obj) || !CanCapture(obj)) continue;
			job_ = Job{ obj, key, 0, 0, false, true };
			lastBgFrame_ = frame_;
		}

		if (job_.obj) {
			if (loaded_ != job_.obj) {
				LoadModel(job_.obj);
				job_.settle = 0;
				liveShown_ = nullptr;
			}
			auto* model = FindLoadedModel(job_.obj);
			if (!ModelReady(model)) {
				PumpRender();
				if (++job_.frames > kLoadTimeoutFrames) {
					auto& rt = mgr->GetRuntimeData();
					logger::info("[ItemCapture] '{}' never finished loading (models={}, loadTask={}, found={}); using the fallback icon.",
						job_.key, rt.loadedModels.size(), rt.loadTask ? 1 : 0, model ? 1 : 0);
					failed_.insert(job_.key);
					job_ = {};
					CrashGuard::Disarm();
				}
				return;
			}
			if (rotatedNode_ == model) {
				model->local.rotate = savedRotate_;
				rotatedNode_ = nullptr;
			}
			ParkModelAtScreenCenter(model);
			if (++job_.settle < kSettleFrames) return;
			rb_.key = job_.key;
			if (!CaptureFrame(model, true, kMatteBlack)) {
				if (++job_.frames > kLoadTimeoutFrames) {
					failed_.insert(job_.key);
					job_ = {};
					CrashGuard::Disarm();
				}
				return;
			}
			job_ = {};
			CrashGuard::Disarm();
			return;
		}

		// ---- live inspect when the queue is idle ----
		if (!liveObj_ || frame_ - liveRequestFrame_ > 3) return;
		if (loaded_ != liveObj_) {
			LoadModel(liveObj_);
			liveSettle_ = 0;
			liveShown_ = nullptr;
		}
		auto* model = FindLoadedModel(liveObj_);
		if (!ModelReady(model)) {
			PumpRender();
			return;
		}
		if (rotatedNode_ != model) {
			savedRotate_ = model->local.rotate;
			rotatedNode_ = model;
		}
		constexpr float kDeg = 0.017453292f;
		RE::NiMatrix3 spin;
		spin.SetEulerAnglesXYZ(livePitch_ * kDeg, 0.0f, liveYaw_ * kDeg);
		model->local.rotate = spin * savedRotate_;
		ParkModelAtScreenCenter(model);
		if (++liveSettle_ < 2) return;
		if (CaptureFrame(model, false, liveBackdrop_)) {
			liveShown_ = liveObj_;
			CrashGuard::Disarm();
		}
	}
}
