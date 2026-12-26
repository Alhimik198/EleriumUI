#include <map>
#include "Utils/FormUtils.h"

namespace Elerium::FormUtils
{
	std::string PlainText(std::string_view a_text, bool a_lines)
	{
		std::string out;
		const auto  put = [&](char c) {
			if (c == '\r' || c == '\t') c = ' ';
			if (c == '\n' && !a_lines) c = ' ';
			if (c == ' ' && (out.empty() || out.back() == ' ' || out.back() == '\n')) return;
			if (c == '\n') {
				while (!out.empty() && out.back() == ' ') out.pop_back();
				if (out.empty() || out.ends_with("\n\n")) return;
			}
			out.push_back(c);
		};
		for (std::size_t i = 0; i < a_text.size(); ++i) {
			if (a_text[i] == '<' && i + 1 < a_text.size() && (a_text[i + 1] == '/' || std::isalpha(static_cast<unsigned char>(a_text[i + 1])))) {
				if (const auto end = a_text.find('>', i); end != std::string_view::npos) {
					const auto tag = ToLower(a_text.substr(i + 1, 2));
					if (tag == "br" || tag == "/p") put('\n');
					i = end;
					continue;
				}
			}
			put(a_text[i]);
		}
		return Trim(out);
	}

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

	// UTF-8 aware: ASCII, Latin-1 letters, Greek and Cyrillic (А-Я, Ё, Ѐ-Џ) are lowered; anything
	// else is copied as is (the game's names are UTF-8).
	std::string ToLower(std::string_view a_str)
	{
		std::string out;
		out.reserve(a_str.size());
		auto put = [&](char32_t c) {
			if (c < 0x80) {
				out.push_back(static_cast<char>(c));
			} else if (c < 0x800) {
				out.push_back(static_cast<char>(0xC0 | (c >> 6)));
				out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
			} else {
				out.push_back(static_cast<char>(0xE0 | (c >> 12)));
				out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
			}
		};
		for (std::size_t i = 0; i < a_str.size();) {
			const auto b = static_cast<unsigned char>(a_str[i]);
			if (b < 0x80) {
				out.push_back(static_cast<char>(b >= 'A' && b <= 'Z' ? b + 32 : b));
				++i;
				continue;
			}
			if ((b & 0xE0) == 0xC0 && i + 1 < a_str.size()) {
				char32_t c = ((b & 0x1F) << 6) | (static_cast<unsigned char>(a_str[i + 1]) & 0x3F);
				if (c >= 0x410 && c <= 0x42F) c += 0x20;                         // А-Я
				else if (c >= 0x400 && c <= 0x40F) c += 0x50;                    // Ѐ-Џ (Ё)
				else if ((c >= 0xC0 && c <= 0xDE && c != 0xD7)) c += 0x20;       // À-Þ
				else if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2) c += 0x20;      // Greek
				put(c);
				i += 2;
				continue;
			}
			out.push_back(static_cast<char>(b));  // longer sequences and stray bytes unchanged
			++i;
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

	namespace
	{
		// one writer of <file>.tmp at a time, the game's thread (a preset saved now) and the async writer
		// alike: both wrote the same .tmp and could swap halves. Recursive: the async writer holds it over
		// its "is this still the newest" check and the write. Never destroyed (a write may run at exit).
		std::recursive_mutex& FileWriteMutex()
		{
			static auto* m = new std::recursive_mutex;
			return *m;
		}
	}

	bool WriteTextFileAtomic(const std::filesystem::path& a_path, std::string_view a_content)
	{
		if (a_path.empty()) return false;
		std::scoped_lock fl(FileWriteMutex());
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

	void WriteTextFileAtomicAsync(const std::filesystem::path& a_path, std::string a_content)
	{
		// Latest content per path wins; one writer at a time, so an older snapshot can never land
		// after a newer one. Keeps disk I/O off the game's frame.
		struct Pending
		{
			std::uint64_t gen{ 0 };
			std::string   text;
		};
		// never destroyed: a detached writer may still run while the plugin's statics go at exit
		static auto&                                         s_mapMutex = *new std::mutex;
		static auto&                                         s_pending = *new std::map<std::filesystem::path, Pending>;
		static std::uint64_t                                 s_gen{ 0 };
		std::uint64_t                                        myGen;
		{
			std::scoped_lock lk(s_mapMutex);
			myGen = ++s_gen;
			s_pending[a_path] = Pending{ myGen, std::move(a_content) };
		}
		std::thread([path = a_path, myGen]() {
			std::scoped_lock wl(FileWriteMutex());
			std::string text;
			{
				std::scoped_lock lk(s_mapMutex);
				auto it = s_pending.find(path);
				if (it == s_pending.end() || it->second.gen != myGen) return;  // a newer write follows
				text = std::move(it->second.text);
				s_pending.erase(it);
			}
			WriteTextFileAtomic(path, text);
		}).detach();
	}

	std::string GetDisplayName(const RE::TESForm* a_form)
	{
		if (!a_form) return {};
		// A placed reference (NPCs) has no name record of its own: what the game shows is the
		// reference's display name (renamed / leveled actors), else its base object's name.
		if (const auto* ref = a_form->As<RE::TESObjectREFR>()) {
			if (const char* dn = const_cast<RE::TESObjectREFR*>(ref)->GetDisplayFullName(); dn && dn[0] != '\0') return dn;
			if (const auto* base = ref->GetBaseObject(); base && base != a_form) {
				if (const char* bn = base->GetName(); bn && bn[0] != '\0') return bn;
			}
		}
		if (const char* full = a_form->GetName(); full && full[0] != '\0') {
			return full;
		}
		if (const char* edid = a_form->GetFormEditorID(); edid && edid[0] != '\0') {
			return edid;
		}
		return std::format("0x{:08X}", a_form->GetFormID());
	}
	namespace
	{
		// Markup is dropped; anything else between < and > is text the game shows (it paints it, as in
		// "weaker by <25>%"): most descriptions keep their fixed numbers this way.
		bool IsMarkupTag(std::string_view a_tag)
		{
			if (a_tag.empty() || a_tag.contains('=')) return true;  // <Alias=...>, <font color='...'>
			if (a_tag.front() == '/') return true;
			std::string name;
			for (const char c : a_tag) {
				if (!std::isalpha(static_cast<unsigned char>(c))) break;
				name.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			static constexpr std::string_view kTags[] = { "mag", "dur", "area", "font", "b", "i", "u", "p", "br", "img", "a", "li", "ul", "span", "div", "textformat" };
			return !name.empty() && std::ranges::find(kTags, name) != std::end(kTags) &&
			       (name.size() == a_tag.size() || !std::isalnum(static_cast<unsigned char>(a_tag[name.size()])));
		}
	}

	std::string ExpandTextMarkup(std::string_view a_text)
	{
		std::string out;
		out.reserve(a_text.size());
		std::size_t i = 0;
		while (i < a_text.size()) {
			const char c = a_text[i];
			if (c != '<') {
				out.push_back(c);
				++i;
				continue;
			}
			const auto close = a_text.find('>', i);
			if (close == std::string_view::npos) {
				out.append(a_text.substr(i));
				break;
			}
			const std::string_view tag = a_text.substr(i + 1, close - i - 1);
			if (StartsWithIgnoreCase(tag, "global=")) {
				const std::string edid(Trim(tag.substr(7)));
				if (auto* g = RE::TESForm::LookupByEditorID<RE::TESGlobal>(edid)) {
					const float v = g->value;
					out += std::abs(v - std::round(v)) < 0.01f ? std::to_string(static_cast<long long>(std::round(v))) : std::format("{:.1f}", v);
				}
			} else if (!IsMarkupTag(tag)) {
				out.append(tag);
			}
			i = close + 1;
		}
		return out;
	}

	std::string ItemDescription(RE::TESForm* a_form)
	{
		if (!a_form) return {};
		static std::mutex                                 lock;
		static std::unordered_map<RE::FormID, std::string> cache;
		{
			std::scoped_lock lk(lock);
			if (const auto it = cache.find(a_form->GetFormID()); it != cache.end()) return it->second;
		}
		std::string text;
		if (auto* d = a_form->As<RE::TESDescription>()) {
			RE::BSString s;
			// a book's DESC is its text: the item card shows its CNAM
			d->GetDescription(s, a_form, a_form->Is(RE::FormType::Book) ? 'MANC' : 'CSED');
			if (s.c_str()) text = Trim(ExpandTextMarkup(s.c_str()));
		}
		std::scoped_lock lk(lock);
		if (cache.size() > 4096) cache.clear();
		cache[a_form->GetFormID()] = text;
		return text;
	}

	namespace
	{
		bool ListMatches(const RE::BGSListForm* a_list, const RE::TESForm* a_form, const RE::BGSKeywordForm* a_kw, int a_depth)
		{
			if (!a_list || a_depth > 4) return false;
			bool hit = false;
			a_list->ForEachForm([&](RE::TESForm* a_f) {
				if (!a_f) return RE::BSContainer::ForEachResult::kContinue;
				if (a_f == a_form) hit = true;
				else if (const auto* kw = a_f->As<RE::BGSKeyword>(); kw && a_kw && a_kw->HasKeyword(kw)) hit = true;
				else if (const auto* sub = a_f->As<RE::BGSListForm>(); sub && sub != a_list) hit = ListMatches(sub, a_form, a_kw, a_depth + 1);
				return hit ? RE::BSContainer::ForEachResult::kStop : RE::BSContainer::ForEachResult::kContinue;
			});
			return hit;
		}
	}

	bool FormListMatches(const RE::BGSListForm* a_list, const RE::TESForm* a_form)
	{
		if (!a_list || !a_form) return false;
		return ListMatches(a_list, a_form, a_form->As<RE::BGSKeywordForm>(), 0);
	}

	void UnEquipSpell(RE::PlayerCharacter* a_pc, RE::SpellItem* a_spell, int a_slot)
	{
		auto* aem = RE::ActorEquipManager::GetSingleton();
		if (!aem || !a_pc || !a_spell) return;
		using func_t = void (*)(RE::ActorEquipManager*, RE::Actor*, RE::SpellItem*, int);
		static REL::Relocation<func_t> func{ RELOCATION_ID(37947, 38903) };
		func(aem, a_pc, a_spell, a_slot);
	}

	void UnEquipShout(RE::PlayerCharacter* a_pc, RE::TESShout* a_shout)
	{
		auto* aem = RE::ActorEquipManager::GetSingleton();
		if (!aem || !a_pc || !a_shout) return;
		using func_t = void (*)(RE::ActorEquipManager*, RE::Actor*, RE::TESShout*);
		static REL::Relocation<func_t> func{ RELOCATION_ID(37948, 38904) };
		func(aem, a_pc, a_shout);
	}}
