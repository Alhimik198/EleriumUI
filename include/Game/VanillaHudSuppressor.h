#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	// Non-destructive runtime visibility control of the HUD: vanilla HUDMenu clips (by their instance
	// names in hudmenu.swf), SkyUI widgets in the HUD's WidgetContainer (by their .swf) and whole menus
	// of other mods (TrueHUD, detection meters... by menu name). Nothing on disk is touched; hidden
	// clips are re-asserted now and then against the movie's own animations.
	class VanillaHudSuppressor
	{
	public:
		static VanillaHudSuppressor* GetSingleton();

		// Each frame, from the main thread: what should be hidden and moved. The clips themselves are touched a
		// little later, on the thread that advances the movies (Core::QueueUiTask).
		void Update(const HUD::VanillaHudFlags& a_flags, bool a_masterHudEnabled);
		// everything as it was before we touched it, then forgotten (a load): at the same safe moment
		void RequestReset();
		// what the game writes in its corner goes to Elerium's feed while that stands in its place
		void InstallMessageHook();
		// the HUD movie closing (main menu, quitting) drops the clips held from it while it still exists
		void InstallMenuSink();

		// Studio: what other mods put on the screen, found on the next frame (key, label, kind)
		struct ExternalElement
		{
			std::string key;    // "skyui:<swf>" or "menu:<menu name>"
			std::string label;
			bool        visibleNow{ true };
			bool        working{ false };  // a menu or a prompt one works with: hidden, it can't be used
		};
		static bool IsWorking(std::string_view a_key);  // told by its name alone
		void                         RequestScan() noexcept { scanRequested_.store(true, std::memory_order_release); }
		std::vector<ExternalElement> LastScan() const;
		// what was found last, then what a_flags hide or move though it is not there now
		std::vector<ExternalElement> ListExternal(const HUD::VanillaHudFlags& a_flags) const;
		// hides every widget of ListExternal at once (working menus stay as they are), or shows all of it
		// (places and scales stay)
		void HideAllExternal(HUD::VanillaHudFlags& a_flags, bool a_hide) const;
		// where each element of another mod is on the screen now (fractions of the screen: x0, y0, x1, y1)
		std::unordered_map<std::string, ImVec4> ExternalBounds() const;
		void SetMeasuring(bool a_on) noexcept { measuring_.store(a_on, std::memory_order_release); }  // Studio open: keep the bounds fresh

		// Diagnostics: is what should be hidden out of sight? Looked at right before each frame's own hiding, so
		// that something showing it again in between is seen.
		struct Watched
		{
			std::string                 key;            // of another mod's element (as ExternalElement); empty: the game's
			bool HUD::VanillaHudFlags::*flag{ nullptr };
			int                         frames{ 0 };    // it was there; 0: never
			int                         shown{ 0 };     // and seen
		};
		void RequestWatch(int a_frames);
		bool WatchBusy() const noexcept { return watchLeft_.load(std::memory_order_acquire) > 0; }
		std::optional<std::vector<Watched>> WatchResult() const;  // empty: not finished (no HUD: not in the game)
		void HideAgain() noexcept { hideAgain_.store(true, std::memory_order_release); }

	private:
		VanillaHudSuppressor() = default;
		void PostWork();
		void Work();
		void Apply(const HUD::VanillaHudFlags& a_flags, bool a_masterHudEnabled);
		void ResetCache();  // under workLock_
		void PutBack();
		void Watch(RE::GFxMovieView* a_hud, const HUD::VanillaHudFlags& a_eff);
		void Scan(RE::GFxMovieView* a_hud);
		void ApplyExternal(RE::GFxMovieView* a_hud, const std::vector<std::string>& a_hidden, bool a_force);
		bool HiddenMovieReplaced() const;
		void ApplyTransforms(RE::GFxMovieView* a_hud, const std::vector<HUD::ExternalTransform>& a_moved);

		static constexpr std::size_t kSlotCount = 18;
		struct CachedSlot
		{
			static constexpr std::size_t kMost = 24;
			std::array<RE::GFxValue, kMost> clips{};
			std::array<std::string, kMost>  names{};  // the path of each: a clip found again keeps what it was like
			std::uint8_t                count{ 0 };
			bool                        resolved{ false };
			// how each clip was before we hid it, given back when it is shown again
			std::array<bool, kMost>     origVisible{};
			std::array<double, kMost>   origAlpha{};
			std::array<bool, kMost>     haveOrig{};
		};

		static void ShowSlot(CachedSlot& a_slot);
		static void FindClips(RE::GFxValue& a_root, std::span<const char* const> a_paths, CachedSlot& a_slot);

		// what the main thread asked for last
		std::mutex                         wantedLock_;
		HUD::VanillaHudFlags               wanted_{};        // guarded by wantedLock_
		bool                               wantedMaster_{ false };  // the same
		bool                               haveWanted_{ false };    // the same
		std::atomic<bool>                  resetWanted_{ false };
		std::atomic<bool>                  workQueued_{ false };  // one task at a time, however long a loading is
		// Held while the clips and all below are used: by the task, and by the HUD menu's closing, which comes from
		// elsewhere and can't wait. Taken outside of SafeStage (see there).
		std::recursive_mutex               workLock_;

		RE::GFxMovieView*                  lastMovie_{ nullptr };
		HUD::VanillaHudFlags               lastApplied_{};
		bool                               hasApplied_{ false };
		std::uint32_t                      reassertTick_{ 0 };
		std::array<CachedSlot, kSlotCount> cachedSlots_{};
		std::array<bool, kSlotCount>       slotHidden_{};

		std::vector<std::string>           externalHidden_;  // what this class hid, to show it again
		std::unordered_map<std::string, bool> externalWasVisible_;  // their visibility before that
		std::unordered_map<std::string, double> externalWasAlpha_;  // and their alpha
		std::unordered_map<std::string, const void*> hiddenMovies_;  // the movie each hidden menu had, only compared
		std::atomic<bool>                  scanRequested_{ false };
		std::atomic<int>                   watchLeft_{ 0 };
		std::atomic<bool>                  watchNew_{ false };
		std::atomic<bool>                  hideAgain_{ false };
		std::vector<Watched>               watch_;      // guarded by workLock_
		std::optional<std::vector<Watched>> watchDone_;  // guarded by scanLock_
		mutable std::mutex                 scanLock_;
		std::vector<ExternalElement>       scan_;
		struct Base { double x{ 0 }, y{ 0 }, xs{ 100 }, ys{ 100 }; };
		std::unordered_map<std::string, Base>   bases_;   // where the mod had the element before we moved it
		std::unordered_map<std::string, ImVec4> bounds_;  // guarded by scanLock_
		std::atomic<bool>                       measuring_{ false };
		std::uint32_t                           transformTick_{ 0 };
	};
}
