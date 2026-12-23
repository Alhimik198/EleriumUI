#pragma once

namespace Elerium::UI
{
	enum class UiLang : std::uint8_t
	{
		English = 0,
		Russian = 1
	};

	UiLang      GetUiLanguage();
	void        SetUiLanguage(UiLang a_lang);
	const char* Tr(const char* a_en, const char* a_ru);

	// A string pair kept in a table (an array, a struct): name() gives it in the UI language.
	// tools/export_strings.py collects TrP(<English>, <Russian>) like Tr(...), so other languages see it.
	struct TrPair
	{
		const char* en{ "" };
		const char* ru{ "" };
		const char* operator()() const { return Tr(en, ru); }
	};
	constexpr TrPair TrP(const char* a_en, const char* a_ru) { return { a_en, a_ru }; }

	// A word after a number: TrN(n, <one>, <many>, <ru one>, <ru 2-4>, <ru 5+>), all literals.
	// A Lang file has <one>, <many> and "<many>:few" (Ukrainian, Polish, Czech... 2-4; missing = <many>).
	const char* TrN(int a_n, const char* a_en1, const char* a_enMany, const char* a_ru1, const char* a_ruFew, const char* a_ruMany);

	// Other languages from Data/SKSE/Plugins/EleriumUI/Lang/<code>.json:
	//   { "language": "de", "name": "Deutsch", "strings": { "<the English text>": "<translation>", ... } }
	// A string missing from the file stays English. Lang/template.json lists every string (English and
	// Russian) - made by tools/export_strings.py.
	struct LangFile
	{
		std::string code, name;
	};
	std::vector<LangFile> AvailableLanguages();  // en, ru, then the files in Lang/ by name (read once; codes in lower case)
	void                  RefreshLanguages();    // read Lang/ again on the next AvailableLanguages()
	void                  SetUiLanguageCode(std::string_view a_code);
}
