#pragma once

#include "HUD/HudTypes.h"
#include "HUD/IconRenderer.h"

namespace Elerium::Game
{
	enum class DamageKind : std::uint8_t
	{
		Physical = 0,
		Crit,
		Sneak,
		PowerAttack,
		Blocked,
		Fire,
		Frost,
		Shock,
		Poison,
		Magic,
		Heal,
		PlayerTaken
	};

	struct FloatingDamagePopup
	{
		RE::NiPoint3 worldPos{};
		RE::FormID   targetId{ 0 };
		float        offsetX{ 0.0f };
		float        offsetY{ 0.0f };
		float        velX{ 0.0f };
		float        velY{ -115.0f };
		float        amount{ 0.0f };
		DamageKind   kind{ DamageKind::Physical };
		HUD::IconId  icon{ HUD::IconId::None };
		float        ageSec{ 0.0f };
		float        durationSec{ 1.35f };
		bool         isCrit{ false };
		bool         isPlayerTarget{ false };
		bool         screenSpaceDemo{ false };
	};

	struct WorldActorInfo
	{
		RE::FormID    formId{ 0 };
		std::string   name;
		std::uint16_t level{ 1 };
		float         hpCur{ 100.0f };
		float         hpMax{ 100.0f };
		float         mpCur{ 100.0f };
		float         mpMax{ 100.0f };
		float         spCur{ 100.0f };
		float         spMax{ 100.0f };
		RE::NiPoint3  headWorldPos{};
		float         distance{ 0.0f };
		bool          isHostile{ false };
		bool          isTeammate{ false };
		bool          isSummon{ false };
		bool          isInCombat{ false };
		bool          isBoss{ false };
		bool          isCrosshairTarget{ false };
		bool          hasLos{ true };
	};

	struct CompanionInfo
	{
		RE::FormID    formId{ 0 };
		std::string   name;
		std::uint16_t level{ 1 };
		float         hpCur{ 100.0f };
		float         hpMax{ 100.0f };
		float         mpCur{ 100.0f };
		float         mpMax{ 100.0f };
		bool          isSummon{ false };
		bool          isInCombat{ false };
	};

	struct LootNotification
	{
		std::string  text;
		std::int32_t count{ 1 };
		HUD::IconId  icon{ HUD::IconId::LootBag };
		RE::FormID   formId{ 0 };
		std::string  pluginName;
		float        ageSec{ 0.0f };
		float        durationSec{ 4.5f };
		bool         message{ false };  // the game's own words: as they are, without "+", in several lines if need be
		bool         whole{ false };    // a message shown to its last line: the feed's box grows for it
		std::optional<ImVec4> color;    // of the text; none: the widget's
	};

	// what was sent to the feed, for whoever looks into it later (SPF)
	struct FeedLine
	{
		std::int64_t atMs{ 0 };  // steady clock
		std::string  source;     // "pickup", "game", "plugin", "script"
		std::string  text;
		std::int32_t count{ 1 };
		float        seconds{ 0.0f };
		const char*  dropped{ nullptr };  // why it was not shown; null: it was
	};

	struct HitMarkerState
	{
		float remainingSec{ 0.0f };
		float totalSec{ 0.18f };
		bool  isCrit{ false };
		bool  isKill{ false };
	};

