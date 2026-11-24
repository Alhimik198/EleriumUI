#pragma once

namespace Elerium::UI
{
	class OverlayRenderer
	{
	public:
		static OverlayRenderer* GetSingleton();

		void Install();
		bool IsInstalled() const noexcept { return hookInstalled_; }

		void SetEditorOpen(bool a_open);
		bool IsEditorOpen() const noexcept { return editorOpen_.load(std::memory_order_acquire); }

		void AddMouseWheel(float a_delta);
		void LockGameControls(bool a_lock);
		void ResetGameControlsOnLoad();

		void SetKeyCaptureActive(bool a_active) { keyCaptureActive_.store(a_active, std::memory_order_release); }
		bool IsKeyCaptureActive() const noexcept { return keyCaptureActive_.load(std::memory_order_acquire); }
		void RequestSaveUiIni() { saveIniRequested_.store(true, std::memory_order_release); }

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
		void RenderFrame(bool a_editorOpen, bool a_hudEnabled);
		void SaveUiIniAsync();

		class ScopedContext
		{
		public:
			explicit ScopedContext(ImGuiContext* a_ours);
			~ScopedContext();
			ScopedContext(const ScopedContext&) = delete;
			ScopedContext& operator=(const ScopedContext&) = delete;

		private:
			ImGuiContext* previous_{ nullptr };
			bool          switched_{ false };
		};

		static inline WNDPROC origWndProc_{ nullptr };

		bool                  hookInstalled_{ false };
		bool                  imguiInitialized_{ false };
		ImGuiContext*         imguiContext_{ nullptr };
		std::filesystem::path uiIniPath_;

		std::atomic<bool>  editorOpen_{ false };
		std::atomic<bool>  keyCaptureActive_{ false };
		std::atomic<bool>  saveIniRequested_{ false };
		std::atomic<float> pendingWheel_{ 0.0f };
		std::uint32_t      disabledControlFlags_{ 0 };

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
	};
}
