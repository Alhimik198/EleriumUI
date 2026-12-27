#pragma once

namespace Elerium::Core
{
	struct PluginConfig
	{
		std::uint32_t toggleEditorKey{ 0x42 };  // F8
		std::uint32_t toggleHudKey{ 0 };        // Optional dedicated key; Shift+toggleEditorKey also toggles HUD

		bool        hudEnabled{ true };
		bool        trueHudBridge{ false };  // opt-in: wraps TrueHUD's interface (another DLL's vtable)  // with TrueHUD installed: its lock-on target, bosses, special bar in Elerium's HUD too
		bool        pauseInEditor{ false };
		bool          simpleMode{ false };  // the settings and Studio: only the main choices
		float       uiScale{ 1.00f };   // the windows
		float       hudScale{ 1.00f };  // the whole HUD: bars, gaps, pictures and words (HUD::HudScale)
		std::string language{ "en" };
		float       hudTextOutline{ 0.7f };  // the dark edge around the HUD's words: 0 none (only the widget's shadow) .. 1
		int         timeFormat{ 0 };  // the time of day: 0 by the language, 1 24 hours, 2 AM / PM
		bool        smfRussian{ false };  // the SKSE Menu Framework page in Russian (its font may lack Cyrillic: English by default)
		std::string activePreset{ "EleriumDefault" };
		std::string iconPack{ "BorealGlass" };  // IconPacks/<name>: comes before Icons/ ("" = none)
		int         themeParts{ 14 };  // what a theme changes (UI::Themes::Part): all but the widgets' places
		std::string activeBundle;   // the last bundle applied (Bundles/<id>)
		bool        studioOtherHuds{ false };  // Studio: show (and edit) other mods' HUD elements on the canvas
		// 0 = Hearth (the inventory's warm dark look, for every window), 1 = Slate (the old cyan look)
		int         uiTheme{ 0 };
		bool        hearthSkinApplied{ false };  // the default preset was moved to the Hearth skin once
		bool        setupDone{ false };          // the setup wizard was finished or skipped (false: it opens at the main menu)

		bool  snapToGrid{ true };
		float gridSize{ 8.0f };
		bool  showGuides{ true };
		float safeZoneX{ 0.0f };
		float safeZoneY{ 0.0f };

		bool  compactBar{ false };  // Studio: the panels hidden

		// [Inventory] - Elerium grid inventory (optional)
		bool          inventoryEnabled{ true };
		std::uint32_t toggleInventoryKey{ 0x41 };  // F7
		std::uint32_t vanillaMenusKey{ 0x57 };      // F11: the vanilla menus instead of Elerium's, until pressed again (0 = none)
		std::uint32_t outfitNextKey{ 0 };          // outfit / weapon profiles (0 = not set)
		std::uint32_t outfitPrevKey{ 0 };
		std::uint32_t weaponNextKey{ 0 };
		std::uint32_t weaponPrevKey{ 0 };
		std::array<std::uint32_t, 5> outfitKeys{};  // straight to outfit profile 1..5 (0 = not set)
		std::array<std::uint32_t, 10> weaponKeys{};  // straight to weapon profile 1..10
		static constexpr int         kQuickSlots = 20;
		std::array<std::uint32_t, kQuickSlots> quickKeys{};  // quick slots 1..20 (0 = not set; none by default)

