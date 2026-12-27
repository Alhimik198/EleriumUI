#pragma once

#include "UI/MenuSkin.h"

// Themes: the whole look, chosen by a picture. The ready-made ones are the bundles (Bundles.h), the player's own are
// sets (.elerium, ShareSet.h). One puts on what is ticked: where the HUD's widgets stand, the HUD's colours, the
// windows, the icons. Before every change what was there is kept (theme_history.json in the player's folder), so it
// can be brought back, after a restart too.

namespace Elerium::UI
{
	class Themes
	{
	public:
		enum Part : int
		{
			kLayout = 1,   // where the HUD's widgets are, which there are
			kColours = 2,  // the HUD's
			kWindows = 4,  // the inventory and the other windows, the Tab menu
			kIcons = 8,
			kAll = 15
		};
		static constexpr const char* kPartKeys[] = { "layout", "colours", "windows", "icons" };

		struct Look
		{
			std::string           id;    // a bundle's id; the player's: "my:" and the name
			std::string           name, note;
			std::string           preview;  // a picture; empty: drawn from the colours
			bool                  mine{ false };
			std::filesystem::path file;
			// for the drawn picture
			MenuSkin              skin;
			std::array<ImVec4, 3> bars{};
			ImVec4                hudBack{}, hudEdge{};
		};

		static Themes* GetSingleton();

		// main thread, all of it
		const std::vector<Look>& List(bool a_rescan = false);
		bool Apply(const std::string& a_id, int a_parts, std::string& a_msg);
		bool SaveMine(std::string_view a_name, std::string& a_msg);  // the look in use, under a name
		bool EraseMine(const std::string& a_id, std::string& a_msg);
		void Remember(const std::string& a_what);  // keeps the look in use, before something changes it
		std::string BackTo() const;                // what "bring back" would undo; empty: nothing
		std::string AgainTo() const;
		bool Back(std::string& a_msg);
		bool First(std::string& a_msg);  // to what was before the first change of all
		bool HasFirst() const { return before_.size() > 1; }
		bool Again(std::string& a_msg);  // what was brought back put on again

		// What a theme or a change of colours writes to is never the player's own file: a copy, "Name (theme)", which
		// the next ones go on using.
		static bool        IsCopy(std::string_view a_name);
		// a free one, or one made here before that nobody has changed by hand since
		static std::string CopyName(std::string_view a_sub, std::string_view a_base);
		static bool        OwnPresetAside(std::string& a_msg);  // before a change to the preset in use: go on with a copy

		struct Tune
		{
			ImVec4 accent{ 0.93f, 0.76f, 0.42f, 1.0f }, back{ 0.05f, 0.05f, 0.05f, 1.0f };
			float  opacity{ 1.0f }, text{ 1.0f };
		};
		static Tune Current();
		void        Set(const Tune& a_t);  // windows and HUD at once; the changes go to copies of ready-made skins and presets

		void DrawPage();
		void DrawTiles(bool a_brief);  // with the ticks and "bring back"; brief: the simple mode
		// a small window with some of everything in a skin's colours, and the HUD's bars under it
		static void DrawSample(ImDrawList* a_dl, ImVec2 a_min, ImVec2 a_max, const Look& a_look, float a_opacity, float a_text);
		static Look InUse();

	private:
		using Json = nlohmann::json;
		Themes() = default;
		void  Read();
		void  Write() const;
		Json  Now(const std::string& a_what) const;
		bool  PutOn(const Json& a_j);
		bool  Swap(std::vector<Json>& a_from, std::vector<Json>& a_to, std::string& a_msg);

		std::vector<Look> list_;
		bool               scanned_{ false }, read_{ false };
		std::vector<Json>  before_, after_;  // the newest last; the first of before_ is never dropped
		// what the copies looked like when they were made or changed here: "Presets/Name" -> fingerprints
		std::map<std::string, std::vector<std::string>> made_;
		bool               KnownCopy(const std::string& a_key, const Json& a_body);
		bool               OnlyOurs();  // the copies in use, if any, are as they were left here
		void               Mark();
		std::string        msg_, name_, erase_;
		bool               bad_{ false };
		Tune               edit_{};
		bool               editing_{ false }, tuned_{ false };
	};
}
