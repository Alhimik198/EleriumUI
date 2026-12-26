#pragma once

namespace Elerium::UI
{
	class OverlayRenderer
	{
	public:
		static OverlayRenderer* GetSingleton();

		void Install();  // kPostPostLoad (main thread)
		void SetGameReady() noexcept { gameReady_.store(true, std::memory_order_release); }
		bool IsInstalled() const noexcept { return hookInstalled_; }

		void SetEditorOpen(bool a_open);
		bool IsEditorOpen() const noexcept { return editorOpen_.load(std::memory_order_acquire); }
		void SetInventoryOpen(bool a_open);
		bool IsInventoryOpen() const noexcept { return inventoryOpen_.load(std::memory_order_acquire); }
		void SetSetupOpen(bool a_open);
		bool IsSetupOpen() const noexcept { return setupOpen_.load(std::memory_order_acquire); }
		// Editor or inventory: ImGui owns mouse + keyboard - but not while the game asks something in a
		// message box (a confirmation from a hidden vanilla menu underneath ours): that box gets the input.
		bool IsInteractive() const noexcept { return IsEditorOpen() || IsSetupOpen() || (IsInventoryOpen() && !GameMessageBoxUp()); }
		static bool GameMessageBoxUp() noexcept;

		void AddMouseWheel(float a_delta);
		// the wheel turned with Ctrl held over the inventory this frame (it then does not scroll): the cells' size
		float CtrlWheel() const noexcept { return ctrlWheel_; }
		void LockGameControls(bool a_lock);
		void ResetGameControlsOnLoad();

		void SetKeyCaptureActive(bool a_active) { keyCaptureActive_.store(a_active, std::memory_order_release); }
		bool IsKeyCaptureActive() const noexcept { return keyCaptureActive_.load(std::memory_order_acquire); }
		void RequestSaveUiIni() { saveIniRequested_.store(true, std::memory_order_release); }
		// a text field of ours had the keyboard in the last frame (read from the input thread, which
		// must not touch ImGui: it has no ImGui context of its own)
		bool WantsTextInput() const noexcept { return wantsTextInput_.load(std::memory_order_acquire); }

		// A pointer of ours for scripts (SPF): events for ImGui alone, one step a frame, only while a window of
		// Elerium's is up. Windows' own cursor is neither moved nor pressed; the player's mouse has the pointer
		// back once it moves, or after half a minute. Main thread.
		struct PointerStep
		{
			std::optional<ImVec2> pos;           // of the screen, 0..1
			int                   button{ -1 };  // 0 left, 1 right, 2 middle
			bool                  down{ false };
			float                 wheel{ 0.0f };
			std::string           text;
			ImGuiKey              key{ ImGuiKey_None };  // down as `down` says
			std::optional<int>    mods;  // ImGuiMod_ bits held from this step on
		};
		struct PointerState
		{
			ImVec2        pos{};  // 0..1
			bool          held{ false };  // it is ours now
			std::string   window, root;   // under the pointer; empty: none of ours
			std::uint32_t item{ 0 }, active{ 0 };  // ImGui's ids
			bool          textField{ false };
			bool          popup{ false };
		};
		void                QueuePointer(std::vector<PointerStep> a_steps);
		bool                PointerBusy() const noexcept { return !pointerSteps_.empty() || pointerSettle_ > 0; }
		const PointerState& GetPointer() const noexcept { return pointer_; }
		// the frame's part of it, before ImGui::NewFrame and before ImGui::Render (the bench calls them too)
		bool DrivePointer(ImGuiIO& a_io, bool a_interactive, bool a_inventory);  // true: the pointer is ours this frame
		void ReadPointer();

		// the window style ([General] ui_theme) put on again at the start of the next frame of ours
		void RequestThemeApply() noexcept { themeApply_.store(true, std::memory_order_release); }

		void ResetRendererCaches();

	private:
		OverlayRenderer() = default;

