#pragma once

#include "UI/Localization.h"

// "Why does it not work / show twice / crash": the mod's own answer, one page and one file.
// Looked at when the page opens and on "Check again" only; nothing runs in ordinary play.

namespace Elerium::UI
{
	class Diagnostics
	{
	public:
		enum class Level : int
		{
			Good = 0,
			Look,   // worth a look
			Broken
		};
		struct Fix
		{
			std::string           label;
			std::function<void()> run;
			bool                  recheck{ true };  // looked at again after it
		};
		struct Row
		{
			Level            level{ Level::Good };
			std::string      text;
			std::string      detail;
			std::vector<Fix> fixes;
			std::string      more;  // the particulars: in the report, on the page when pointed at
		};
		struct Group
		{
			std::string      name;
			std::vector<Row> rows;
		};

		static Diagnostics* GetSingleton();

		void Check();  // begins to look; the answers come about a second later (in Draw)
		void Draw();   // the page
		void SaveReport();

		// "Skyrim 1.6.1170 (AE), SKSE 2.2.6": told once at start
		void SetVersions(std::string a_text);

		// what became of one of the game's menus that Elerium replaces (InventoryMenu's sink)
		enum class Menu : int
		{
			Ours = 0,   // asked for ours; Opened() confirms
			Switched,   // the key "vanilla menus for a while"
			Yielded,    // left to a hand-crafting mod
			Gamepad,
			NoTarget    // the container / merchant was not found
		};
		void Note(std::string_view a_menu, Menu a_what, std::string_view a_who = {});
		void Opened();

	private:
		Diagnostics() = default;
		void Build();
		void AddHiding(Group& a_g);
		void AddMenus(Group& a_g);
		void StartFiles();  // many small files, through a mod manager's folders: read on a thread of its own
		void AddFiles(Group& a_g, const std::string& a_folder);
		void AddSmoothness(Group& a_g);
		static void Sort(Group& a_g);
		std::string ReportText() const;

		using Clock = std::chrono::steady_clock;
		struct MenuNote
		{
			Menu              what{ Menu::Ours };
			std::string       who;
			bool              opened{ false };
			Clock::time_point at{};
		};
		std::mutex                      lock_;  // guards menus_ and versions_
		std::map<std::string, MenuNote> menus_;
		std::string                     versions_;

		std::vector<Group> groups_;
		std::future<Group> files_;
		bool               checking_{ false };
		Clock::time_point  begun_{};
		double             lastDrawn_{ -10.0 };
	};
}
