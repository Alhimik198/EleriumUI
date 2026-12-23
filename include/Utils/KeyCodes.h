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
	std::string                 FormatKeyCap(int a_scanCode);  // short, for a slot's corner
	std::optional<int>          ParseKeyNameOrCode(std::string_view a_text);
	int                         InputEventToDXScanCode(const RE::ButtonEvent* a_btn);
	bool                        IsValidScanCode(int a_scanCode);

	// A key with modifiers, as one number: the scan code in the low 16 bits, Ctrl / Shift / Alt above.
	// Written and read as "Ctrl+F7", "Ctrl+Shift+F8", "Alt+F7" (ScanCodeToName / ParseKeyNameOrCode).
	inline constexpr int kModCtrl = 1 << 16;
	inline constexpr int kModShift = 1 << 17;
	inline constexpr int kModAlt = 1 << 18;
	inline constexpr int kKeyMask = 0xFFFF;
	// the pressed key a_code (a scan code) with the modifiers held now is the combo a_combo:
	// Ctrl and Alt must match; Shift must be held when the combo asks for it
	bool ComboMatches(std::uint32_t a_combo, std::uint32_t a_code);
}
