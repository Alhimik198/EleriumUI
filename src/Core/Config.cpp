#include "Core/Config.h"
#include "Utils/FormUtils.h"
#include "Utils/KeyCodes.h"
#include "Utils/UserFiles.h"

namespace Elerium::Core
{
	namespace
	{
		bool ParseBool(std::string_view a_val, bool a_fallback)
		{
			const auto low = FormUtils::ToLower(FormUtils::Trim(a_val));
			if (low == "1" || low == "true" || low == "yes" || low == "on") return true;
			if (low == "0" || low == "false" || low == "no" || low == "off") return false;
			return a_fallback;
		}

		std::string_view StripInlineComment(std::string_view a_sv)
		{
			const auto semi = a_sv.find(';');
			const auto hash = a_sv.find('#');
			const auto cut = std::min(semi, hash);
			return cut != std::string_view::npos ? a_sv.substr(0, cut) : a_sv;
		}

		// has the line "personal = true" (outside comments)
		bool IsPersonal(const std::string& a_ini)
		{
			std::istringstream in(a_ini);
			for (std::string line; std::getline(in, line);) {
				const std::string t = FormUtils::Trim(StripInlineComment(line));
				const auto        eq = t.find('=');
				if (eq != std::string::npos && FormUtils::ToLower(FormUtils::Trim(std::string_view(t).substr(0, eq))) == "personal") {
					return ParseBool(std::string_view(t).substr(eq + 1), false);
				}
			}
			return false;
		}

		using IniLines = std::vector<std::pair<std::string, std::string>>;  // "section / key", value
		IniLines ReadIniLines(const std::string& a_text)
		{
			IniLines           out;
			std::string        section, line;
			std::istringstream in(a_text);
			bool               first = true;
			while (std::getline(in, line)) {
				if (std::exchange(first, false) && line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
				const auto t = FormUtils::Trim(StripInlineComment(line));
				if (t.empty()) continue;
				if (t.front() == '[' && t.back() == ']') {
					section = FormUtils::ToLower(FormUtils::Trim(std::string_view(t).substr(1, t.size() - 2)));
				} else if (const auto eq = t.find('='); eq != std::string::npos) {
					out.emplace_back("[" + section + "] " + FormUtils::ToLower(FormUtils::Trim(std::string_view(t).substr(0, eq))), FormUtils::Trim(std::string_view(t).substr(eq + 1)));
				}
			}
			return out;
		}

		// the same value written in another way: 80 and 80.0, yes and true, f8 and F8
		bool SameValue(const std::string& a_a, const std::string& a_b, bool a_key)
		{
			if (FormUtils::IEquals(a_a, a_b)) return true;
			if (a_key) {
				const auto code = [](const std::string& s) { return static_cast<int>(Utils::KeyCodes::ParseKeyNameOrCode(s).value_or(0)); };
				const auto none = [](const std::string& s) { return s.empty() || s == "0" || FormUtils::IEquals(s, "none"); };
				if (none(a_a) && none(a_b)) return true;
				return code(a_a) != 0 && code(a_a) == code(a_b);
			}
			const bool ta = ParseBool(a_a, true), tb = ParseBool(a_b, true);
			if (ta == ParseBool(a_a, false) && tb == ParseBool(a_b, false) && ta == tb) return true;
			try {
				std::size_t  na = 0, nb = 0;
				const double x = std::stod(a_a, &na), y = std::stod(a_b, &nb);
				return na == a_a.size() && nb == a_b.size() && std::abs(x - y) <= 0.0051 * std::max(1.0, std::abs(y));
			} catch (...) {
				return false;
			}
		}

		// what of an ini was not taken: lines nobody knows, values that were read as something else
		std::vector<std::string> CompareIni(const std::string& a_read, const std::string& a_ours)
		{
			std::vector<std::string> out;
			const auto               ours = ReadIniLines(a_ours);
			for (const auto& [key, value] : ReadIniLines(a_read)) {
				const auto it = std::ranges::find(ours, key, &std::pair<std::string, std::string>::first);
				if (it == ours.end()) out.push_back(std::format("{} = {}  ?", key, value));
				else if (!SameValue(value, it->second, key.starts_with("[hotkeys]") || key.starts_with("[loot] key_"))) out.push_back(std::format("{} = {}  ->  {}", key, value, it->second));
			}
			return out;
		}

		void TryParseFloatClamped(std::string_view a_val, float& a_out, float a_min, float a_max)
		{
			try {
				const float f = std::stof(std::string(a_val));
				if (std::isfinite(f)) {
					a_out = std::clamp(f, a_min, a_max);
				}
			} catch (...) {
			}
		}
	}

	ConfigManager* ConfigManager::GetSingleton()
	{
		static ConfigManager instance;
		return &instance;
	}

	std::filesystem::path ConfigManager::GetIniPath()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI.ini";
	}

