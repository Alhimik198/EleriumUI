#include "UI/Localization.h"
#include "Core/Config.h"

namespace Elerium::UI
{
	UiLang GetUiLanguage()
	{
		return Core::ConfigManager::GetSingleton()->IsRussianFast()
		           ? UiLang::Russian
		           : UiLang::English;
	}

	void SetUiLanguage(UiLang a_lang)
	{
		Core::ConfigManager::GetSingleton()->Update([a_lang](Core::PluginConfig& c) {
			c.language = (a_lang == UiLang::Russian) ? "ru" : "en";
		});
	}

	const char* Tr(const char* a_en, const char* a_ru)
	{
		return Core::ConfigManager::GetSingleton()->IsRussianFast() ? a_ru : a_en;
	}
}
