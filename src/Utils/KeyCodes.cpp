#include "Utils/KeyCodes.h"
#include "Utils/FormUtils.h"

namespace Elerium::Utils::KeyCodes
{
	namespace
	{
		const std::vector<KeyInfo> kAllKeys = {
			{ 1, "Escape", "Esc" },
			{ 2, "1", "1" }, { 3, "2", "2" }, { 4, "3", "3" }, { 5, "4", "4" },
			{ 6, "5", "5" }, { 7, "6", "6" }, { 8, "7", "7" }, { 9, "8", "8" },
			{ 10, "9", "9" }, { 11, "0", "0" }, { 12, "Minus", "-" }, { 13, "Equals", "=" },
			{ 14, "Backspace", "Bksp" }, { 15, "Tab", "Tab" },
			{ 16, "Q", "Q" }, { 17, "W", "W" }, { 18, "E", "E" }, { 19, "R", "R" },
			{ 20, "T", "T" }, { 21, "Y", "Y" }, { 22, "U", "U" }, { 23, "I", "I" },
			{ 24, "O", "O" }, { 25, "P", "P" }, { 26, "LBracket", "[" }, { 27, "RBracket", "]" },
			{ 28, "Enter", "Enter" }, { 29, "LControl", "LCtrl" },
			{ 30, "A", "A" }, { 31, "S", "S" }, { 32, "D", "D" }, { 33, "F", "F" },
			{ 34, "G", "G" }, { 35, "H", "H" }, { 36, "J", "J" }, { 37, "K", "K" },
			{ 38, "L", "L" }, { 39, "Semicolon", ";" }, { 40, "Apostrophe", "'" }, { 41, "Tilde", "`" },
			{ 42, "LShift", "LShift" }, { 43, "Backslash", "\\" },
			{ 44, "Z", "Z" }, { 45, "X", "X" }, { 46, "C", "C" }, { 47, "V", "V" },
			{ 48, "B", "B" }, { 49, "N", "N" }, { 50, "M", "M" },
			{ 51, "Comma", "," }, { 52, "Period", "." }, { 53, "Slash", "/" },
			{ 54, "RShift", "RShift" }, { 55, "NumMultiply", "Num*" },
			{ 56, "LAlt", "LAlt" }, { 57, "Space", "Space" }, { 58, "CapsLock", "Caps" },
			{ 59, "F1", "F1" }, { 60, "F2", "F2" }, { 61, "F3", "F3" }, { 62, "F4", "F4" },
			{ 63, "F5", "F5" }, { 64, "F6", "F6" }, { 65, "F7", "F7" }, { 66, "F8", "F8" },
			{ 67, "F9", "F9" }, { 68, "F10", "F10" },
			{ 69, "NumLock", "NumLk" }, { 70, "ScrollLock", "ScrLk" },
			{ 71, "Num7", "Num7" }, { 72, "Num8", "Num8" }, { 73, "Num9", "Num9" }, { 74, "NumMinus", "Num-" },
			{ 75, "Num4", "Num4" }, { 76, "Num5", "Num5" }, { 77, "Num6", "Num6" }, { 78, "NumPlus", "Num+" },
			{ 79, "Num1", "Num1" }, { 80, "Num2", "Num2" }, { 81, "Num3", "Num3" },
			{ 82, "Num0", "Num0" }, { 83, "NumDecimal", "Num." },
			{ 87, "F11", "F11" }, { 88, "F12", "F12" },
			{ 156, "NumEnter", "NumEnt" }, { 157, "RControl", "RCtrl" },
			{ 181, "NumDivide", "Num/" }, { 183, "PrintScreen", "PrtSc" }, { 184, "RAlt", "RAlt" },
			{ 197, "Pause", "Pause" },
			{ 199, "Home", "Home" }, { 200, "Up", "Up" }, { 201, "PageUp", "PgUp" },
			{ 203, "Left", "Left" }, { 205, "Right", "Right" },
			{ 207, "End", "End" }, { 208, "Down", "Down" }, { 209, "PageDown", "PgDn" },
			{ 210, "Insert", "Ins" }, { 211, "Delete", "Del" },
			{ 219, "LWin", "LWin" }, { 220, "RWin", "RWin" }, { 221, "Apps", "Menu" },

			{ 256, "LMB", "LMB", true, false },
			{ 257, "RMB", "RMB", true, false },
			{ 258, "MMB", "MMB", true, false },
			{ 259, "Mouse4", "M4", true, false },
			{ 260, "Mouse5", "M5", true, false },
			{ 261, "Mouse6", "M6", true, false },
			{ 262, "Mouse7", "M7", true, false },
			{ 263, "Mouse8", "M8", true, false },
			{ 264, "WheelUp", "WhlU", true, false },
			{ 265, "WheelDown", "WhlD", true, false },

			{ 266, "DPadUp", "D-Up", false, true },
			{ 267, "DPadDown", "D-Dn", false, true },
			{ 268, "DPadLeft", "D-Lt", false, true },
			{ 269, "DPadRight", "D-Rt", false, true },
			{ 270, "Start", "Start", false, true },
			{ 271, "Back", "Back", false, true },
			{ 272, "LThumb", "LS", false, true },
			{ 273, "RThumb", "RS", false, true },
			{ 274, "LB", "LB", false, true },
			{ 275, "RB", "RB", false, true },
			{ 276, "A", "A", false, true },
			{ 277, "B", "B", false, true },
			{ 278, "X", "X", false, true },
			{ 279, "Y", "Y", false, true },
			{ 280, "LT", "LT", false, true },
			{ 281, "RT", "RT", false, true }
		};

