#pragma once

namespace Elerium::Game
{
	struct ActiveEffectInfo
	{
		std::string name;
		float       remainingSec{ 0.0f };
		float       totalSec{ 0.0f };
		bool        isDetrimental{ false };
	};

	struct HudTelemetrySnapshot
	{
		bool inGame{ false };
		bool hideForMenu{ true };
		bool isInDialogue{ false };
		bool isPaused{ false };
		bool isInCombat{ false };
		bool isWeaponDrawn{ false };
		bool isSneaking{ false };
		bool isSwimming{ false };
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

		float         headingDeg{ 0.0f };
		std::uint16_t playerLevel{ 1 };
		float         carryCur{ 0.0f };
		float         carryMax{ 300.0f };
		std::int32_t  goldAmount{ 0 };
		std::string   locationName;
		std::string   gameTimeStr;
		std::string   gameDateStr;
		std::string   leftHandName;
		std::string   rightHandName;
		std::string   shoutName;

		float         stealthLevel{ 0.0f };

		bool          targetValid{ false };
		std::string   targetName;
		std::uint16_t targetLevel{ 0 };
		float         targetHpCur{ 0.0f };
		float         targetHpMax{ 100.0f };
		bool          targetHostile{ false };
		bool          targetIsBoss{ false };

		std::vector<ActiveEffectInfo>            activeEffects;
		std::unordered_map<std::string, float>   customGlobals;
	};

	class GameTelemetry
	{
	public:
		static GameTelemetry* GetSingleton();

		void CollectOnMainThread(const std::vector<std::string>& a_customGlobalEdids);
		std::shared_ptr<const HudTelemetrySnapshot> GetSnapshot() const;

	private:
		GameTelemetry() = default;

		mutable std::mutex                          mutex_;
		std::shared_ptr<const HudTelemetrySnapshot> snapshot_;
		float                                       peakShoutCooldown_{ 1.0f };
		std::uint64_t                               slowTickCounter_{ 0 };
		std::vector<ActiveEffectInfo>               cachedEffects_;
		std::string                                 cachedLocation_;
		std::string                                 cachedTime_;
		std::string                                 cachedDate_;
		std::int32_t                                cachedGold_{ 0 };
		float                                       cachedCarryCur_{ 0.0f };
		float                                       cachedCarryMax_{ 300.0f };
		std::string                                 cachedLeft_;
		std::string                                 cachedRight_;
		std::string                                 cachedShout_;
	};
}
