#pragma once

namespace Elerium::Utils::KeyCodes
{
	struct KeyInfo
	{
		int         scanCode{ 0 };
		const char* name{ "" };
		const char* shortName{ "" };
		bool        isMouse{ false };
		bool        isGamepad{ false };
	};

	const std::vector<KeyInfo>& GetAllKeys();
	std::string                 ScanCodeToName(int a_scanCode);
	std::string                 ScanCodeToShortName(int a_scanCode);
	std::string                 FormatKeyBadge(int a_scanCode);
	std::optional<int>          ParseKeyNameOrCode(std::string_view a_text);
	int                         InputEventToDXScanCode(const RE::ButtonEvent* a_btn);
	bool                        IsValidScanCode(int a_scanCode);
}
