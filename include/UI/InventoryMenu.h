#pragma once

// Engine menu that hosts the Elerium grid inventory.
// - kPausesGame + kCustomRendering: the engine calls PostDisplay() in its UI render pass, the
//   only place where Inventory3DManager can draw (used by HUD::ItemCapture for 3D icons).
// - The ImGui window itself is drawn by OverlayRenderer (on top of everything); input is
//   routed to ImGui by OverlayRenderer / HotkeyManager while the menu is open.

namespace Elerium::UI
{
	class InventoryMenu : public RE::IMenu
	{
	public:
		static constexpr const char* MENU_NAME = "EleriumInventoryMenu";

		static void Register();
		static void RequestOpen();
		static void RequestClose();
		// Open in transfer mode for a container / corpse (main thread).
		static void RequestOpenForContainer(RE::ObjectRefHandle a_ref);
		// Open on the magic page.
		static void RequestOpenMagic();
		// Open as the favourites panel.
		static void RequestOpenFavorites();
		// The favourites key was pressed: a moment later ours opens if the game has no favourites (its own menu
		// stays shut then; quick slots and sets are on ours).
		static void OpenEmptyFavoritesSoon();
		// Open as the Tab menu over the hidden vanilla TweenMenu (main thread).
		static void RequestOpenTween();
		static bool TweenQueued() noexcept { return openOnTween_.load(std::memory_order_acquire); }
		static bool TweenOpen() noexcept { return tweenOpen_.load(std::memory_order_acquire); }
		// Open as the sleep / wait panel over the hidden vanilla Sleep/Wait menu (main thread).
		static void RequestOpenSleepWait();
		static bool SleepWaitOpen() noexcept { return sleepOpen_.load(std::memory_order_acquire); }
		// Open as the gift window over the hidden vanilla gift menu (main thread).
		static bool GiftOpen() noexcept { return giftOpen_.load(std::memory_order_acquire); }
		static void Toggle();
		static bool IsOpen() noexcept { return open_.load(std::memory_order_acquire); }
		static bool CanOpenNow();
		// Another mod's / the game's window opened over ours (a script's message box, UIExtensions lists, a book,
		// a container a script opened...): ours stops drawing and taking input until it is gone, and stays open.
		// Any menu that opened after ours and takes the cursor, pauses the game or is modal counts (a property,
		// not a list of names: HUD overlays do none of those). After grid-inventory's suppression (GPL-3).
		static bool OtherMenuOnTop() noexcept { return otherOnTop_.load(std::memory_order_acquire); }
		// F11 (ini [Hotkeys] vanilla_menus): the vanilla menus open as they are, until pressed again (not saved).
		// The way out for a mod that only works with the game's own inventory / magic menu.
		static void ToggleVanillaMenus();
		static void SetVanillaMenus(bool a_on);
		static bool VanillaMenus() noexcept { return vanillaMenus_.load(std::memory_order_acquire); }
		static bool GamepadInUse();  // the game's gamepad is on: the Tab / sleep panels stay vanilla
		static void ResetSession();  // a save is loaded / a new game: nothing pending from the last one
		// main thread, often: a menu left open by mistake keeps the game from saving (the pause menu
		// is off while ours is up) - ours registered but not shown, or a hidden vanilla crafting menu
		// left behind; logged and closed
		static void Watchdog();
		// main thread: the hidden vanilla crafting menu quits its own way (and gets the player up)
		static void QuitVanillaCrafting();

		InventoryMenu();
		~InventoryMenu() override;

		RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_message) override;
		void                   AdvanceMovie(float a_interval, std::uint32_t a_currentTime) override;
		void                   PostDisplay() override;

	private:
		class MenuSink;

		static RE::IMenu* Creator();
		void              OnShow();
		void              OnHide();

		static inline std::atomic<bool> open_{ false };
		static inline std::atomic<bool> otherOnTop_{ false };
		static inline std::atomic<bool> vanillaMenus_{ false };
		static inline std::vector<std::string> others_;  // main thread only: the menus over ours
		static void TrackOtherMenu(const RE::MenuOpenCloseEvent& a_event);
		static void PruneOtherMenus();
		bool menuControlsOn_{ true };  // a script turning the menu controls off closes the vanilla inventory: ours too
		static inline std::atomic<bool> pendingOpenAfterVanilla_{ false };
		static inline std::atomic<bool> pendingContainerAfterVanilla_{ false };
		static inline RE::ObjectRefHandle pendingContainer_{};  // main thread only
		static inline bool                pendingPickpocket_{ false };  // main thread only
		static inline bool                pendingFollower_{ false };    // main thread only
		static inline bool                pendingTemper_{ false };      // main thread only
		static inline std::atomic<bool>   temperOpen_{ false };         // ours is up over a hidden vanilla tempering menu
		static inline bool                pendingAlchemy_{ false };     // main thread only
		static inline bool                pendingCraftHidden_{ false }; // main thread only
		static inline std::atomic<bool>   craftHiddenOpen_{ false };    // ours is up over a hidden vanilla crafting menu (forge, tanning...)
		static inline std::atomic<std::uint64_t> getUpCheckAt_{ 0 };   // after a bench: check the player got up
		static inline std::uint64_t       lastWatch_{ 0 };
		static inline std::atomic<bool>   alchemyOpen_{ false };        // ours is up over a hidden vanilla alchemy menu
		static inline bool                pendingEnchant_{ false };     // main thread only
		static inline std::atomic<bool>   enchantOpen_{ false };        // ours is up over a hidden vanilla enchanting menu
		static inline std::atomic<bool> pendingBarterAfterVanilla_{ false };
		static inline RE::ActorHandle     pendingMerchant_{};   // main thread only
		static inline std::atomic<bool> pendingMagicAfterVanilla_{ false };
		static inline std::atomic<bool> openOnMagic_{ false };
		static inline std::atomic<bool> pendingFavoritesAfterVanilla_{ false };
		static inline std::atomic<bool> openOnFavorites_{ false };
		static inline std::atomic<bool> openOnTween_{ false };
		static inline std::atomic<bool> tweenOpen_{ false };
		static inline std::atomic<bool> openOnSleep_{ false };
		static inline std::atomic<bool> sleepOpen_{ false };
		struct PendingGift
		{
			RE::ObjectRefHandle other;       // the receiver (giving) or the gifter (taking)
			bool            giving{ true };
			RE::FormID      filter{ 0 };     // a form list: only these may change hands
			bool            showStolen{ false };
		};
		static inline std::optional<PendingGift> pendingGift_{};  // main thread only
		static inline std::atomic<bool>          giftOpen_{ false };
		static inline std::atomic<bool> pendingCraftAfterVanilla_{ false };
		static inline RE::FormID        pendingBench_{ 0 };  // main thread only
		bool                            craft_{ false };      // opened from a workbench (no character view)
		bool                            barter_{ false };     // this opening trades (no character view)
		bool                            favorites_{ false };  // the favourites panel (no character view)
		bool                            shown_{ false };
		bool                            tween_{ false };      // the Tab menu (TweenWindow), nothing else
		bool                            sleep_{ false };      // the sleep / wait panel (SleepWaitWindow), nothing else
		bool                            gift_{ false };       // giving / taking gifts over the hidden vanilla gift menu
		float                           refreshTimer_{ 0.0f };
	};
}