	class CombatTracker final :
		public RE::BSTEventSink<RE::TESHitEvent>,
		public RE::BSTEventSink<RE::TESContainerChangedEvent>
	{
	public:
		static CombatTracker* GetSingleton();

		void Install();
		void ResetOnLoad();

		void UpdateOnMainThread(
			float                     a_dt,
			const HUD::WorldHudConfig& a_cfg,
			RE::FormID                a_crosshairTargetId,
			bool                      a_inGame,
			bool                      a_paused,
			bool                      a_collectActors,
			bool                      a_collectCompanions,
			bool                      a_collectBoss);

		void SpawnPreviewDamageBurst();

		// Public SDK bridges (thread-safe)
		void PushExternalNotification(std::string a_text, std::int32_t a_count, HUD::IconId a_icon, float a_durationSec);
		// a message the game would show in its corner; one that only tells of a thing just picked up is left
		// out: the feed has that line already (a_added: the game's word for it, sAddItemtoInventory)
		// A script's words (any thread): whole, in its colour. False when too many are waiting.
		bool PushMessage(std::string a_text, float a_durationSec, std::optional<ImVec4> a_color);
		void PushGameMessage(std::string_view a_text, std::string_view a_added);
		void SpawnExternalDamage(RE::NiPoint3 a_worldPos, float a_amount, DamageKind a_kind, bool a_isCrit, RE::FormID a_targetId);
		static bool IsBoss(RE::Actor* a_actor) { return BossBecause(a_actor) != nullptr; }  // game thread
		static const char* BossBecause(RE::Actor* a_actor);  // what makes it one; null: it is none
		static bool IsDragon(RE::Actor* a_actor);
		void SetPinnedBossActor(RE::FormID a_formId, std::string a_labelOverride);
		void ClearPinnedBossActor();

		std::vector<WorldActorInfo>      GetWorldActorsCopy() const;
		std::vector<CompanionInfo>       GetCompanionsCopy() const;
		std::optional<WorldActorInfo>    GetActiveBossCopy() const;
		std::vector<FloatingDamagePopup> GetPopupsCopy() const;
		std::vector<LootNotification>    GetNotificationsCopy() const;
		std::vector<FeedLine>            GetFeedLog() const;  // the newest last
		HitMarkerState                   GetHitMarkerState() const noexcept;
		bool                             HasBossFast() const noexcept { return hasBossFast_.load(std::memory_order_acquire); }
		bool                             HasCompanionsFast() const noexcept { return hasCompanionsFast_.load(std::memory_order_acquire); }

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESHitEvent*                    a_event,
			RE::BSTEventSource<RE::TESHitEvent>*      a_source) override;

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESContainerChangedEvent*              a_event,
			RE::BSTEventSource<RE::TESContainerChangedEvent>* a_source) override;

	private:
		CombatTracker() = default;

		struct CharacterDamageHook
		{
			static void thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage);
			static inline REL::Relocation<decltype(thunk)> orig;
		};

		struct PlayerDamageHook
		{
			static void thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage);
			static inline REL::Relocation<decltype(thunk)> orig;
		};

		struct PendingDamageEvent
		{
			RE::NiPoint3 worldPos{};
			RE::FormID   targetId{ 0 };
			RE::FormID   attackerId{ 0 };
			float        amount{ 0.0f };
			DamageKind   kind{ DamageKind::Physical };
			HUD::IconId  icon{ HUD::IconId::None };
			bool         isCrit{ false };
			bool         isPlayerTarget{ false };
			bool         playerDealt{ false };
			bool         killed{ false };
			bool         fromExternalApi{ false };
			bool         screenSpaceDemo{ false };
		};

		struct RecentHitRecord
		{
			std::int64_t timeMs{ 0 };
			RE::FormID   targetId{ 0 };
			RE::FormID   attackerId{ 0 };
			RE::FormID   sourceId{ 0 };
			std::uint8_t flags{ 0 };
		};

		struct CachedLosEntry
		{
			bool          hasLos{ true };
			std::uint64_t tick{ 0 };
		};

		bool QueueLine(LootNotification a_line, const char* a_source, const char* a_dropped = nullptr);  // under pendingMutex_
		void OnHealthDamageInternal(RE::Actor* a_target, RE::Actor* a_attacker, float a_damage);
		DamageKind ClassifyDamage(RE::FormID a_targetId, RE::FormID a_attackerId, bool a_playerTarget, HUD::IconId& a_outIcon, bool& a_outCrit);

		bool installed_{ false };

		// Queue written from game combat threads / read on main loop
		mutable std::mutex             pendingMutex_;
		std::vector<PendingDamageEvent> pendingDamages_;
		std::vector<LootNotification>  pendingLoots_;
		std::deque<FeedLine>           feedLog_;
		std::array<RecentHitRecord, 16> recentHits_{};
		std::vector<std::pair<std::int64_t, std::string>> recentGains_;  // (when, name): see PushGameMessage
		std::size_t                    recentHitCursor_{ 0 };

		// Active render-readable snapshots (copied minimally only on Read)
		mutable std::mutex               stateMutex_;
		std::vector<WorldActorInfo>      worldActors_;
		std::vector<CompanionInfo>       companions_;
		std::optional<WorldActorInfo>    activeBoss_;
		std::chrono::steady_clock::time_point bossSince_{};  // when it became that one (game thread)
		RE::FormID                            lookedAt_{ 0 };  // the boss in the middle of the view, and since when
		std::chrono::steady_clock::time_point lookedSince_{};
		std::vector<FloatingDamagePopup> popups_;
		std::vector<LootNotification>    notifications_;
		HitMarkerState                   hitMarker_{};

		// Main-thread tracking state
		std::unordered_map<RE::FormID, CachedLosEntry> losCache_;
		std::unordered_map<RE::FormID, float>          lastHpMap_;
		std::uint64_t                                  tickCounter_{ 0 };
		std::uint32_t                                  rngSeed_{ 0x9E3779B9u };

		// Optional external SDK pinned boss override (guarded by pendingMutex_)
		RE::FormID        pinnedBossFormId_{ 0 };
		std::string       pinnedBossLabel_;
		std::atomic<bool> hasBossFast_{ false };
		std::atomic<bool> hasCompanionsFast_{ false };
	};
}
