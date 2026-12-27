#pragma once

// The player's own files (presets, skins, layouts, the doll, favourites...) live apart from the mod:
//   Documents/My Games/<Skyrim>/EleriumUI/<the game's folder>/
// so that updating or removing the mod never touches them. What the mod ships stays in
//   Data/SKSE/Plugins/EleriumUI/
// Every file is looked for among the player's first, then among the mod's; it is always written to the
// player's. Paths given here are relative to those two folders ("Presets/Name.json").

namespace Elerium::UserFiles
{
	std::filesystem::path ModRoot();
	std::filesystem::path Root();
	void                  SetRoot(const std::filesystem::path& a_dir);  // another place for them (the offline test bench)

	std::filesystem::path Find(const std::filesystem::path& a_rel);  // the player's file if there is one, else the mod's (there or not)
	std::filesystem::path Own(const std::filesystem::path& a_rel);   // where it is written
	std::filesystem::path Json(std::string_view a_sub, std::string_view a_name);  // "Presets", "Name" -> Presets/Name.json

	// the *.json files of a folder in both places, without the extension; each name once, sorted
	std::vector<std::string> Names(std::string_view a_sub);
	bool                     IsShipped(const std::filesystem::path& a_rel);  // a file the mod came with
	bool                     Exists(const std::filesystem::path& a_rel);  // in either place
	bool                     Erase(const std::filesystem::path& a_rel);   // from both

	// Copies the player's files older versions kept in the mod's folder. The old ones are left alone; what is
	// in the player's folder already is never overwritten.
	void Adopt();

	void OpenFolder(const std::filesystem::path& a_dir);  // in Explorer; returns at once
}
