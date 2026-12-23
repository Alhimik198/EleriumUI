#pragma once

// When TrueHUD is installed, other mods talk to it (a lock-on mod sets the target, boss mods add
// bosses, combat mods register a "special" resource such as poise). The bridge listens in on those
// calls - it wraps a few entries of TrueHUD's own interface, calls TrueHUD as before, and keeps a
// copy - so Elerium's HUD shows the same: the locked target in the target bar, the boss in the boss
// bar, the player's special resource as a widget ("TrueHUD / special"). TrueHUD keeps working; its
// own HUD can be hidden in Studio (Vanilla HUD > third-party: menu:TrueHUD).
// The interface layout is TrueHUD's public TrueHUDAPI.h (GPL-3, see docs/THIRD_PARTY.md).

namespace Elerium::Game
{
	class TrueHudBridge
	{
	public:
		static TrueHudBridge* GetSingleton();

		void Install();             // kPostLoad: does nothing without TrueHUD.dll or with [HUD] truehud_bridge = false
		bool Active() const noexcept { return active_.load(std::memory_order_acquire); }

		// main thread
		RE::Actor* LockedTarget() const;  // what a lock-on mod set through TrueHUD (nullptr: none)
		void       UpdateOnMainThread();  // bosses -> the boss bar, the special resource -> its widget
		void       ResetOnLoad();         // another save: actor handles of the last one mean nothing now

		// the hooks (called from any thread by other mods)
		void OnTarget(RE::ActorHandle a_h, bool a_soft);
		void OnBoss(RE::ActorHandle a_h, bool a_add);
		void OnSpecial(std::function<float(RE::Actor*)> a_cur, std::function<float(RE::Actor*)> a_max, bool a_forPlayer);

	private:
		TrueHudBridge() = default;

		std::atomic<bool>                active_{ false };
		mutable std::mutex               mtx_;
		RE::ActorHandle                  target_{};
		RE::ActorHandle                  softTarget_{};
		std::vector<RE::ActorHandle>     bosses_;
		std::function<float(RE::Actor*)> specialCur_, specialMax_;
		bool                             specialForPlayer_{ false };
		// main thread
		RE::FormID                       pinnedBoss_{ 0 };
		bool                             widgetMade_{ false };
	};
}
