#pragma once

namespace Elerium::FormUtils
{
	std::string              Trim(std::string_view a_str);
	// the words of a text of the game's made for its movies: without <font ...>, <br> and the like; a_lines: line breaks
	// kept (else spaces). A "<" that begins no tag stays
	std::string              PlainText(std::string_view a_text, bool a_lines);
	std::vector<std::string> Split(std::string_view a_str, std::string_view a_delim);
	std::string              ToLower(std::string_view a_str);
	bool                     IEquals(std::string_view a_a, std::string_view a_b);
	bool                     IContains(std::string_view a_haystack, std::string_view a_needle);
	bool                     EndsWithIgnoreCase(std::string_view a_str, std::string_view a_suffix);
	bool                     StartsWithIgnoreCase(std::string_view a_str, std::string_view a_prefix);

	std::string           PathToUtf8(const std::filesystem::path& a_path);
	std::filesystem::path Utf8ToPath(std::string_view a_utf8);
	std::string           TruncateUtf8(std::string_view a_str, std::size_t a_maxBytes, std::string_view a_suffix = "...");
	std::string           FormatTimestampNow();
	std::string           SanitizeFilename(std::string_view a_name);

	bool        WriteTextFileAtomic(const std::filesystem::path& a_path, std::string_view a_content);
	void        WriteTextFileAtomicAsync(const std::filesystem::path& a_path, std::string a_content);  // off-thread, latest wins
	std::string GetDisplayName(const RE::TESForm* a_form);
	// A description as the game shows it: <Global=EditorID> becomes the global's value (Survival Mode,
	// Ordinator and many others use it), any other markup (<font ...>, <b>) is dropped.
	std::string ExpandTextMarkup(std::string_view a_text);
	// An item's own description (TESDescription, through the game's GetDescription, so description
	// mods that hook it show theirs); cached per form. Empty when it has none.
	std::string ItemDescription(RE::TESForm* a_form);
	// Is the form in a form list as the game reads one: the form itself, one of its keywords, or the same
	// through a list nested in the list (gift filters and vendor lists are often keyword lists)
	bool FormListMatches(const RE::BGSListForm* a_list, const RE::TESForm* a_form);

	// The game's own "unequip spell / shout" (what Wheeler calls; BSD-3, dTry). a_slot: 0 left hand,
	// 1 right hand, 2 voice (a power).
	void UnEquipSpell(RE::PlayerCharacter* a_pc, RE::SpellItem* a_spell, int a_slot);
	void UnEquipShout(RE::PlayerCharacter* a_pc, RE::TESShout* a_shout);
}
