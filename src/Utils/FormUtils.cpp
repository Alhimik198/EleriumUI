#include "Utils/FormUtils.h"

namespace Elerium::FormUtils
{
	std::string Trim(std::string_view a_str)
	{
		const auto first = a_str.find_first_not_of(" \t\r\n");
		if (first == std::string_view::npos) {
			return {};
		}
		const auto last = a_str.find_last_not_of(" \t\r\n");
		return std::string(a_str.substr(first, last - first + 1));
	}

	std::vector<std::string> Split(std::string_view a_str, std::string_view a_delim)
	{
		std::vector<std::string> result;
		std::size_t              start = 0;
		while (start <= a_str.size()) {
			const auto pos = a_str.find(a_delim, start);
			if (pos == std::string_view::npos) {
				result.emplace_back(a_str.substr(start));
				break;
			}
			result.emplace_back(a_str.substr(start, pos - start));
			start = pos + a_delim.size();
		}
		return result;
	}

	std::string ToLower(std::string_view a_str)
	{
		std::string out(a_str);
		for (char& ch : out) {
			ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
		}
		return out;
	}

	bool IEquals(std::string_view a_a, std::string_view a_b)
	{
		if (a_a.size() != a_b.size()) {
			return false;
		}
		for (std::size_t i = 0; i < a_a.size(); ++i) {
			if (std::tolower(static_cast<unsigned char>(a_a[i])) !=
			    std::tolower(static_cast<unsigned char>(a_b[i]))) {
				return false;
			}
		}
		return true;
	}

	bool IContains(std::string_view a_haystack, std::string_view a_needle)
	{
		if (a_needle.empty()) return true;
		if (a_needle.size() > a_haystack.size()) return false;
		const auto it = std::search(
			a_haystack.begin(), a_haystack.end(),
			a_needle.begin(), a_needle.end(),
			[](char a, char b) {
				return std::tolower(static_cast<unsigned char>(a)) ==
				       std::tolower(static_cast<unsigned char>(b));
			});
		return it != a_haystack.end();
	}

	bool EndsWithIgnoreCase(std::string_view a_str, std::string_view a_suffix)
	{
		if (a_str.size() < a_suffix.size()) {
			return false;
		}
		return IEquals(a_str.substr(a_str.size() - a_suffix.size()), a_suffix);
	}

	bool StartsWithIgnoreCase(std::string_view a_str, std::string_view a_prefix)
	{
		if (a_str.size() < a_prefix.size()) {
			return false;
		}
		return IEquals(a_str.substr(0, a_prefix.size()), a_prefix);
	}

	std::string PathToUtf8(const std::filesystem::path& a_path)
	{
		try {
			const auto u8 = a_path.u8string();
			return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
		} catch (...) {
			return "<unrepresentable-path>";
		}
	}

	std::filesystem::path Utf8ToPath(std::string_view a_utf8)
	{
		if (a_utf8.empty()) return {};
		const int wide = ::MultiByteToWideChar(CP_UTF8, 0, a_utf8.data(), static_cast<int>(a_utf8.size()), nullptr, 0);
		if (wide <= 0) return std::filesystem::path(std::string(a_utf8));
		std::wstring buf(static_cast<std::size_t>(wide), L'\0');
		::MultiByteToWideChar(CP_UTF8, 0, a_utf8.data(), static_cast<int>(a_utf8.size()), buf.data(), wide);
		return std::filesystem::path(buf);
	}

	std::string TruncateUtf8(std::string_view a_str, std::size_t a_maxBytes, std::string_view a_suffix)
	{
		if (a_str.size() <= a_maxBytes) {
			return std::string(a_str);
		}
		if (a_maxBytes <= a_suffix.size()) {
			return std::string(a_suffix.substr(0, a_maxBytes));
		}
		std::size_t cut = a_maxBytes - a_suffix.size();
		while (cut > 0 && (static_cast<unsigned char>(a_str[cut]) & 0xC0u) == 0x80u) {
			--cut;
		}
		std::string out(a_str.substr(0, cut));
		out.append(a_suffix);
		return out;
	}

	std::string FormatTimestampNow()
	{
		const auto now = std::chrono::system_clock::now();
		const auto t = std::chrono::system_clock::to_time_t(now);
		std::tm    tmBuf{};
		localtime_s(&tmBuf, &t);
		return std::format("{:04d}-{:02d}-{:02d} {:02d}:{:02d}:{:02d}",
			tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday,
			tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
	}

	std::string SanitizeFilename(std::string_view a_name)
	{
		std::string out = Trim(a_name);
		for (char& ch : out) {
			switch (ch) {
			case '<':
			case '>':
			case ':':
			case '"':
			case '/':
			case '\\':
			case '|':
			case '?':
			case '*':
				ch = '_';
				break;
			default:
				if (static_cast<unsigned char>(ch) < 32) {
					ch = '_';
				}
				break;
			}
		}
		while (!out.empty() && (out.back() == '.' || out.back() == ' ')) {
			out.pop_back();
		}
		return out;
	}

	bool WriteTextFileAtomic(const std::filesystem::path& a_path, std::string_view a_content)
	{
		if (a_path.empty()) return false;
		std::error_code ec;
		if (a_path.has_parent_path()) {
			std::filesystem::create_directories(a_path.parent_path(), ec);
		}
		auto tmp = a_path;
		tmp += ".tmp";
		{
			std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
			if (!ofs.is_open()) {
				logger::error("[FileIO] Failed to open temp file for write: {}", PathToUtf8(tmp));
				return false;
			}
			ofs.write(a_content.data(), static_cast<std::streamsize>(a_content.size()));
			ofs.flush();
			if (!ofs.good()) {
				logger::error("[FileIO] Failed writing temp file: {}", PathToUtf8(tmp));
				return false;
			}
		}
		std::filesystem::rename(tmp, a_path, ec);
		if (ec) {
			std::filesystem::copy_file(tmp, a_path, std::filesystem::copy_options::overwrite_existing, ec);
			std::error_code rmEc;
			std::filesystem::remove(tmp, rmEc);
			if (ec) {
				logger::error("[FileIO] Failed atomic replace {}: {}", PathToUtf8(a_path), ec.message());
				return false;
			}
		}
		return true;
	}

	std::string GetDisplayName(const RE::TESForm* a_form)
	{
		if (!a_form) return {};
		if (const char* full = a_form->GetName(); full && full[0] != '\0') {
			return full;
		}
		if (const char* edid = a_form->GetFormEditorID(); edid && edid[0] != '\0') {
			return edid;
		}
		return std::format("0x{:08X}", a_form->GetFormID());
	}
}
