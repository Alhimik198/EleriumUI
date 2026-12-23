#pragma once

namespace Elerium::Game
{
	struct HudTelemetrySnapshot;

	enum class CombatBuildSlot : std::uint8_t
	{
		Exploration = 0,
		Melee,
		Archer,
		Mage,
		Stealth,
		Beastform,
		Count
	};

	const char* CombatBuildSlotName(CombatBuildSlot a_slot);

	struct AutoProfileConfig
	{
		bool                                              enableCharacterBinding{ true };
		bool                                              enableBuildAutoSwitch{ false };
		float                                             debounceSeconds{ 1.0f };
		std::unordered_map<std::string, std::string>      characterPresets;
		std::array<std::string, static_cast<std::size_t>(CombatBuildSlot::Count)> buildPresets{};
	};

	class ProfileAutoSwitcher
	{
	public:
		static ProfileAutoSwitcher* GetSingleton();

		static std::filesystem::path GetConfigPath();

		void Load();
		void Save() const;

		AutoProfileConfig GetConfigCopy() const;
		void              SetConfig(const AutoProfileConfig& a_cfg);

		void OnPreLoadGame();
		void OnCharacterLoaded();
		void UpdateOnMainThread(float a_dt, const HudTelemetrySnapshot& a_snap, bool a_editorOpen);

		bool        BindCurrentPresetToCharacter(std::string& a_outMsg);
		bool        UnbindCurrentCharacter(std::string& a_outMsg);
		// the active preset goes on under another name (a ready-made one became the player's copy): this
		// character and the combat styles that load it follow. Another character keeps what it had.
		void        RenamePreset(const std::string& a_from, const std::string& a_to);
		std::string GetActiveCharacterName() const;
		CombatBuildSlot GetDetectedBuild() const noexcept { return detectedBuild_.load(std::memory_order_acquire); }

	private:
		ProfileAutoSwitcher() = default;

		static CombatBuildSlot DetectBuild(RE::PlayerCharacter* a_player, const HudTelemetrySnapshot& a_snap);

		mutable std::mutex mutex_;
		AutoProfileConfig  config_{};
		std::string        activeCharacterName_;
		bool               pendingCharacterApply_{ false };

		CombatBuildSlot                 candidateBuild_{ CombatBuildSlot::Exploration };
		float                           candidateStableSec_{ 0.0f };
		CombatBuildSlot                 appliedBuild_{ CombatBuildSlot::Count };
		std::atomic<CombatBuildSlot>    detectedBuild_{ CombatBuildSlot::Exploration };
	};
}