		// Profile keys by one index: 0..3 next/prev outfit, next/prev weapons; 4..8 outfit 1..5; 9..18 weapons 1..10.
		static constexpr int kLoadoutKeyCount = 19;
		std::uint32_t& LoadoutKey(int a_i)
		{
			switch (a_i) {
			case 0: return outfitNextKey;
			case 1: return outfitPrevKey;
			case 2: return weaponNextKey;
			case 3: return weaponPrevKey;
			default: return a_i < 9 ? outfitKeys[static_cast<std::size_t>(a_i - 4)] : weaponKeys[static_cast<std::size_t>(std::clamp(a_i - 9, 0, 9))];
			}
		}
		std::uint32_t LoadoutKey(int a_i) const { return const_cast<PluginConfig*>(this)->LoadoutKey(a_i); }
		bool          replaceVanillaInventory{ false };
		bool          inventory3DIcons{ true };
		bool          inventoryLivePreview{ true };
		float         inventoryCellSize{ 76.0f };
		// the cells of the other grids, each its own (0: as before - from the bag / the window skin)
		float         inventoryContainerCell{ 0.0f };  // the container / loot grid, px; 0: from the bag
		float         inventoryMagicCell{ 0.0f };      // the magic grid, px; 0: the skin's
		float         inventoryQuickCell{ 0.0f };      // the quick slots, px; 0: the skin's
		float         inventoryDollCell{ 1.0f };       // the doll's cells: a share of the size that fits (0.6..1)
		int           inventoryIconSize{ 128 };
		bool          inventoryIconNative{ true };      // icon_renderer: the own renderer (true) or the engine's item scene
		bool          inventoryIconPrewarm{ true };     // icons for what is around, captured in the background while the window is open
		bool          inventoryIconNormalize{ true };   // lift dark 3D icons towards inventoryIconBrightness
		float         inventoryIconBrightness{ 0.34f };
		// the look of the inventory / magic / crafting window
		std::string   menuSkin{ "NordicForge" };          // MenuSkins/<name>.json: the look of the windows
		std::string   tweenSkin{ "BrassAutomaton" };                 // the Tab menu's look from another MenuSkins/<name>.json; empty: the windows' skin
		int           inventoryPanelSide{ 0 };        // 0 right, 1 centre, 2 left
		bool          inventoryBagList{ false };      // the bag as rows (name, type, weight, value...) instead of cells
		bool          inventoryContainerList{ false };
		bool          inventoryTradeList{ false };
		bool          inventoryMagicList{ false };
		int           inventoryListSort{ -1 };        // the rows' column: -1 as the grid has them, 0 name, 1 type, 2 damage / armour, 3 weight, 4 value, 5 value per weight
		bool          inventoryListSortDesc{ true };
		int           inventoryBagLayout{ 2 };        // the bag: 0 below the character, 1 a column on the right, 2 on the left
		std::string   inventoryLayout{ "Elerium Default" };            // InventoryLayouts/<name>.json: the window as blocks placed by hand; empty = automatic
		float         inventoryPanelHeight{ 0.89f };  // of the screen
		float         inventoryPanelWidth{ 1.11f };    // times the automatic width
		float         inventorySidePane{ 0.31f };     // loot / magic pane, of the screen width
		float         inventoryPanelOpacity{ 1.0f };
		float         inventoryFontScale{ 0.98f };
		float         inventoryWorldDimAround{ 0.22f };  // darkening of the world beside the panel
		bool          inventoryShowNew{ true };
		int           inventorySort{ 0 };
		bool          inventorySortDesc{ true };
		bool          inventoryShowCharacter{ true };   // camera turns to the player behind the stage
		bool          inventoryShowWornInBag{ false };  // equipped items stay visible in the bag grid
		bool          inventoryAnimateCharacter{ true };  // idle animation keeps playing while paused
		bool          inventoryRefreshModel{ true };      // rebuild the character's 3D after an equip (paused game, physics)
		float         inventoryWorldDim{ 0.87f };         // character view: how dark the world around the panel is (0..1)
		float         inventoryCharLight{ 2.3f };         // character view: strength of the light by the camera (0 = off)
		bool          inventoryCharLightAuto{ false };     // ... only when it is dark (not outdoors by day)
		bool          replaceContainerMenu{ false };    // vanilla container / corpse menu -> Elerium transfer window
		bool          replaceBarterMenu{ true };        // vanilla barter menu -> Elerium trade window
		bool          replaceMagicMenu{ true };         // vanilla magic menu -> the Elerium magic page
		bool          replaceCraftingMenu{ true };      // workbench recipes (forge, tanning, cooking...) -> the Elerium crafting page
		bool          replacePickpocketMenu{ true };    // pickpocketing -> the Elerium loot window (the game rolls every attempt)
		bool          replaceTemperingMenu{ true };
		bool          confirmCrafting{ false };          // the game's own "create this item?" after every craft, improvement and potion
		bool          yieldToHandcraftMods{ true };     // a bench a hand-crafting mod (Hearthcooking...) plays at stays vanilla
		bool          replaceFavoritesMenu{ true };
		bool          replaceAlchemyMenu{ true };
		bool          replaceEnchantingMenu{ false };  // arcane enchanter -> the Elerium page over the hidden vanilla menu (trial: off by default)
		bool          replaceFollowerMenu{ true };
		bool          replaceSleepWaitMenu{ true };  // sleep / wait: an Elerium panel over the hidden vanilla menu
		bool          replaceGiftMenu{ true };       // giving / taking gifts (scripts' gift menu) in the transfer window
		bool          replaceTweenMenu{ true };  // the Tab menu (tween menu) -> the Elerium one, laid out by the preset
		bool          barterDealMode{ true };           // trade as a deal (offer, then confirm; Trade / Barter) instead of instant buy / sell      // a follower's inventory (trade items) -> the Elerium loot window      // alchemy lab -> the Elerium page over the hidden vanilla menu (trial: off by default)     // the favourites menu (Q) -> the Elerium favourites panel     // grindstone / armour workbench -> the Elerium page (the game improves)
		bool          quickSlotsHoldItems{ true };      // a potion / food / scroll stack put on a quick slot leaves the bag (as arrows in the quiver)

