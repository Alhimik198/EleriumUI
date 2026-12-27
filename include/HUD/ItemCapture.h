#pragma once

// Real 3D item thumbnails: the item's own model is rendered by the engine (Inventory3DManager, the
// same path the vanilla inventory uses) into the back buffer, copied out over a black and a white
// backdrop and read back. The rest happens off the game's threads (HUD::IconStore): matting, scaling,
// the PNG, the disk cache (one pack file). The finished icons live in video memory in atlas pages
// (HUD::IconAtlas); the least recently shown leave when a page class is full and come back from disk.
//
// The own renderer (HUD::NifIconRenderer, icon_renderer = native, the default) draws the icons on a
// thread of its own instead, at any time (the menu need not be open); the engine's scene is then begun
// only for the live 3D preview. What follows is the engine path (icon_renderer = engine, or when the
// own renderer cannot start).
//
// Capturing is only possible while the Elerium inventory menu is open (kCustomRendering +
// kPausesGame menu, see UI::InventoryMenu): its PostDisplay() is the one place where
// Inventory3DManager::Render() draws. Everything here is guarded by one lock; icons are only dropped
// from video memory in TickAlways (the overlay's frame start), so a pointer from GetSprite holds for
// the rest of that frame.

#include "HUD/IconAtlas.h"

#include <deque>

namespace Elerium::UI
{
	struct BenchAccess;
}

namespace Elerium::HUD
{
	struct ItemSprite
	{
		ImTextureID               texId{};
		ID3D11ShaderResourceView* srv{ nullptr };  // the atlas page (not this icon's own)
		ImVec2                    uv0{ 0.0f, 0.0f };
		ImVec2                    uv1{ 1.0f, 1.0f };
		int                       width{ 0 };
		int                       height{ 0 };
	};

	class ItemCapture
	{
	public:
		static ItemCapture* GetSingleton();

		// ---- lifecycle ----
		static void Startup();  // kDataLoaded: the disk side (IconStore) starts reading its pack
		void OnMenuOpen();      // (UI::InventoryMenu)
		void OnMenuClose();
		void PostDisplay();   // capture work for this frame (inside the menu's UI render pass)
		void TickAlways(bool a_mainThread);    // every frame from the overlay hook: finished icons in, old ones out, teardown
		void OnRevert();      // another save / a new game: runtime forms die, the old world's scene is not reused

		// ---- queries ----
		// The icon of an object, or nullptr while it is not in video memory yet (asked from disk then; when
		// nothing is on disk either and a_queue is set, it is queued for capture - which runs only while
		// the menu is open).
		const ItemSprite* GetSprite(RE::TESBoundObject* a_obj, bool a_queue);
		// HUD path: lookup by plugin + local FormID (what the equipment telemetry carries).
		// What the HUD shows (hands, arrows, quick slots). Want: the game's thread; the icon is asked for before all
		// others when it is not there; returns its key, empty when there can be none. Find: any time by that key;
		// a_coming: not there yet, but on its way.
		std::string       Want(RE::TESBoundObject* a_obj);
		const ItemSprite* Find(const std::string& a_key, bool& a_coming);
		const ItemSprite* GetSpriteByKey(std::string_view a_plugin, RE::FormID a_localId);
		void              Prioritize(RE::TESBoundObject* a_obj);  // move to the front of the queue
		// Background queue (HUD::IconPrewarm): taken only while the icon queue is empty, no live preview
		// runs and the disk thread keeps up, one now and then - what is on screen always comes first.
		bool              QueueBackground(RE::TESBoundObject* a_obj, bool a_front = false);
		std::size_t       BackgroundSize() const;
		void              ClearBackground();

		static bool        CanCapture(const RE::TESBoundObject* a_obj);
		static bool        IsItem(const RE::TESBoundObject* a_obj);  // a thing one carries (not a spell's display object)
		static std::string MakeKey(const RE::TESForm* a_form);

