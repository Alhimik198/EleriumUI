#pragma once

// The whole look in one file, to keep, to move to another computer or to share: the HUD preset, its skin,
// the window skin, the Tab menu's skin, the inventory layout, and the names of the icon pack and window style.
// Files: <your folder>/Sets/<name>.elerium (JSON); sets put in Data/SKSE/Plugins/EleriumUI/Sets show too.
// Taking one never writes over a file that is there: a part whose name is taken by something else gets a new name.

namespace Elerium::UI
{
	class ShareSet
	{
	public:
		static ShareSet* GetSingleton();

		bool Export(std::string_view a_name, std::string& a_msg);
		// a_parts: Themes::Part, what of it to take
		bool Import(const std::filesystem::path& a_file, std::string& a_msg, int a_parts = 15);
		void DrawPanel();

		struct Entry
		{
			std::filesystem::path file;
			std::string           name, author, date, preset;
		};
		const std::vector<Entry>& Files(bool a_rescan);
		void                      Rescan() { scanned_ = false; }
		static bool               Read(const std::filesystem::path& a_file, nlohmann::json& a_out);  // a set, as it is

	private:
		ShareSet() = default;
		void Scan();

		std::vector<Entry> list_;
		bool               scanned_{ false };
		std::string        name_, msg_;
		bool               bad_{ false };
	};
}