		struct AliasPair { const char* alias; int code; };
		constexpr AliasPair kExtraAliases[] = {
			{ "esc", 1 }, { "return", 28 }, { "ctrl", 29 }, { "lctrl", 29 }, { "rctrl", 157 },
			{ "shift", 42 }, { "alt", 56 }, { "pgup", 201 }, { "pgdn", 209 },
			{ "ins", 210 }, { "del", 211 }, { "bksp", 14 }, { "caps", 58 },
			{ "mouse1", 256 }, { "mouse2", 257 }, { "mouse3", 258 },
			{ "none", 0 }, { "unbound", 0 }
		};
	}

	const std::vector<KeyInfo>& GetAllKeys() { return kAllKeys; }
	bool IsValidScanCode(int a_scanCode) { return a_scanCode > 0 && a_scanCode <= 281; }

	namespace
	{
		std::string Mods(int a_v)
		{
			std::string s;
			if (a_v & kModCtrl) s += "Ctrl+";
			if (a_v & kModShift) s += "Shift+";
			if (a_v & kModAlt) s += "Alt+";
			return s;
		}
	}

	bool ComboMatches(std::uint32_t a_combo, std::uint32_t a_code)
	{
		if (a_combo == 0 || static_cast<std::uint32_t>(a_combo & kKeyMask) != a_code) return false;
		const bool ctrl = (::GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
		const bool shift = (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
		const bool alt = (::GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
		if (ctrl != ((a_combo & kModCtrl) != 0)) return false;
		if (alt != ((a_combo & kModAlt) != 0)) return false;
		if ((a_combo & kModShift) && !shift) return false;
		// A held Shift does not stop a plain key (Shift is often held to run). The function keys are the
		// exception: other mods bind Shift+F-key (ENB: Shift+F7 depth of field), and F7 alone must not
		// fire with them.
		const std::uint32_t key = a_combo & kKeyMask;
		const bool          fkey = (key >= 0x3B && key <= 0x44) || key == 0x57 || key == 0x58;
		if (fkey && shift && !(a_combo & kModShift)) return false;
		return true;
	}

	std::string ScanCodeToName(int a_scanCode)
	{
		if (a_scanCode & ~kKeyMask) return Mods(a_scanCode) + ScanCodeToName(a_scanCode & kKeyMask);
		if (a_scanCode <= 0 || a_scanCode >= 282) return "0";
		for (const auto& k : kAllKeys) {
			if (k.scanCode == a_scanCode) return k.name;
		}
		return std::format("Key#{}", a_scanCode);
	}

	std::string ScanCodeToShortName(int a_scanCode)
	{
		if (a_scanCode <= 0 || a_scanCode >= 282) return "-";
		for (const auto& k : kAllKeys) {
			if (k.scanCode == a_scanCode) return k.shortName;
		}
		return std::format("#{}", a_scanCode);
	}

	// the key as the player reads it: "4", "Ctrl+F7", "Mouse4" (was "[4 (5)]" with the scan code)
	std::string FormatKeyBadge(int a_scanCode)
	{
		if (a_scanCode & ~kKeyMask) return ScanCodeToName(a_scanCode);
		if (a_scanCode <= 0 || a_scanCode >= 282) return "-";
		return ScanCodeToName(a_scanCode);
	}

	// on a slot's corner: the short name, the modifiers as one letter ("4", "Num+", "C+4", "M4")
	std::string FormatKeyCap(int a_scanCode)
	{
		std::string mods;
		if (a_scanCode & kModCtrl) mods += "C+";
		if (a_scanCode & kModShift) mods += "S+";
		if (a_scanCode & kModAlt) mods += "A+";
		return mods + ScanCodeToShortName(a_scanCode & kKeyMask);
	}

	std::optional<int> ParseKeyNameOrCode(std::string_view a_text)
	{
		std::string cleaned = FormUtils::Trim(a_text);
		if (cleaned.empty()) return std::nullopt;
		// leading modifiers: "Ctrl+F7", "Shift+Alt+F8" (the key itself may contain '+', as Num+)
		int mods = 0;
		for (bool more = true; more;) {
			more = false;
			const std::string l = FormUtils::ToLower(cleaned);
			for (const auto& [pre, bit] : { std::pair{ "ctrl+", kModCtrl }, std::pair{ "control+", kModCtrl }, std::pair{ "shift+", kModShift }, std::pair{ "alt+", kModAlt } }) {
				if (l.starts_with(pre) && l.size() > std::string_view(pre).size()) {
					mods |= bit;
					cleaned = FormUtils::Trim(std::string_view(cleaned).substr(std::string_view(pre).size()));
					more = true;
					break;
				}
			}
		}
		if (mods) {
			const auto base = ParseKeyNameOrCode(cleaned);
			if (!base || *base <= 0) return std::nullopt;
			return *base | mods;
		}
		const std::string low = FormUtils::ToLower(cleaned);
		for (const auto& k : kAllKeys) {
			if (FormUtils::IEquals(low, k.name) || FormUtils::IEquals(low, k.shortName)) return k.scanCode;
		}
		for (const auto& a : kExtraAliases) {
			if (low == a.alias) return a.code;
		}
		try {
			std::size_t idx = 0;
			const int v = std::stoi(cleaned, &idx, 0);
			if (idx == cleaned.size() && v >= 0 && v <= 281) return v;
		} catch (...) {}
		return std::nullopt;
	}

	int InputEventToDXScanCode(const RE::ButtonEvent* a_btn)
	{
		if (!a_btn) return -1;
		const auto dev = a_btn->GetDevice();
		const auto code = a_btn->GetIDCode();
		if (dev == RE::INPUT_DEVICE::kKeyboard) {
			return (code > 0 && code <= 255) ? static_cast<int>(code) : -1;
		}
		if (dev == RE::INPUT_DEVICE::kMouse) {
			if (code <= RE::BSWin32MouseDevice::Key::kWheelDown) return 256 + static_cast<int>(code);
			return -1;
		}
		if (dev == RE::INPUT_DEVICE::kGamepad) {
			using GKey = RE::BSWin32GamepadDevice::Key;
			switch (code) {
			case GKey::kUp: return 266;
			case GKey::kDown: return 267;
			case GKey::kLeft: return 268;
			case GKey::kRight: return 269;
			case GKey::kStart: return 270;
			case GKey::kBack: return 271;
			case GKey::kLeftThumb: return 272;
			case GKey::kRightThumb: return 273;
			case GKey::kLeftShoulder: return 274;
			case GKey::kRightShoulder: return 275;
			case GKey::kA: return 276;
			case GKey::kB: return 277;
			case GKey::kX: return 278;
			case GKey::kY: return 279;
			case GKey::kLeftTrigger: return 280;
			case GKey::kRightTrigger: return 281;
			default: return -1;
			}
		}
		return -1;
	}
}