		// ---- live 3D inspect (rotating preview) ----
		// Call every frame while the preview is visible. The preview only runs while the icon
		// queue is idle (one engine scene is shared).
		void RequestLive(RE::TESBoundObject* a_obj, float a_yawDeg, float a_pitchDeg, ImVec4 a_backdrop);
		bool GetLive(RE::TESBoundObject* a_obj, ImTextureID& a_tex, ImVec2& a_uv0, ImVec2& a_uv1, float& a_aspect) const;

		// ---- status / maintenance ----
		std::size_t QueueSize() const;
		std::size_t CachedCount() const;  // in video memory
		bool        IsSceneRunning() const noexcept { return sceneUp_; }
		bool        IsSupported() const noexcept { return !unsupportedSurface_; }
		std::size_t QueueAllInventory();   // queue every player item that has no icon yet
		void        ResetCache(bool a_deleteDisk);
		void        SetIconSize(int a_px) noexcept { iconSize_ = std::clamp(a_px, 48, 256); }
		// icon_renderer: true = the own renderer (started here when it is not yet), false = the engine's scene
		void        SetNativeRenderer(bool a_native);
		bool        UsesNativeRenderer() const noexcept { return native_; }
		// Dark captures are lifted towards this mean brightness (0..1, 0 = as rendered). New captures only.
		void        SetBrightness(float a_target) noexcept { brightness_ = std::clamp(a_target, 0.0f, 0.8f); }

	private:
		friend struct UI::BenchAccess;  // tools/bench
		ItemCapture() = default;

		struct Job
		{
			RE::TESBoundObject* obj{ nullptr };
			std::string         key;
			int                 frames{ 0 };
			int                 settle{ 0 };
			bool                live{ false };
			bool                background{ false };  // from the prewarm queue
		};

		struct Readback
		{
			ID3D11Texture2D* stageBlack{ nullptr };
			ID3D11Texture2D* stageWhite{ nullptr };
			int              w{ 0 };
			int              h{ 0 };
			int              waitFrames{ 0 };
			DXGI_FORMAT      fmt{ DXGI_FORMAT_UNKNOWN };
			std::string      key;
			bool             pending{ false };
		};

		struct Entry
		{
			ItemSprite      sprite;
			IconAtlas::Slot slot;
			int             lastUsed{ 0 };
		};

		bool  EnsureSurfaceTextures(ID3D11Device* a_dev, const D3D11_TEXTURE2D_DESC& a_bb);
		void  ReleaseSurfaceTextures();
		bool  EnsureStaging(ID3D11Device* a_dev, int a_w, int a_h, DXGI_FORMAT a_fmt);
		void  ReleaseStaging();

		// The engine has one item scene. A vanilla item menu (container, inventory, magic, barter...)
		// opened while ours waits for its teardown begins and ends it too: Begin3D puts its own
		// temporary reference in, End3D clears it, and End3D on a scene without one crashes on the
		// first armor in it. So the scene is ours only while the manager still holds the reference our
		// own Begin3D made; End3D / loads only then.
		bool  OwnsScene() const;
		void  BeginOwnScene();
		void  LoseScene(const char* a_why);  // someone else ended / took the scene: forget it, no End3D
		bool  SceneSafeToTearDown(const char** a_why) const;
		bool  TryEndScene();
		bool  ResetSceneIfFull();
		RE::NiAVObject* FindModel(RE::TESBoundObject* a_obj) const;
		void  LoadModel(RE::TESBoundObject* a_obj);
		bool  ModelReady(RE::NiAVObject* a_model) const;
		bool  PumpRender();
		bool  NodeInScene(const RE::NiAVObject* a_node) const;
		RE::NiAVObject* FindLoadedModel(RE::TESBoundObject* a_obj) const;
		bool  ProjectModel(RE::NiAVObject* a_model, ImVec2& a_center, float& a_radiusPx) const;
		void  ParkModelAtScreenCenter(RE::NiAVObject* a_model);