		struct EndFrameHook
		{
			static void thunk(std::uint32_t a_windowID);
			static inline REL::Relocation<decltype(thunk)> orig;
		};

		static LRESULT CALLBACK WndProcHook(HWND a_hwnd, UINT a_msg, WPARAM a_wParam, LPARAM a_lParam);

		bool InitImGui();
		void ReleasePointer(ImGuiIO& a_io);
		// a_mainThread false: the frame is drawn by the loading-screen thread (main menu, loading, the first
		// frame after it): only our own windows, nothing that reads the game
		void RenderFrame(bool a_editorOpen, bool a_hudEnabled, bool a_mainThread);
		void SaveUiIniAsync();

		// Our ImGui context made current for a scope, under one lock: the frame can be drawn on the
		// loading-screen thread while the window procedure runs on the main thread, and ImGui (its
		// current context included) is not thread-safe. a_waitMs < 0 waits as long as it takes;
		// otherwise Ok() says whether the lock came in time.
		class ScopedContext
		{
		public:
			explicit ScopedContext(ImGuiContext* a_ours, int a_waitMs = -1);
			~ScopedContext();
			ScopedContext(const ScopedContext&) = delete;
			ScopedContext& operator=(const ScopedContext&) = delete;
			bool Ok() const noexcept { return ok_; }

		private:
			std::unique_lock<std::recursive_timed_mutex> lock_;
			ImGuiContext*                                previous_{ nullptr };
			bool                                         switched_{ false };
			bool                                         ok_{ false };
		};

		static inline std::atomic<WNDPROC> origWndProc_{ nullptr };

		bool                  hookInstalled_{ false };
		std::atomic<bool>     imguiInitialized_{ false };
		std::atomic<bool>     gameReady_{ false };  // kDataLoaded: before it the frame hook only calls on
		ImGuiContext*         imguiContext_{ nullptr };
		std::filesystem::path uiIniPath_;

		std::atomic<bool>  editorOpen_{ false };
		std::atomic<bool>  inventoryOpen_{ false };
		std::atomic<bool>  setupOpen_{ false };  // the setup wizard
		std::atomic<bool>  keyCaptureActive_{ false };
		std::atomic<bool>  saveIniRequested_{ false };
		std::atomic<bool>  wantsTextInput_{ false };
		std::atomic<bool>  themeApply_{ false };
		bool               textFont_{ false };  // the real UI font is loaded: its size follows the interface scale live
		static constexpr float kTextSize = 17.5f;
		std::atomic<float> pendingWheel_{ 0.0f };
		std::uint32_t      disabledControlFlags_{ 0 };
		float              ctrlWheel_{ 0.0f };
		std::deque<PointerStep> pointerSteps_;
		PointerState            pointer_{};
		int                     pointerSettle_{ 0 };  // frames still to draw before the answer is read
		int                     pointerMods_{ 0 };
		std::array<bool, 3>     pointerDown_{};
		std::vector<ImGuiKey>   pointerKeys_;
		POINT                   pointerReal_{};  // where the player's cursor was
		std::chrono::steady_clock::time_point pointerUntil_{};

		UINT                    targetWidth_{ 0 };
		UINT                    targetHeight_{ 0 };
		ID3D11RenderTargetView* cachedRtvPtr_{ nullptr };
		UINT                    cachedRtvW_{ 0 };
		UINT                    cachedRtvH_{ 0 };

		HWND                                  hwnd_{ nullptr };
		ID3D11Device*                         device_{ nullptr };
		ID3D11DeviceContext*                  context_{ nullptr };
		std::chrono::steady_clock::time_point lastRenderTp_{};
		std::chrono::steady_clock::time_point lastHookTp_{};
		std::uint64_t                         lastTelemetryUs_{ 0 };
		// what it was made of: the vanilla HUD, the player's data, actors, compass, profiles, other mods' APIs
		std::array<std::uint32_t, 6>          telemetryPartsUs_{};
		std::string                           TelemetryParts() const;
	};
}
