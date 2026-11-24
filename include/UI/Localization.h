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
}