		bool  CaptureFrame(RE::NiAVObject* a_model, bool a_matte, const float a_backdrop[4]);
		bool  FinishReadback();
		const ItemSprite* Lookup(const std::string& a_key);   // in video memory, or asked from disk
		void  DrainReady();                                   // finished icons from the disk thread
		bool  Place(const std::string& a_key, const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h);
		bool  EvictOldest(int a_sizeClass);
		void  Drop(const std::string& a_key);
		bool  Wanted(const std::string& a_key) const;  // not shown, on disk, being read or made, or failed
		void  DispatchNative();                        // the own renderer's turn (game thread): its results in, the next item out
		bool  SubmitNative(RE::TESBoundObject* a_obj, const std::string& a_key);

		float               brightness_{ 0.0f };
		bool                native_{ false };
		std::string         nativeKey_;   // the item on the own renderer now (one at a time: the crash guard names it)
		int                 lastNativeBgFrame_{ -1000 };

		// scene
		bool                sceneUp_{ false };
		bool                menuOpen_{ false };
		bool                teardownPending_{ false };
		int                 teardownFrames_{ 0 };
		std::uint32_t       world_{ 0 };       // +1 on every load / new game
		std::uint32_t       sceneWorld_{ 0 };  // the world the scene was begun in
		RE::TESObjectREFR*  sceneRef_{ nullptr };  // the manager's temporary reference our Begin3D made (identity only)
		bool                disabled_{ false };  // a scene of an old world could not be ended: no captures this session
		RE::TESBoundObject* loaded_{ nullptr };
		RE::NiAVObject*     rotatedNode_{ nullptr };
		RE::NiMatrix3       savedRotate_{};

		// queues
		std::deque<RE::TESBoundObject*>         queue_;
		std::unordered_set<RE::TESBoundObject*> queued_;
		std::deque<RE::TESBoundObject*>         bg_;  // background (prewarm)
		std::unordered_set<RE::TESBoundObject*> bgQueued_;
		int                                     lastBgFrame_{ -1000 };
		std::unordered_set<std::string>         failed_;
		std::unordered_set<std::string>         reading_;   // asked from disk
		std::unordered_set<std::string>         making_;    // a capture on the disk thread
		Job                                     job_{};
		Readback                                rb_{};

		// live preview
		RE::TESBoundObject* liveObj_{ nullptr };
		RE::TESBoundObject* liveShown_{ nullptr };
		float               liveYaw_{ 0.0f };
		float               livePitch_{ 0.0f };
		float               liveBackdrop_[4]{ 0.05f, 0.05f, 0.06f, 1.0f };
		int                 liveRequestFrame_{ -100 };
		int                 liveSettle_{ 0 };
		ImVec2              liveUv1_{ 0.0f, 0.0f };
		float               liveAspect_{ 1.0f };

		// textures
		ID3D11Texture2D*          scratch_{ nullptr };   // full back-buffer copy (restore)
		ID3D11Texture2D*          capBlack_{ nullptr };  // capture rect over black
		ID3D11Texture2D*          capWhite_{ nullptr };  // capture rect over white
		ID3D11Texture2D*          liveTex_{ nullptr };
		ID3D11ShaderResourceView* liveSrv_{ nullptr };
		D3D11_TEXTURE2D_DESC      surfDesc_{};
		bool                      unsupportedSurface_{ false };
		static constexpr int      kCapMax = 1024;

		// icons
		IconAtlas                              atlas_;
		std::unordered_map<std::string, Entry> icons_;     // in video memory
		std::unordered_set<std::string>        diskKeys_;  // in the pack
		bool                                   indexSeen_{ false };  // the pack has been read: captures may be queued
		int                                    frame_{ 0 };
		int                                    iconSize_{ 128 };

		// timing ([Perf])
		std::uint64_t perfUs_{ 0 };
		int           perfUploads_{ 0 };

		mutable std::recursive_mutex mtx_;
	};
}
