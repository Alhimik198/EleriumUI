#pragma once

#include "HUD/HudTypes.h"

// Elerium UI Studio, the HUD editor: a bar on top, the list on the left, the panel of what is chosen on the
// right, and the screen itself between them as the canvas. The settings that are not of the HUD open from
// the bar in their own window (SettingsCenter), the same one as in the inventory.

namespace Elerium::UI
{
	class EditorWindow
	{
	public:
		static EditorWindow* GetSingleton();

		void Render();
		void CancelKeyCaptures();
		bool ShouldSuppressCanvasDrag() const noexcept { return suppressCanvasDrag_; }

		// what the right panel shows
		enum class View : int
		{
			Presets = 0,  // presets, bundles, skins, the HUD as a whole
			Widget,       // the selected widget
			Elements,     // who draws what: Elerium, the game, nobody; other mods' HUDs
			World         // bars over heads, damage numbers
		};
		View GetView() const noexcept { return view_; }
		void SetView(View a_v) { view_ = a_v; listFollow_ = a_v == View::Widget; }
		bool SettingsShown() const noexcept { return settingsOpen_; }
		void ShowSettings(bool a_on) { settingsOpen_ = a_on; }

	private:
		EditorWindow() = default;

		void RenderExternalFrames();
		void RenderBar();
		void RenderList();
		void RenderPanel();
		void RenderInspector();                                // EditorInspector.cpp
		void RenderWidgetMenu(const HUD::HudWidgetConfig& a_w);  // the selected widget's actions; EditorInspector.cpp
		void RenderElements();
		void RenderOtherHuds();

		View        view_{ View::Presets };
		bool        settingsOpen_{ false };
		bool        allOfWidget_{ false };  // the simple mode: every setting of the widget asked for
		bool        undoArmed_{ true };  // the next change in the inspector starts a new undo step
		bool        suppressCanvasDrag_{ false };
		bool        listFollow_{ false };  // the list scrolls to the widget clicked on the canvas
		std::string extDragKey_;
		ImVec2      extDragLast_{};
		std::string newPresetName_;
		std::string newSkinName_;
		std::string presetFeedback_;
	};
}
