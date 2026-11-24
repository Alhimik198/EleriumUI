#pragma once

namespace Elerium::UI
{
	class EditorWindow
	{
	public:
		static EditorWindow* GetSingleton();

		void Render();
		void CancelKeyCaptures();
		bool ShouldSuppressCanvasDrag() const noexcept { return suppressCanvasDrag_; }

	private:
		EditorWindow() = default;

		void RenderCompactBar();
		void RenderToolbar();
		void RenderWidgetsTab();
		void RenderVanillaHudTab();
		void RenderSettingsTab();

		bool        capturingEditorKey_{ false };
		bool        capturingHudKey_{ false };
		bool        suppressCanvasDrag_{ false };
		std::string newPresetName_{ "MyCustomHUD" };
		std::string newSkinName_{ "MyCustomSkin" };
		std::string presetFeedback_;
		int         addWidgetKindIdx_{ 0 };

		bool  winGeomInit_{ false };
		bool  winGeomDirty_{ false };
		float lastPosX_{ 0.0f };
		float lastPosY_{ 0.0f };
		float lastW_{ 0.0f };
		float lastH_{ 0.0f };
	};
}