		// [Loot] 0 = leave as is, 1 = disable QuickLoot (vanilla container menu), 2 = Elerium quick loot,
		// 3 = Elerium loot window (container on the left, inventory on the right)
		int           lootMode{ 2 };
		bool          lootSplitWindow{ true };  // transfer window: container as a full left pane
		int           lootMaxRows{ 8 };
		// quick-loot list keys: a key or a combo (KeyCodes: scan code, Ctrl 1<<16, Shift 1<<17);
		// 0 = the game's (Activate, Ready Weapon, Shift+Activate). Defaults: E, Shift+E, Ctrl+E.
		std::uint32_t lootKeyTake{ 0x12 };
		std::uint32_t lootKeyTakeAll{ 0x12 | (1u << 17) };
		std::uint32_t lootKeyOpen{ 0x12 | (1u << 16) };
	};

	class ConfigManager
	{
	public:
		static ConfigManager* GetSingleton();

		void         Load();
		bool         Save(bool a_now = false);  // a_now: written before it returns
		void         FlushIfDirty();
		void         MaybeAutoSave();
		PluginConfig Get() const;
		void         Update(const std::function<void(PluginConfig&)>& a_mutator, bool a_markDirty = true);

		bool  IsHudEnabledFast() const noexcept { return hudEnabledFast_.load(std::memory_order_acquire); }
		bool  IsRussianFast() const noexcept { return langFast_.load(std::memory_order_acquire) == 1; }
		bool  IsSnapToGridFast() const noexcept { return snapToGridFast_.load(std::memory_order_acquire); }
		bool  IsShowGuidesFast() const noexcept { return showGuidesFast_.load(std::memory_order_acquire); }
		float GetGridSizeFast() const noexcept { return gridSizeFast_.load(std::memory_order_acquire); }
		bool  IsInventory3DIconsFast() const noexcept { return icons3DFast_.load(std::memory_order_acquire); }
		float GetHudScaleFast() const noexcept { return hudScaleFast_.load(std::memory_order_acquire); }
		float GetHudTextOutlineFast() const noexcept { return outlineFast_.load(std::memory_order_acquire); }
		bool  IsShowNewItemsFast() const noexcept { return showNewFast_.load(std::memory_order_acquire); }

		static std::filesystem::path GetIniPath();
		std::vector<std::string>     IniNotes() const;  // lines of EleriumUI.ini not understood when it was read
		std::string                  IniText() const { return Render(Get()); }
		// every setting as the ini has it: "[section] key", value
		std::vector<std::pair<std::string, std::string>> Settings() const;
		// a value put into a_cfg (not into the settings) by such a name; false: not understood. a_exact false: it was
		// out of range and taken at its edge
		static bool Read(PluginConfig& a_cfg, const std::string& a_name, const std::string& a_value, bool& a_exact);

	private:
		ConfigManager() = default;
		static std::string Render(const PluginConfig& cfg);
		static void        Assign(PluginConfig& loaded, const std::string& section, const std::string& key, const std::string& val);
		void SyncFastAtomicsLocked(const PluginConfig& a_cfg) noexcept;

		mutable std::shared_mutex             mutex_;
		PluginConfig                          config_{};
		std::vector<std::string>              iniNotes_;
		std::atomic<bool>                     hudEnabledFast_{ true };
		std::atomic<std::uint8_t>             langFast_{ 0 };
		std::atomic<bool>                     snapToGridFast_{ true };
		std::atomic<bool>                     showGuidesFast_{ true };
		std::atomic<float>                    gridSizeFast_{ 8.0f };
		std::atomic<bool>                     icons3DFast_{ true };
		std::atomic<bool>                     showNewFast_{ true };
		std::atomic<float>                    outlineFast_{ 0.7f };
		std::atomic<float>                    hudScaleFast_{ 1.0f };
		std::atomic<bool>                     dirty_{ false };
		std::chrono::steady_clock::time_point lastDirtyAt_{};
	};
}
