#pragma once

#include "HUD/HudTypes.h"

// The Elerium Tab menu (a replacement of the vanilla TweenMenu, [Inventory] replace_tween_menu).
// The vanilla TweenMenu stays open but invisible underneath, so Skills, Map, Wait and the journal
// open exactly as the game opens them; this window only draws the choice and starts the action.
// Layout (cross / column, scale, names, entries) is the HUD preset's ("tweenMenu"), the look is the
// window skin's (MenuSkin group "tween"). Ideas and the option-file format follow jpsteel's
// skyrim-tweenmenu (GPL-3), see docs/THIRD_PARTY.md.
namespace Elerium::UI
{
	class TweenWindow
	{
	public:
		static TweenWindow* GetSingleton();

		enum class Kind : std::uint8_t
		{
			Skills,        // the vanilla skills (constellations) through the hidden tween's own delegate
			CustomSkills,  // Custom Skills Framework: the camera goes up, then its mod event
			Journal,       // the quest journal
			Wait,          // the vanilla wait menu, as its key would open it
			Menu,          // any menu by name (InventoryMenu, MagicMenu, MapMenu, a mod's menu)
			ModEvent       // a mod event (an option file's "papyrus_event")
		};
		struct Entry
		{
			std::string id;       // "skills"... or "json:<file>"
			std::string label;    // shown (translated)
			std::string target;   // a menu name or a mod event
			Kind        kind{ Kind::Menu };
			int         category{ 0 };  // 0 top, 1 left, 2 right, 3 bottom
			int         order{ 0 };
			bool        hidden{ false };
			bool        builtIn{ true };
		};
		struct Header
		{
			int         level{ 1 };
			float       xp{ 0.0f };
			float       threshold{ 1.0f };
			bool        levelUp{ false };
			std::string date;
			std::int32_t gold{ 0 };
			float       weight{ 0.0f };
			float       weightMax{ 0.0f };
			bool        valid{ false };
		};

		// main thread
		void OnOpen();          // our menu is shown over the hidden vanilla tween
		void UpdateHeader();    // level, XP, date (and gold / weight)
		void OnClosed();        // our menu went away: runs the chosen action, or closes the vanilla tween
		void OnVanillaClosed(); // the vanilla tween closed: the wait key, if Wait was chosen
		void Tick();            // every frame: the delayed skills step, coming back from the skills
		bool Busy() const noexcept { return action_.has_value() || skillsAt_ != 0 || waitKey_ != 0; }

		// the ImGui frame
		void Render(float a_dt);                    // while our menu is up (input too)
		void DrawPreview(float a_dt);               // the Studio's preview: on the background, no input
		void DrawStudioTab();                       // Studio -> The Tab menu
		void SetVanillaVisible(bool a_visible);     // the vanilla tween's movie (main thread)

		// every entry the menu can list (built-ins and option files), with the preset's arrangement
		std::vector<Entry> Entries(const HUD::TweenLayout& a_layout);
		static const char* DefaultCategoryName(int a_cat);
		static std::string CategoryName(const HUD::TweenLayout& a_layout, int a_cat);

		// the Tab menu's parts, for its siblings (the sleep / wait panel): drawn with the Tab menu's skin (TS())
		static void        DrawPlate(ImDrawList* a_dl, ImVec2 a_c, float a_w, float a_h, float a_k, bool a_active, float a_alpha, float a_fontPx, const std::string& a_label);
		static std::string Styled(const std::string& a_s);  // upper case when the skin says so
		static void        PaintText(ImDrawList* a_dl, float a_px, ImVec2 a_pos, ImU32 a_col, const std::string& a_s, float a_shadow);
		static void        DrawBand(ImDrawList* a_dl, ImVec2 a_p0, ImVec2 a_p1, ImU32 a_col);

	private:
		TweenWindow() = default;
		void LoadOptionFiles();
		void Draw(ImDrawList* a_dl, const HUD::TweenLayout& a_layout, const std::vector<Entry>& a_entries, bool a_input, float a_dt);
		void Choose(const Entry& a_e);
		static void RunAction(const Entry& a_e);

		struct FileOption
		{
			std::string id, label, target;
			Kind        kind{ Kind::Menu };
			int         category{ 0 };
			int         priority{ 0 };
		};
		std::vector<FileOption> files_;
		bool                    filesLoaded_{ false };

		Header                  header_{};
		std::vector<Entry>      entries_;
		int                     cat_{ -1 };        // the chosen side, -1 none
		std::array<int, 4>      sel_{};            // the chosen entry of each side
		float                   shownFor_{ 0.0f }; // the fade in
		std::optional<Entry>    action_;           // chosen, runs once ours is gone
		std::uint64_t           skillsAt_{ 0 };    // the skills' second step (ms tick)
		bool                    skillsCustom_{ false };
		std::uint32_t           waitKey_{ 0 };     // Wait: the key to press once the tween is gone
		std::uint64_t           quietUntil_{ 0 };  // no re-open of ours before this (ms tick)
		float                   previewT_{ 0.0f };
		bool                    previewOn_{ true };
		bool                    closing_{ false };     // ours went away and the vanilla tween should follow
		bool                    hiddenByUs_{ false };  // the vanilla tween's movie is hidden by us
	};
}
