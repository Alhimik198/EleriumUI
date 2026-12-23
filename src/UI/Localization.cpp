#include "UI/Localization.h"
#include "Core/Config.h"
#include "Utils/FormUtils.h"

namespace Elerium::UI
{
	namespace
	{
		struct SvHash
		{
			using is_transparent = void;
			std::size_t operator()(std::string_view a_s) const noexcept { return std::hash<std::string_view>{}(a_s); }
		};
		using Table = std::unordered_map<std::string, std::string, SvHash, std::equal_to<>>;

		std::filesystem::path LangDir() { return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "Lang"; }

		// the table in use; earlier ones are kept (a string handed out may still be drawn)
		std::mutex                          g_loadLock;
		std::vector<std::unique_ptr<Table>> g_tables;
		std::atomic<const Table*>           g_active{ nullptr };
		std::string                         g_activeCode;

		// the list of Lang/ files: read once (the settings ask every frame)
		std::mutex            g_listLock;
		std::vector<LangFile> g_list;
		bool                  g_listRead{ false };

		void Activate(const std::string& a_rawCode)
		{
			const std::string a_code = FormUtils::ToLower(a_rawCode);
			std::scoped_lock  lk(g_loadLock);
			if (a_code == g_activeCode) return;
			g_activeCode = a_code;
			if (a_code.empty() || a_code == "en" || a_code == "ru") {
				g_active.store(nullptr, std::memory_order_release);
				return;
			}
			auto t = std::make_unique<Table>();
			try {
				std::ifstream in(LangDir() / (a_code + ".json"), std::ios::binary);
				if (in) {
					const auto j = nlohmann::json::parse(in, nullptr, true, true);
					if (j.contains("strings") && j["strings"].is_object()) {
						for (auto& [k, v] : j["strings"].items()) {
							if (v.is_string() && !v.get<std::string>().empty()) (*t)[k] = v.get<std::string>();
						}
					}
				}
				logger::info("[Lang] '{}': {} string(s).", a_code, t->size());
			} catch (const std::exception& e) {
				logger::warn("[Lang] Lang/{}.json not read: {}", a_code, e.what());
			}
			g_active.store(t.get(), std::memory_order_release);
			g_tables.push_back(std::move(t));
		}
	}

	UiLang GetUiLanguage()
	{
		return Core::ConfigManager::GetSingleton()->IsRussianFast()
		           ? UiLang::Russian
		           : UiLang::English;
	}

	void SetUiLanguage(UiLang a_lang)
	{
		SetUiLanguageCode(a_lang == UiLang::Russian ? "ru" : "en");
	}

	void SetUiLanguageCode(std::string_view a_code)
	{
		const std::string code = FormUtils::ToLower(a_code);
		Core::ConfigManager::GetSingleton()->Update([code](Core::PluginConfig& c) { c.language = code; });
		Activate(code);
	}

	void RefreshLanguages()
	{
		std::scoped_lock lk(g_listLock);
		g_listRead = false;
	}

	std::vector<LangFile> AvailableLanguages()
	{
		std::scoped_lock lk(g_listLock);
		if (g_listRead) return g_list;
		std::vector<LangFile> out;
		std::error_code       ec;
		for (const auto& e : std::filesystem::directory_iterator(LangDir(), ec)) {
			if (!e.is_regular_file() || FormUtils::ToLower(FormUtils::PathToUtf8(e.path().extension())) != ".json") continue;
			// the ini's code is lower case: zh_CN.json is "zh_cn"
			const std::string code = FormUtils::ToLower(FormUtils::PathToUtf8(e.path().stem()));
			if (code == "en" || code == "ru" || code.starts_with("template")) continue;
			LangFile f{ code, code };
			try {
				std::ifstream in(e.path(), std::ios::binary);
				const auto    j = nlohmann::json::parse(in, nullptr, true, true);
				if (j.contains("name") && j["name"].is_string()) f.name = j["name"].get<std::string>();
			} catch (...) {
			}
			out.push_back(std::move(f));
		}
		std::ranges::sort(out, [](const LangFile& a, const LangFile& b) { return a.name < b.name; });
		out.insert(out.begin(), { LangFile{ "en", "English" }, LangFile{ "ru", "Русский" } });
		g_list = std::move(out);
		g_listRead = true;
		return g_list;
	}

	const char* TrN(int a_n, const char* a_en1, const char* a_enMany, const char* a_ru1, const char* a_ruFew, const char* a_ruMany)
	{
		const int  n = a_n < 0 ? -a_n : a_n;
		const int  m10 = n % 10, m100 = n % 100;
		const bool few = m10 >= 2 && m10 <= 4 && (m100 < 12 || m100 > 14);
		auto*      cfg = Core::ConfigManager::GetSingleton();
		if (cfg->IsRussianFast()) return m10 == 1 && m100 != 11 ? a_ru1 : few ? a_ruFew : a_ruMany;
		const std::string code = cfg->Get().language;
		const bool eastSlavic = code == "uk" || code == "be";
		const bool westSlavic = code == "pl" || code == "cs" || code == "sk";
		if (eastSlavic ? m10 == 1 && m100 != 11 : n == 1) return Tr(a_en1, a_ru1);
		if ((eastSlavic || westSlavic) && few) {
			const Table* t = g_active.load(std::memory_order_acquire);
			if (t) {
				const std::string key = std::string(a_enMany) + ":few";
				if (const auto it = t->find(std::string_view(key)); it != t->end()) return it->second.c_str();
			}
		}
		return Tr(a_enMany, a_ruMany);
	}

	const char* Tr(const char* a_en, const char* a_ru)
	{
		auto* cfg = Core::ConfigManager::GetSingleton();
		if (cfg->IsRussianFast()) return a_ru;
		const Table* t = g_active.load(std::memory_order_acquire);
		if (!t) {
			// first call, or the language came from the ini: load the file once
			static std::atomic<bool> s_checked{ false };
			if (!s_checked.exchange(true)) {
				const auto code = cfg->Get().language;
				if (code != "en" && code != "ru") {
					Activate(code);
					t = g_active.load(std::memory_order_acquire);
				}
			}
			if (!t) return a_en;
		}
		if (const auto it = t->find(std::string_view(a_en)); it != t->end()) return it->second.c_str();
		return a_en;
	}
}
