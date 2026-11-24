#pragma once

namespace Elerium::FormUtils
{
	std::string              Trim(std::string_view a_str);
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
	std::string GetDisplayName(const RE::TESForm* a_form);
}