	// one line of the ini; what is not understood leaves the value as it is
	void ConfigManager::Assign(PluginConfig& loaded, const std::string& section, const std::string& key, const std::string& val)
	{
		if (section == "hotkeys") {
			if (key == "toggle_editor") {
				if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code && *code > 0) {
					loaded.toggleEditorKey = static_cast<std::uint32_t>(*code);
				}
			} else if (key == "toggle_inventory") {
				if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code) {
					loaded.toggleInventoryKey = static_cast<std::uint32_t>(*code);
				}
			} else if (key == "vanilla_menus") {
				if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code) {
					loaded.vanillaMenusKey = static_cast<std::uint32_t>(*code);
				}
			} else if (key == "outfit_next" || key == "outfit_prev" || key == "weapon_next" || key == "weapon_prev") {
				std::uint32_t k = 0;
				if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code) k = static_cast<std::uint32_t>(*code);
				(key == "outfit_next" ? loaded.outfitNextKey : key == "outfit_prev" ? loaded.outfitPrevKey : key == "weapon_next" ? loaded.weaponNextKey : loaded.weaponPrevKey) = k;
			} else if ((key.starts_with("outfit_") || key.starts_with("weapon_")) && key.size() <= 9 && std::isdigit(static_cast<unsigned char>(key[7]))) {
				// outfit_1..outfit_5, weapon_1..weapon_10
				const int n = std::atoi(key.c_str() + 7);
				const int maxN = key[0] == 'o' ? 5 : 10;
				if (n >= 1 && n <= maxN) {
					std::uint32_t k = 0;
					if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code) k = static_cast<std::uint32_t>(*code);
					if (key[0] == 'o') loaded.outfitKeys[static_cast<std::size_t>(n - 1)] = k;
					else loaded.weaponKeys[static_cast<std::size_t>(n - 1)] = k;
				}
			} else if (key.starts_with("quick_") && key.size() <= 8) {
				int n = 0;
				for (char c : key.substr(6)) n = (c >= '0' && c <= '9') ? n * 10 + (c - '0') : -1000;
				if (n >= 1 && n <= PluginConfig::kQuickSlots) {
					std::uint32_t k = 0;
					if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code) k = static_cast<std::uint32_t>(*code);
					loaded.quickKeys[static_cast<std::size_t>(n - 1)] = k;
				}
			} else if (key == "toggle_hud") {
				if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code) {
					loaded.toggleHudKey = static_cast<std::uint32_t>(*code);
				}
			}
		} else if (section == "general") {
			if (key == "hud_enabled") loaded.hudEnabled = ParseBool(val, loaded.hudEnabled);
			else if (key == "truehud_bridge_trial") loaded.trueHudBridge = ParseBool(val, loaded.trueHudBridge);
			else if (key == "pause_in_editor") loaded.pauseInEditor = ParseBool(val, loaded.pauseInEditor);
			else if (key == "ui_scale") TryParseFloatClamped(val, loaded.uiScale, 0.60f, 2.50f);
			else if (key == "hud_scale") TryParseFloatClamped(val, loaded.hudScale, 0.60f, 2.00f);
			else if (key == "language") {
				const auto low = FormUtils::ToLower(val);
				// en, ru (built in) or the code of a Lang/<code>.json file
				std::string code;
				for (const char ch : low) {
					if ((ch >= 'a' && ch <= 'z') || ch == '_' || ch == '-') code += ch;
				}
				loaded.language = code.empty() || code.size() > 12 ? "en" : code;
			} else if (key == "icon_pack") {
				loaded.iconPack = FormUtils::SanitizeFilename(val);
			} else if (key == "studio_other_huds") {
				loaded.studioOtherHuds = ParseBool(val, loaded.studioOtherHuds);
			} else if (key == "active_bundle") {
				// "my:Name": a theme of the player's own
				loaded.activeBundle = val.starts_with("my:") ? "my:" + FormUtils::SanitizeFilename(val.substr(3)) : FormUtils::SanitizeFilename(val);
			} else if (key == "theme_parts") {
				loaded.themeParts = std::clamp(std::atoi(val.c_str()), 0, 15);
			} else if (key == "active_preset" && !val.empty()) {
				loaded.activePreset = FormUtils::SanitizeFilename(val);
			} else if (key == "ui_theme") {
				loaded.uiTheme = FormUtils::ToLower(val) == "slate" ? 1 : 0;
			} else if (key == "hearth_skin_applied") {
				loaded.hearthSkinApplied = ParseBool(val, loaded.hearthSkinApplied);
			} else if (key == "setup_done") {
				loaded.setupDone = ParseBool(val, loaded.setupDone);
			} else if (key == "simple_mode") {
				loaded.simpleMode = ParseBool(val, loaded.simpleMode);
			} else if (key == "hud_text_outline") {
				TryParseFloatClamped(val, loaded.hudTextOutline, 0.0f, 1.0f);
			} else if (key == "time_format") {
				const auto low = FormUtils::ToLower(val);
				if (low == "auto") loaded.timeFormat = 0;
				else if (low == "24h" || low == "24") loaded.timeFormat = 1;
				else if (low == "12h" || low == "12") loaded.timeFormat = 2;
			} else if (key == "smf_language") {
				loaded.smfRussian = FormUtils::ToLower(val) == "ru";
			}
		} else if (section == "editor") {
			if (key == "snap_to_grid") loaded.snapToGrid = ParseBool(val, loaded.snapToGrid);
			else if (key == "grid_size") TryParseFloatClamped(val, loaded.gridSize, 2.0f, 64.0f);
			else if (key == "show_guides") loaded.showGuides = ParseBool(val, loaded.showGuides);
			else if (key == "safe_zone_x") TryParseFloatClamped(val, loaded.safeZoneX, 0.0f, 0.35f);
			else if (key == "safe_zone_y") TryParseFloatClamped(val, loaded.safeZoneY, 0.0f, 0.35f);
		} else if (section == "window") {
			if (key == "compact_bar") loaded.compactBar = ParseBool(val, loaded.compactBar);
		} else if (section == "inventory") {
			if (key == "enabled") loaded.inventoryEnabled = ParseBool(val, loaded.inventoryEnabled);
			else if (key == "replace_vanilla_inventory") loaded.replaceVanillaInventory = ParseBool(val, loaded.replaceVanillaInventory);
			else if (key == "icons_3d") loaded.inventory3DIcons = ParseBool(val, loaded.inventory3DIcons);
			else if (key == "live_preview") loaded.inventoryLivePreview = ParseBool(val, loaded.inventoryLivePreview);
			else if (key == "cell_size") TryParseFloatClamped(val, loaded.inventoryCellSize, 40.0f, 160.0f);
			else if (key == "container_cell") TryParseFloatClamped(val, loaded.inventoryContainerCell, 0.0f, 160.0f);
			else if (key == "magic_cell") TryParseFloatClamped(val, loaded.inventoryMagicCell, 0.0f, 160.0f);
			else if (key == "quick_cell") TryParseFloatClamped(val, loaded.inventoryQuickCell, 0.0f, 160.0f);
			else if (key == "doll_cell_scale") TryParseFloatClamped(val, loaded.inventoryDollCell, 0.6f, 1.0f);
			else if (key == "icon_resolution") {
				float f = static_cast<float>(loaded.inventoryIconSize);
				TryParseFloatClamped(val, f, 48.0f, 256.0f);
				loaded.inventoryIconSize = static_cast<int>(f);
			} else if (key == "icon_renderer") loaded.inventoryIconNative = FormUtils::ToLower(val) != "engine";
			else if (key == "icons_background") loaded.inventoryIconPrewarm = ParseBool(val, loaded.inventoryIconPrewarm);
			else if (key == "icon_normalize") loaded.inventoryIconNormalize = ParseBool(val, loaded.inventoryIconNormalize);
			else if (key == "icon_brightness") TryParseFloatClamped(val, loaded.inventoryIconBrightness, 0.05f, 0.8f);
			else if (key == "panel_side") loaded.inventoryPanelSide = std::clamp(std::atoi(val.c_str()), 0, 2);
			else if (key == "bag_layout") loaded.inventoryBagLayout = std::clamp(std::atoi(val.c_str()), 0, 2);
			else if (key == "bag_list") loaded.inventoryBagList = ParseBool(val, loaded.inventoryBagList);
			else if (key == "container_list") loaded.inventoryContainerList = ParseBool(val, loaded.inventoryContainerList);
			else if (key == "trade_list") loaded.inventoryTradeList = ParseBool(val, loaded.inventoryTradeList);
			else if (key == "magic_list") loaded.inventoryMagicList = ParseBool(val, loaded.inventoryMagicList);
			else if (key == "list_sort") loaded.inventoryListSort = val.empty() ? -1 : std::clamp(std::atoi(val.c_str()), -1, 5);  // empty: as the grid
			else if (key == "list_sort_descending") loaded.inventoryListSortDesc = ParseBool(val, loaded.inventoryListSortDesc);
			else if (key == "layout") loaded.inventoryLayout = val.empty() ? std::string{} : FormUtils::SanitizeFilename(val);
			else if (key == "menu_skin" && !val.empty()) loaded.menuSkin = FormUtils::SanitizeFilename(val);
			else if (key == "tween_skin") loaded.tweenSkin = val.empty() ? std::string{} : FormUtils::SanitizeFilename(val);
			else if (key == "panel_height") TryParseFloatClamped(val, loaded.inventoryPanelHeight, 0.6f, 1.0f);
			else if (key == "panel_width") TryParseFloatClamped(val, loaded.inventoryPanelWidth, 0.7f, 1.4f);
			else if (key == "side_pane_width") TryParseFloatClamped(val, loaded.inventorySidePane, 0.18f, 0.40f);
			else if (key == "panel_opacity") TryParseFloatClamped(val, loaded.inventoryPanelOpacity, 0.3f, 1.0f);
			else if (key == "font_scale") TryParseFloatClamped(val, loaded.inventoryFontScale, 0.8f, 1.3f);
			else if (key == "dim_around_panel") TryParseFloatClamped(val, loaded.inventoryWorldDimAround, 0.0f, 1.0f);
			else if (key == "show_new_items") loaded.inventoryShowNew = ParseBool(val, loaded.inventoryShowNew);
			else if (key == "sort") {
				float f = static_cast<float>(loaded.inventorySort);
				TryParseFloatClamped(val, f, 0.0f, 6.0f);
				loaded.inventorySort = static_cast<int>(f);
			} else if (key == "sort_descending") loaded.inventorySortDesc = ParseBool(val, loaded.inventorySortDesc);
			else if (key == "show_character") loaded.inventoryShowCharacter = ParseBool(val, loaded.inventoryShowCharacter);
			else if (key == "show_equipped_in_bag") loaded.inventoryShowWornInBag = ParseBool(val, loaded.inventoryShowWornInBag);
			else if (key == "animate_character") loaded.inventoryAnimateCharacter = ParseBool(val, loaded.inventoryAnimateCharacter);
			else if (key == "refresh_model_on_equip") loaded.inventoryRefreshModel = ParseBool(val, loaded.inventoryRefreshModel);
			else if (key == "world_dim") TryParseFloatClamped(val, loaded.inventoryWorldDim, 0.0f, 1.0f);
			else if (key == "character_light") TryParseFloatClamped(val, loaded.inventoryCharLight, 0.0f, 3.0f);
			else if (key == "character_light_only_dark") loaded.inventoryCharLightAuto = ParseBool(val, loaded.inventoryCharLightAuto);
			else if (key == "replace_container_menu") loaded.replaceContainerMenu = ParseBool(val, loaded.replaceContainerMenu);
			else if (key == "replace_barter_menu") loaded.replaceBarterMenu = ParseBool(val, loaded.replaceBarterMenu);
			else if (key == "replace_magic_menu") loaded.replaceMagicMenu = ParseBool(val, loaded.replaceMagicMenu);
			else if (key == "replace_favorites_menu") loaded.replaceFavoritesMenu = ParseBool(val, loaded.replaceFavoritesMenu);
			else if (key == "replace_alchemy_menu") loaded.replaceAlchemyMenu = ParseBool(val, loaded.replaceAlchemyMenu);
			else if (key == "confirm_crafting") loaded.confirmCrafting = ParseBool(val, loaded.confirmCrafting);
			else if (key == "replace_enchanting_menu") loaded.replaceEnchantingMenu = ParseBool(val, loaded.replaceEnchantingMenu);
			else if (key == "replace_follower_menu") loaded.replaceFollowerMenu = ParseBool(val, loaded.replaceFollowerMenu);
			else if (key == "replace_sleep_wait_menu") loaded.replaceSleepWaitMenu = ParseBool(val, loaded.replaceSleepWaitMenu);
			else if (key == "replace_gift_menu") loaded.replaceGiftMenu = ParseBool(val, loaded.replaceGiftMenu);
			else if (key == "replace_tween_menu") loaded.replaceTweenMenu = ParseBool(val, loaded.replaceTweenMenu);
			else if (key == "barter_deal_mode") loaded.barterDealMode = ParseBool(val, loaded.barterDealMode);
			else if (key == "replace_crafting_menu") loaded.replaceCraftingMenu = ParseBool(val, loaded.replaceCraftingMenu);
			else if (key == "replace_pickpocket_menu") loaded.replacePickpocketMenu = ParseBool(val, loaded.replacePickpocketMenu);
			else if (key == "quick_slots_hold_items") loaded.quickSlotsHoldItems = ParseBool(val, loaded.quickSlotsHoldItems);
			else if (key == "replace_tempering_menu") loaded.replaceTemperingMenu = ParseBool(val, loaded.replaceTemperingMenu);
			else if (key == "yield_to_handcraft_mods") loaded.yieldToHandcraftMods = ParseBool(val, loaded.yieldToHandcraftMods);
		} else if (section == "loot") {
			if (key == "mode") {
				const auto low = FormUtils::ToLower(val);
				if (low == "off" || low == "0") loaded.lootMode = 0;
				else if (low == "disable_quickloot" || low == "1") loaded.lootMode = 1;
				else if (low == "elerium" || low == "2") loaded.lootMode = 2;
				else if (low == "window" || low == "3") loaded.lootMode = 3;
			} else if (key == "split_window") {
				loaded.lootSplitWindow = ParseBool(val, loaded.lootSplitWindow);
			} else if (key == "max_rows") {
				float f = static_cast<float>(loaded.lootMaxRows);
				TryParseFloatClamped(val, f, 3.0f, 20.0f);
				loaded.lootMaxRows = static_cast<int>(f);
			} else if (key == "key_take" || key == "key_take_all" || key == "key_open") {
				std::uint32_t k = 0;
				if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code && *code > 0) k = static_cast<std::uint32_t>(*code);
				(key == "key_take" ? loaded.lootKeyTake : key == "key_take_all" ? loaded.lootKeyTakeAll : loaded.lootKeyOpen) = k;
			}
		}
	}

	std::vector<std::pair<std::string, std::string>> ConfigManager::Settings() const { return ReadIniLines(IniText()); }

	bool ConfigManager::Read(PluginConfig& a_cfg, const std::string& a_name, const std::string& a_value, bool& a_exact)
	{
		const auto close = a_name.find("] ");
		if (!a_name.starts_with('[') || close == std::string::npos) return false;
		auto valueOf = [&](const PluginConfig& c) {
			const auto lines = ReadIniLines(Render(c));
			const auto it = std::ranges::find(lines, a_name, &std::pair<std::string, std::string>::first);
			return it == lines.end() ? std::string{} : it->second;
		};
		const bool isKey = a_name.starts_with("[hotkeys]") || a_name.starts_with("[loot] key_");
		const auto before = valueOf(a_cfg);
		auto       next = a_cfg;
		Assign(next, a_name.substr(1, close - 1), a_name.substr(close + 2), a_value);
		const auto after = valueOf(next);
		a_exact = SameValue(a_value, after, isKey) || (a_value.empty() && after.empty());
		// a number out of its range is taken at the edge of it; words nobody knows are not taken
		const auto number = FormUtils::Trim(a_value);
		double     d = 0.0;
		const bool isNumber = !number.empty() && std::from_chars(number.data(), number.data() + number.size(), d).ptr == number.data() + number.size();
		if (!a_exact && (isKey || (after == before && !isNumber))) return false;
		a_cfg = std::move(next);
		return true;
	}

	void ConfigManager::Load()
	{
		const auto path = GetIniPath();
		auto read = [](const std::filesystem::path& a_p, std::string& a_out) {
			std::ifstream in(a_p);
			if (!in.is_open()) return false;
			a_out.assign(std::istreambuf_iterator<char>(in), {});
			return true;
		};
		std::string text, kept;
		const bool  have = read(path, text);
		// The mod's archive brings an EleriumUI.ini with the defaults: an update put it over the player's.
		// Ours always carries "personal = true"; one without it is fresh, and the player's copy goes back.
		const bool  fresh = !have || !IsPersonal(text);
		const bool  restored = fresh && read(UserFiles::Own("EleriumUI.ini"), kept) && IsPersonal(kept);
		if (restored) {
			text = std::move(kept);
			logger::info("[Config] EleriumUI.ini is {}: your settings are taken from {}.", have ? "a fresh one" : "missing", FormUtils::PathToUtf8(UserFiles::Own("EleriumUI.ini")));
		} else if (!have) {
			std::error_code ec;
			if (std::filesystem::exists(path, ec)) {
				logger::warn("[Config] Could not open {}; using defaults.", FormUtils::PathToUtf8(path));
				return;
			}
			logger::info("[Config] {} not found; creating default EleriumUI.ini.", FormUtils::PathToUtf8(path));
			Save();
			return;
		}
		std::istringstream ifs(text);

		PluginConfig loaded{};
		std::string  section;
		std::string  line;

		static constexpr std::string_view kUtf8Bom{ "\xEF\xBB\xBF", 3 };
		bool firstLine = true, hudSize = false;
		while (std::getline(ifs, line)) {
			// Notepad saves UTF-8 with a BOM: the first line ("[General]") was not read as a section
			if (std::exchange(firstLine, false) && line.starts_with(kUtf8Bom)) line.erase(0, kUtf8Bom.size());
			const auto trimmed = FormUtils::Trim(StripInlineComment(line));
			if (trimmed.empty()) continue;

			if (trimmed.front() == '[' && trimmed.back() == ']') {
				section = FormUtils::ToLower(FormUtils::Trim(std::string_view(trimmed).substr(1, trimmed.size() - 2)));
				continue;
			}
			const auto eq = trimmed.find('=');
			if (eq == std::string::npos) continue;

			const auto key = FormUtils::ToLower(FormUtils::Trim(std::string_view(trimmed).substr(0, eq)));
			const auto val = FormUtils::Trim(std::string_view(trimmed).substr(eq + 1));

			Assign(loaded, section, key, val);
			hudSize |= section == "general" && key == "hud_scale";
		}
		// before there was a hud_scale the interface scale enlarged the HUD's words too: whoever had set it keeps a HUD of that size
		if (!hudSize) loaded.hudScale = std::clamp(loaded.uiScale, 0.60f, 2.00f);

		auto notes = CompareIni(text, Render(loaded));
		for (const auto& n : notes) logger::warn("[Config] EleriumUI.ini: {}", n);
		{
			std::unique_lock lk(mutex_);
			// kept from the first reading: a fresh ini is written anew after it, without those lines
			for (auto& n : notes) {
				if (std::ranges::find(iniNotes_, n) == iniNotes_.end()) iniNotes_.push_back(std::move(n));
			}
			config_ = std::move(loaded);
			SyncFastAtomicsLocked(config_);
		}
		dirty_.store(false, std::memory_order_release);
		if (fresh) Save(true);  // marked as the player's, and the copy made; at once: Load() runs twice at start
		logger::info("[Config] Loaded {} (editorKey={}, hudEnabled={}, lang={}, preset={}).",
			FormUtils::PathToUtf8(path),
			Utils::KeyCodes::ScanCodeToName(static_cast<int>(config_.toggleEditorKey)),
			config_.hudEnabled, config_.language, config_.activePreset);
	}

	void ConfigManager::SyncFastAtomicsLocked(const PluginConfig& a_cfg) noexcept
	{
		hudEnabledFast_.store(a_cfg.hudEnabled, std::memory_order_release);
		langFast_.store(a_cfg.language == "ru" ? 1 : 0, std::memory_order_release);
		snapToGridFast_.store(a_cfg.snapToGrid, std::memory_order_release);
		showGuidesFast_.store(a_cfg.showGuides, std::memory_order_release);
		gridSizeFast_.store(a_cfg.gridSize, std::memory_order_release);
		icons3DFast_.store(a_cfg.inventory3DIcons, std::memory_order_release);
		showNewFast_.store(a_cfg.inventoryShowNew, std::memory_order_release);
		hudScaleFast_.store(a_cfg.hudScale, std::memory_order_release);
		outlineFast_.store(a_cfg.hudTextOutline, std::memory_order_release);
	}

	std::string ConfigManager::Render(const PluginConfig& cfg)
	{
		std::ostringstream ss;
		ss << "; ---------------------------------------------------------------------------\n"
		   << "; Elerium UI - Universal Native DX11 Skyrim HUD & Visual Layout Studio\n"
		   << "; ---------------------------------------------------------------------------\n\n"
		   << "[Hotkeys]\n"
		   << "; a key, or a key with modifiers for toggle_editor / toggle_hud / toggle_inventory:\n"
		   << ";   toggle_editor = Ctrl+F8     toggle_inventory = Ctrl+Shift+F7     toggle_hud = Alt+H\n"
		   << ";   (Ctrl, Shift, Alt before the key, joined by +; without Shift, Shift+toggle_editor turns the HUD on / off)\n"
		   << "toggle_editor = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.toggleEditorKey)) << "\n"
		   << "toggle_hud = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.toggleHudKey)) << "\n"
		   << "toggle_inventory = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.toggleInventoryKey)) << "\n"
		   << "; the vanilla menus (inventory, magic, containers, trading...) instead of Elerium's until pressed again,\n"
		   << "; for a mod that only works with the game's own menu (0 = not set)\n"
		   << "vanilla_menus = " << (cfg.vanillaMenusKey ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.vanillaMenusKey)) : std::string("0")) << "\n"
		   << "; flip outfit / weapon profiles (0 = not set)\n"
		   << "outfit_next = " << (cfg.outfitNextKey ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.outfitNextKey)) : std::string("0")) << "\n"
		   << "outfit_prev = " << (cfg.outfitPrevKey ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.outfitPrevKey)) : std::string("0")) << "\n"
		   << "weapon_next = " << (cfg.weaponNextKey ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.weaponNextKey)) : std::string("0")) << "\n"
		   << "weapon_prev = " << (cfg.weaponPrevKey ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.weaponPrevKey)) : std::string("0")) << "\n"
		   << "; straight to a profile: outfit_1..outfit_5, weapon_1..weapon_10 (0 = not set)\n";
		for (int i = 0; i < 5; ++i) {
			const auto k = cfg.outfitKeys[static_cast<std::size_t>(i)];
			ss << "outfit_" << (i + 1) << " = " << (k ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(k)) : std::string("0")) << "\n";
		}
		for (int i = 0; i < 10; ++i) {
			const auto k = cfg.weaponKeys[static_cast<std::size_t>(i)];
			ss << "weapon_" << (i + 1) << " = " << (k ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(k)) : std::string("0")) << "\n";
		}
		ss << "; quick slots (the bar between the hands in the inventory): quick_1..quick_" << PluginConfig::kQuickSlots << " (0 = not set)\n";
		for (int i = 0; i < PluginConfig::kQuickSlots; ++i) {
			const auto k = cfg.quickKeys[static_cast<std::size_t>(i)];
			if (k) ss << "quick_" << (i + 1) << " = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(k)) << "\n";
		}
		ss << "\n"
		   << "[General]\n"
		   << "; these are your settings: a copy is kept in Documents/My Games/.../EleriumUI and put back when an update brings a\n"
		   << "; fresh EleriumUI.ini (one without this line). To start over from the defaults, delete both.\n"
		   << "personal = true\n"
		   << "; the settings window and Studio show only the main choices, the rest under Advanced\n"
		   << "simple_mode = " << (cfg.simpleMode ? "true" : "false") << "\n"
		   << "hud_enabled = " << (cfg.hudEnabled ? "true" : "false") << "\n"
		   << "; with TrueHUD installed: the target a lock-on mod sets, bosses and the special bar mods give TrueHUD show in Elerium's HUD too\n"
		   << "; (off by default: it wraps entries of TrueHUD's own interface; turn on to try it)\n"
		   << "truehud_bridge_trial = " << (cfg.trueHudBridge ? "true" : "false") << "\n"
		   << "pause_in_editor = " << (cfg.pauseInEditor ? "true" : "false") << "\n"
		   << std::format("ui_scale = {:.2f}\n", cfg.uiScale)
		   << "; en, ru, or the code of Data/SKSE/Plugins/EleriumUI/Lang/<code>.json (strings missing there stay English)\n"
		   << "language = " << (cfg.language.empty() ? "en" : cfg.language) << "\n"
		   << "active_preset = " << (cfg.activePreset.empty() ? "EleriumDefault" : cfg.activePreset) << "\n"
		   << "; icon pack: a folder in IconPacks/ whose pictures come before Icons/ (empty = Icons/ as it is)\n"
		   << "icon_pack = " << cfg.iconPack << "\n"
		   << "; the last bundle applied in Studio > Presets and looks > Ready-made bundles (Bundles/<id>/bundle.json)\n"
		   << "active_bundle = " << cfg.activeBundle << "\n"
		   << "; what choosing a theme changes, added up: 1 the places of the HUD's widgets, 2 the HUD's colours, 4 the windows, 8 the icons\n"
		   << "theme_parts = " << cfg.themeParts << "\n"
		   << "; Studio: frames of other mods' HUD elements on the canvas, to move / scale them\n"
		   << "studio_other_huds = " << (cfg.studioOtherHuds ? "true" : "false") << "\n"
		   << "; hearth = the inventory's warm dark look for every window, slate = the old cyan look\n"
		   << "ui_theme = " << (cfg.uiTheme == 1 ? "slate" : "hearth") << "\n"
		   << "hearth_skin_applied = " << (cfg.hearthSkinApplied ? "true" : "false") << "\n"
		   << "; false = the setup wizard opens at the main menu (Settings > General opens it any time)\n"
		   << "setup_done = " << (cfg.setupDone ? "true" : "false") << "\n"
		   << "; the size of the whole HUD, 0.6 .. 2 (ui_scale is for the windows); where there is no room a part of it grows less\n"
		   << "hud_scale = " << std::format("{:.2f}", cfg.hudScale) << "\n"
		   << "; a dark edge around the HUD's words, so that they read on snow and sky: 0 (none) .. 1\n"
		   << "hud_text_outline = " << std::format("{:.2f}", cfg.hudTextOutline) << "\n"
		   << "; the time of day: auto (AM / PM in English, else 24 hours), 24h or 12h\n"
		   << "time_format = " << (cfg.timeFormat == 1 ? "24h" : cfg.timeFormat == 2 ? "12h" : "auto") << "\n"
		   << "; the page in SKSE Menu Framework (when installed): en or ru\n"
		   << "smf_language = " << (cfg.smfRussian ? "ru" : "en") << "\n\n"
		   << "[Editor]\n"
		   << "snap_to_grid = " << (cfg.snapToGrid ? "true" : "false") << "\n"
		   << std::format("grid_size = {:.1f}\n", cfg.gridSize)
		   << "show_guides = " << (cfg.showGuides ? "true" : "false") << "\n"
		   << std::format("safe_zone_x = {:.3f}\n", cfg.safeZoneX)
		   << std::format("safe_zone_y = {:.3f}\n\n", cfg.safeZoneY)
		   << "[Window]\n"
		   << "; Studio: only its bar, the panels on the left and right hidden\n"
		   << "compact_bar = " << (cfg.compactBar ? "true" : "false") << "\n\n"
		   << "[Inventory]\n"
		   << "; Elerium grid inventory with real 3D item thumbnails. Open it with toggle_inventory.\n"
		   << "enabled = " << (cfg.inventoryEnabled ? "true" : "false") << "\n"
		   << "; true = the vanilla inventory (I, or Tab -> Items) opens the Elerium inventory instead\n"
		   << "replace_vanilla_inventory = " << (cfg.replaceVanillaInventory ? "true" : "false") << "\n"
		   << "icons_3d = " << (cfg.inventory3DIcons ? "true" : "false") << "\n"
		   << "live_preview = " << (cfg.inventoryLivePreview ? "true" : "false") << "\n"
		   << std::format("cell_size = {:.0f}\n", cfg.inventoryCellSize)
		   << "; the cells of the grids, px (Ctrl + the wheel over a grid; a layout keeps its own; 0: the container's follow the bag, magic and quick slots the window skin)\n"
		   << std::format("container_cell = {:.0f}\n", cfg.inventoryContainerCell)
		   << std::format("magic_cell = {:.0f}\n", cfg.inventoryMagicCell)
		   << std::format("quick_cell = {:.0f}\n", cfg.inventoryQuickCell)
		   << "; the doll's cells: a share of the size that fits (0.6..1)\n"
		   << std::format("doll_cell_scale = {:.2f}\n", cfg.inventoryDollCell)
		   << "icon_resolution = " << cfg.inventoryIconSize << "\n"
		   << "; who draws the 3D icons: native (our own renderer, any time, no engine scene) or engine (the item scene of the game, only while the inventory is open)\n"
		   << "icon_renderer = " << (cfg.inventoryIconNative ? "native" : "engine") << "\n"
		   << "; icons for nearby items and workbenches, captured in the background while the inventory is open\n"
		   << "icons_background = " << (cfg.inventoryIconPrewarm ? "true" : "false") << "\n"
		   << "; dark 3D icons are brightened towards icon_brightness (0.05..0.8) when they are captured\n"
		   << "icon_normalize = " << (cfg.inventoryIconNormalize ? "true" : "false") << "\n"
		   << std::format("icon_brightness = {:.2f}\n", cfg.inventoryIconBrightness)
		   << "; the window: panel_side 0 right / 1 centre / 2 left; height of the screen; width times the automatic one;\n"
		   << "; side_pane_width: the loot / magic pane, of the screen width; opacity; font scale; how dark the world beside it is\n"
		   << "; the look of the windows: Data/SKSE/Plugins/EleriumUI/MenuSkins/<name>.json (Hearth, Stone, Minimal, Slate or your own)\n"
		   << "menu_skin = " << (cfg.menuSkin.empty() ? "Hearth" : cfg.menuSkin) << "\n"
		   << "panel_side = " << cfg.inventoryPanelSide << "\n"
		   << "; the bag: 0 below the character, 1 a column on the right, 2 a column on the left (the window grows wider)\n"
		   << "bag_layout = " << cfg.inventoryBagLayout << "\n"
		   << "; rows instead of cells (the button beside the sort one): the bag, the container / loot, the trade window, the magic pane\n"
		   << "bag_list = " << (cfg.inventoryBagList ? "true" : "false") << "\n"
		   << "container_list = " << (cfg.inventoryContainerList ? "true" : "false") << "\n"
		   << "trade_list = " << (cfg.inventoryTradeList ? "true" : "false") << "\n"
		   << "magic_list = " << (cfg.inventoryMagicList ? "true" : "false") << "\n"
		   << "; the rows' order: -1 as the cells, 0 name, 1 type, 2 damage / armour, 3 weight, 4 value, 5 value per weight\n"
		   << "list_sort = " << cfg.inventoryListSort << "\n"
		   << "list_sort_descending = " << (cfg.inventoryListSortDesc ? "true" : "false") << "\n"
		   << "; the window as blocks placed by hand (the Layout button in the inventory settings): InventoryLayouts/<name>.json; empty = the automatic window above\n"
		   << "layout = " << cfg.inventoryLayout << "\n"
		   << std::format("panel_height = {:.2f}\n", cfg.inventoryPanelHeight)
		   << std::format("panel_width = {:.2f}\n", cfg.inventoryPanelWidth)
		   << std::format("side_pane_width = {:.2f}\n", cfg.inventorySidePane)
		   << std::format("panel_opacity = {:.2f}\n", cfg.inventoryPanelOpacity)
		   << std::format("font_scale = {:.2f}\n", cfg.inventoryFontScale)
		   << std::format("dim_around_panel = {:.2f}\n", cfg.inventoryWorldDimAround)
		   << "show_new_items = " << (cfg.inventoryShowNew ? "true" : "false") << "\n"
		   << "sort = " << cfg.inventorySort << "\n"
		   << "sort_descending = " << (cfg.inventorySortDesc ? "true" : "false") << "\n"
		   << "; the camera turns to your character, who stands in the middle of the sheet\n"
		   << "show_character = " << (cfg.inventoryShowCharacter ? "true" : "false") << "\n"
		   << "; keep the idle animation playing while the inventory pauses the game\n"
		   << "animate_character = " << (cfg.inventoryAnimateCharacter ? "true" : "false") << "\n"
		   << "refresh_model_on_equip = " << (cfg.inventoryRefreshModel ? "true" : "false") << "\n"
		   << std::format("world_dim = {:.2f}\n", cfg.inventoryWorldDim)
		   << "; a soft light by the camera lights the character (0 = off, up to 3); only_dark: not outdoors by day\n"
		   << std::format("character_light = {:.2f}\n", cfg.inventoryCharLight)
		   << "character_light_only_dark = " << (cfg.inventoryCharLightAuto ? "true" : "false") << "\n"
		   << "; false = equipped items leave the bag grid and sit only in their slots\n"
		   << "show_equipped_in_bag = " << (cfg.inventoryShowWornInBag ? "true" : "false") << "\n"
		   << "; the vanilla container / corpse menu opens the Elerium transfer window instead\n"
		   << "replace_container_menu = " << (cfg.replaceContainerMenu ? "true" : "false") << "\n"
		   << "; trading with a merchant opens the Elerium trade window (vanilla prices, perks and rules)\n"
		   << "replace_barter_menu = " << (cfg.replaceBarterMenu ? "true" : "false") << "\n"
		   << "; the vanilla magic menu (P, Tab -> Magic) opens the Elerium magic page\n"
		   << "replace_magic_menu = " << (cfg.replaceMagicMenu ? "true" : "false") << "\n"
		   << "replace_favorites_menu = " << (cfg.replaceFavoritesMenu ? "true" : "false") << "\n"
		   << "; alchemy in the Elerium window (the game mixes, as with tempering)\n"
		   << "replace_alchemy_menu = " << (cfg.replaceAlchemyMenu ? "true" : "false") << "\n"
		   << "; the game's own \"Do you want to create this item?\" after every craft, improvement and potion in Elerium's window\n"
		   << "; (off: enchanting and learning an enchantment are asked in Elerium's own window)\n"
		   << "confirm_crafting = " << (cfg.confirmCrafting ? "true" : "false") << "\n"
		   << "; enchanting in the Elerium window (the game enchants, as with tempering) - a trial, off by default\n"
		   << "replace_enchanting_menu = " << (cfg.replaceEnchantingMenu ? "true" : "false") << "\n"
		   << "replace_follower_menu = " << (cfg.replaceFollowerMenu ? "true" : "false") << "\n"
		   << "; sleep / wait: an Elerium panel (the game still sleeps and waits its own way)\n"
		   << "replace_sleep_wait_menu = " << (cfg.replaceSleepWaitMenu ? "true" : "false") << "\n"
		   << "; gifts scripts ask for (spouse, children, quests) in the transfer window; the script gets the gifts' value as before\n"
		   << "replace_gift_menu = " << (cfg.replaceGiftMenu ? "true" : "false") << "\n"
		   << "; the Tab menu (skills / items / journal / map) as an Elerium menu: laid out by the HUD preset, styled by the window skin\n"
		   << "replace_tween_menu = " << (cfg.replaceTweenMenu ? "true" : "false") << "\n"
		   << "; the Tab menu's look from another window skin (MenuSkins/<name>.json, its \"tween\" group); empty: the same as the windows\n"
		   << "tween_skin = " << cfg.tweenSkin << "\n"
		   << "; trading as a deal: pick what you give and get, then confirm (Trade: gold balances itself; Barter: you set the gold)\n"
		   << "barter_deal_mode = " << (cfg.barterDealMode ? "true" : "false") << "\n"
		   << "; workbench recipes (forge, tanning rack, smelter, cooking pot, mod benches) open the Elerium crafting page;\n"
		   << "; tempering, alchemy and enchanting keep the vanilla menu\n"
		   << "replace_crafting_menu = " << (cfg.replaceCraftingMenu ? "true" : "false") << "\n"
		   << "; pickpocketing opens the Elerium loot window (chances shown; the game rolls every attempt)\n"
		   << "replace_pickpocket_menu = " << (cfg.replacePickpocketMenu ? "true" : "false") << "\n"
		   << "; true: a stack of potions / food / poisons / scrolls / ingredients put on a quick slot leaves the bag and lives in the slot;\n"
		   << "; false: the slot only points at what stays in the bag\n"
		   << "quick_slots_hold_items = " << (cfg.quickSlotsHoldItems ? "true" : "false") << "\n"
		   << "; grindstone / armour workbench in the Elerium window; the vanilla menu stays open underneath and does the improving\n"
		   << "replace_tempering_menu = " << (cfg.replaceTemperingMenu ? "true" : "false") << "\n"
		   << "; true: a bench where a hand-crafting mod plays its own scene stays vanilla for it (Hearthcooking: cooking pot\n"
		   << "; and oven, Hearthbrew: alchemy lab, Hearthedging: grindstone) - both taking it over at once locks the game up\n"
		   << "yield_to_handcraft_mods = " << (cfg.yieldToHandcraftMods ? "true" : "false") << "\n\n"
		   << "[Loot]\n"
		   << "; off = leave looting alone, disable_quickloot = vanilla container menu,\n"
		   << "; elerium = Elerium quick-loot list at the crosshair, window = Elerium loot window\n"
		   << "mode = " << (cfg.lootMode == 0 ? "off" : cfg.lootMode == 1 ? "disable_quickloot" : cfg.lootMode == 3 ? "window" : "elerium") << "\n"
		   << "; loot window: the container fills the left side, the inventory the right\n"
		   << "split_window = " << (cfg.lootSplitWindow ? "true" : "false") << "\n"
		   << "max_rows = " << cfg.lootMaxRows << "\n"
		   << "; quick-loot keys: a key or a combo (Ctrl+E, Alt+F...); 0 = the game's: Activate, Ready Weapon, Shift+Activate\n"
		   << "key_take = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.lootKeyTake)) << "\n"
		   << "key_take_all = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.lootKeyTakeAll)) << "\n"
		   << "key_open = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.lootKeyOpen)) << "\n";

		return ss.str();
	}

	bool ConfigManager::Save(bool a_now)
	{
		const std::string text = Render(Get());
		// Written off-thread: Save() is reached from the frame hook (MaybeAutoSave). A failed write
		// is logged by the writer and no longer retried every frame.
		dirty_.store(false, std::memory_order_release);
		std::vector<std::filesystem::path> files{ GetIniPath() };
		if (UserFiles::Root() != UserFiles::ModRoot()) files.push_back(UserFiles::Own("EleriumUI.ini"));
		for (const auto& f : files) {
			if (a_now) FormUtils::WriteTextFileAtomic(f, text);
			else FormUtils::WriteTextFileAtomicAsync(f, text);
		}
		return true;
	}

	std::vector<std::string> ConfigManager::IniNotes() const
	{
		std::shared_lock lk(mutex_);
		return iniNotes_;
	}

	void ConfigManager::FlushIfDirty()
	{
		if (dirty_.load(std::memory_order_acquire)) {
			Save();
		}
	}

	void ConfigManager::MaybeAutoSave()
	{
		if (!dirty_.load(std::memory_order_acquire)) return;
		std::chrono::steady_clock::time_point last;
		{
			std::shared_lock lk(mutex_);
			last = lastDirtyAt_;
		}
		if (std::chrono::steady_clock::now() - last >= std::chrono::milliseconds(400)) {
			Save();
		}
	}

	PluginConfig ConfigManager::Get() const
	{
		std::shared_lock lk(mutex_);
		return config_;
	}

	void ConfigManager::Update(const std::function<void(PluginConfig&)>& a_mutator, bool a_markDirty)
	{
		if (!a_mutator) return;
		{
			std::unique_lock lk(mutex_);
			a_mutator(config_);
			SyncFastAtomicsLocked(config_);
			if (a_markDirty) {
				lastDirtyAt_ = std::chrono::steady_clock::now();
			}
		}
		if (a_markDirty) {
			dirty_.store(true, std::memory_order_release);
		}
	}
}
