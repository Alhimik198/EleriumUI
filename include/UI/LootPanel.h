#pragma once

// Elerium quick loot: a small list next to the crosshair while it rests on an unlocked
// container or a corpse. Activate takes the selected item, Ready Weapon takes everything,
// the mouse wheel moves the selection, Shift + Activate opens the full transfer window.
// Also owns the QuickLoot integration ([Loot] mode): QuickLoot IE is turned off through its
// API, older QuickLoot builds by hiding their menu.

namespace Elerium::UI
{
	class LootPanel
	{
	public:
		static LootPanel* GetSingleton();

		void Install();                // kDataLoaded: QuickLoot API + menu sink
		void ApplyQuickLootMode();     // call when [Loot] mode may have changed (cheap)
		// Overlay frame: hands the work (crosshair target, container scan, QuickLoot mode) to the game
		// thread, so nothing in the engine changes in the middle of rendering. True while it shows.
		bool Update(float a_dt);
		void Render(ImVec2 a_display);  // inside the overlay ImGui frame
		bool ConsumeInput(const RE::ButtonEvent* a_btn);  // input hook: true = eat the event
		bool IsVisible() const noexcept { return visible_.load(std::memory_order_acquire); }
		// names of the take / take all / open keys as they work now (a set key, or the game's)
		static std::array<std::string, 3> KeyLabels();

	private:
		bool TryGrab();  // a long hold of Activate: the game's own grab (drag a body)
		LootPanel() = default;

		class MenuSink;
		struct QuickLootV20
		{
			virtual void DisableLootMenu(const char* a_plugin) = 0;
			virtual void EnableLootMenu(const char* a_plugin) = 0;
		};

		void TakeSelected();
		void TakeAll();
		void OpenTransfer();

		// QuickLoot IE 4.x: the exported interface; 3.x: SKSE messages (PluginRequests, API 1.0)
		bool QuickLootActive() const noexcept { return quickLoot_ || quickLootMsg_; }
		static bool QuickLootMsgConnect();
		static bool QuickLootMsgQuery(std::uint32_t a_request);
		// 3.x: its request handler re-checks the crosshair container and, unless the game is paused (or
		// the camera / beast form stops it first), reads that container without a null check. With no
		// container in the crosshair (main menu, start-up) that crashed or hung the game. The request is
		// kept here and sent from the game thread only while the game is paused.
		void        FlushQuickLootMsg();
		std::atomic<int> quickLootMsgPending_{ -1 };  // -1 nothing, 0 enable, 1 disable

		QuickLootV20*      quickLoot_{ nullptr };
		bool               quickLootMsg_{ false };
		int                appliedMode_{ -1 };
		std::atomic<bool>  visible_{ false };
		std::atomic<bool>  updateQueued_{ false };
		void               DoUpdate(float a_dt);
		std::atomic<bool>  hasItems_{ false };
		std::atomic<int>   wheel_{ 0 };
		RE::FormID         targetId_{ 0 };
		std::uint64_t      selectedId_{ 0 };  // Game::ItemKey
		enum class PressRole : std::uint8_t { None, Take, TakeAll, Open };
		struct Press
		{
			PressRole        role{ PressRole::None };  // what the key down was taken for
			RE::INPUT_DEVICE device{ RE::INPUT_DEVICE::kNone };
			std::uint32_t    code{ 0 };
			bool             activate{ false };       // it is the game's Activate key (a hold grabs)
			bool             takeOnRelease{ false };
		};
		Press press_;  // the press the panel took, until its key comes up
		int                selected_{ 0 };
		int                scroll_{ 0 };
		float              fade_{ 0.0f };
	};
}
