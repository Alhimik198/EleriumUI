#pragma once

#include "Game/ConditionEvaluator.h"
#include "Game/DataBindingProvider.h"
#include "HUD/HudTypes.h"
#include "HUD/IconRenderer.h"

namespace Elerium::Game
{
	struct ActiveEffectInfo
	{
		std::string name;
		float       remainingSec{ 0.0f };
		float       totalSec{ 0.0f };
		float       magnitude{ 0.0f };
		bool        isDetrimental{ false };
		HUD::IconId icon{ HUD::IconId::BuffUp };
		std::string timerText;  // a survival need: time to its next stage (no duration of its own)
	};

	struct EquippedSlotInfo
	{
		bool         valid{ false };
		std::string  name;
		RE::FormID   localFormId{ 0 };
		std::string  pluginName;
		HUD::IconId  icon{ HUD::IconId::None };
		std::string  sprite;  // the 3D icon's key (HUD::ItemCapture::Want); empty: there can be none
		std::string  categoryTag;

		bool         isWeapon{ false };
		bool         isSpell{ false };
		bool         isShield{ false };
		bool         isShout{ false };
		bool         isAmmo{ false };
		bool         isTwoHanded{ false };  // holds both hands (the engine reports it in each)

		float        damage{ 0.0f };
		float        armorRating{ 0.0f };
		float        magickaCost{ 0.0f };
		bool         isConcentration{ false };
		std::string  schoolName;

		bool         isEnchanted{ false };
		float        chargeCur{ 0.0f };
		float        chargeMax{ 100.0f };

		bool         isPoisoned{ false };
		std::string  poisonName;
		std::int32_t poisonCount{ 0 };

		std::int32_t ammoCount{ 0 };
		float        cooldownRem{ 0.0f };
		float        cooldownMax{ 1.0f };
	};

	struct HudTelemetrySnapshot
	{
		bool inGame{ false };
		bool hideForMenu{ true };
		bool interfaceHidden{ false };  // "tm": the game shows no interface, so nothing of ours either
		bool isInDialogue{ false };
		bool isPaused{ false };
		bool isInCombat{ false };
		bool isWeaponDrawn{ false };
		bool isSneaking{ false };
		bool isSwimming{ false };
		bool isUnderwater{ false };
		bool isSprinting{ false };
		bool isOnMount{ false };

		float hpCur{ 100.0f };
		float hpMax{ 100.0f };
		float mpCur{ 100.0f };
		float mpMax{ 100.0f };
		float spCur{ 100.0f };
		float spMax{ 100.0f };

		float shoutRem{ 0.0f };
		float shoutMax{ 1.0f };
		float oxygenPct{ 1.0f };

		float         headingDeg{ 0.0f };
		std::uint16_t playerLevel{ 1 };
		float         xpCur{ 0.0f };
		float         xpMax{ 100.0f };
		float         carryCur{ 0.0f };
		float         carryMax{ 300.0f };
		std::int32_t  goldAmount{ 0 };
		float         armorRating{ 0.0f };
		float         warmthRating{ 0.0f };
		std::int32_t  dragonSouls{ 0 };
		std::string   locationName;
		std::string   gameTimeStr;
		std::string   gameDateStr;

		EquippedSlotInfo leftHand{};
		EquippedSlotInfo rightHand{};
		EquippedSlotInfo shoutSlot{};
		EquippedSlotInfo ammoSlot{};

		// Legacy string fields retained for convenience
		std::string leftHandName;
		std::string rightHandName;
		std::string shoutName;

		float         stealthLevel{ 0.0f };

		bool          targetValid{ false };
		RE::FormID    targetFormId{ 0 };
		std::string   targetName;
		std::uint16_t targetLevel{ 0 };
		float         targetHpCur{ 0.0f };
		float         targetHpMax{ 100.0f };
		bool          targetHostile{ false };
		bool          targetIsBoss{ false };

		std::vector<ActiveEffectInfo>                       activeEffects;
		std::unordered_map<std::string, float>              customGlobals;
		std::unordered_map<std::string, ResolvedBindingValue> widgetBindings;
		std::unordered_map<std::string, ConditionEvalResult> widgetConditions;
	};

	class GameTelemetry final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		static GameTelemetry* GetSingleton();

		void InstallMenuSink();
		void CollectOnMainThread(const HUD::HudPreset& a_preset, bool a_editorOpen = false);

		const HudTelemetrySnapshot& GetLatestSnapshot() const noexcept
		{
			return buffers_[frontIdx_.load(std::memory_order_acquire)];
		}

		// Legacy compatibility wrapper
		std::shared_ptr<const HudTelemetrySnapshot> GetSnapshot() const;

		RE::BSEventNotifyControl ProcessEvent(
			const RE::MenuOpenCloseEvent*              a_event,
			RE::BSTEventSource<RE::MenuOpenCloseEvent>* a_source) override;

	private:
		GameTelemetry() = default;

		EquippedSlotInfo InspectHandSlot(RE::PlayerCharacter* a_player, bool a_left);
		EquippedSlotInfo InspectShoutSlot(RE::PlayerCharacter* a_player, float a_rem, float a_max);
		EquippedSlotInfo InspectAmmoSlot(RE::PlayerCharacter* a_player);

		HudTelemetrySnapshot                                buffers_[2]{};
		std::atomic<int>                                    frontIdx_{ 0 };
		std::atomic<std::uint32_t>                          openMenuBits_{ 0 };
		bool                                                menuSinkInstalled_{ false };

		float                                               peakShoutCooldown_{ 1.0f };
		std::uint64_t                                       tickCounter_{ 0 };

		// Slow-tick caches reused directly into back buffer
		std::vector<ActiveEffectInfo>                       cachedEffects_;
		std::string                                         cachedLocation_;
		std::string                                         cachedTime_;
		std::string                                         cachedDate_;
		std::int32_t                                        cachedGold_{ 0 };
		float                                               cachedCarryCur_{ 0.0f };
		float                                               cachedCarryMax_{ 300.0f };
		float                                               cachedArmor_{ 0.0f };
		float                                               cachedWarmth_{ 0.0f };
		std::int32_t                                        cachedDragonSouls_{ 0 };
		float                                               cachedXpCur_{ 0.0f };
		float                                               cachedXpMax_{ 100.0f };
		float                                               cachedStealthLevel_{ 0.0f };
		EquippedSlotInfo                                    cachedLeft_{};
		EquippedSlotInfo                                    cachedRight_{};
		EquippedSlotInfo                                    cachedShout_{};
		EquippedSlotInfo                                    cachedAmmo_{};
		std::unordered_map<std::string, ResolvedBindingValue> cachedBindings_;
		std::unordered_map<std::string, ConditionEvalResult> cachedConditions_;
	};
}
