#pragma once

// One place for every setting of Elerium UI outside the HUD canvas: a list of pages on the left (with a
// search that jumps to a setting), the page on the right. A window of its own, the same one from Studio's bar
// and from the inventory's gear. The values are the keys of EleriumUI.ini.

namespace Elerium::UI
{
	enum class SettingsPage : int
	{
		General = 0,  // language, the interface scale, the window style, the wizard, the editor
		Inventory,    // the window, the character, the bag, the icons
		Menus,        // which of the game's menus Elerium replaces, looting
		Look,         // the window skin, the Tab menu, sleep / wait
		Keys,         // every key in one list
		Advanced,     // the icons' upkeep, files, the profiler, the SDK
		Diagnostics,  // what is wrong and why; a report to a file
		Simple,       // the simple mode: the style, the size, what is on the screen
		Themes,       // the whole look by a picture; the first in the list
		COUNT
	};

	class SettingsCenter
	{
	public:
		static SettingsCenter* GetSingleton();

		// the window, at a_pos / a_size when it opens; a_open cleared by its close box
		void RenderWindow(bool& a_open, ImVec2 a_pos, ImVec2 a_size);

		void SetPage(SettingsPage a_p) { page_ = a_p; }
		SettingsPage GetPage() const noexcept { return page_; }
		void CancelKeyCapture();
		// the simple mode's page; a_studio: as Studio's panel (what is not of the HUD left out)
		void DrawSimple(bool a_studio);
		void SetSimple(bool a_on);
		void OpenFirstPage();  // the settings opened as a whole: the main page of the mode
		void ResetPage(SettingsPage a_p);  // the page's settings back to their defaults

	private:
		SettingsCenter() = default;

		void DrawBody();
		void DrawGeneral();
		void DrawLanguage();
		void DrawScale();
		void DrawElements();
		void DrawKeys();
		void DrawMenus();
		void DrawLoot();
		void DrawLook();
		void DrawPerf();
		void DrawAdvanced();

		// a key button: click, then press a key (a_combo: with Ctrl / Shift / Alt); Esc clears it when a_canClear,
		// otherwise keeps it
		void KeyButton(int a_id, std::uint32_t a_cur, bool a_combo, bool a_canClear, const char* a_unset,
			std::function<void(std::uint32_t)> a_set, float a_width = 220.0f);

		SettingsPage page_{ SettingsPage::Themes };
		std::string  search_;
		int          capturing_{ -1 };
		float        scaleEdit_{ 0.0f };  // the interface scale while its slider is dragged; 0: not
	};
}
