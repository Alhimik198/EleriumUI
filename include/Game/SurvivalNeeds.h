#pragma once

// How long until the next stage of a survival need (hunger, fatigue...). The needs' effects are
// "constant" to the game (an ability per stage), so the effects list could only say "constant".
// A need is described in Data/SKSE/Plugins/EleriumUI/survival_needs.json by the mod's globals:
//   value / max / rate (per game hour) / the stage thresholds, and the effects that show its stages.
// Survival Mode (Creation Club) is filled in: its hunger stages and its exhaustion, read from the
// plugin's own globals. Other mods (whose needs live in scripts, not globals) can be added there.

namespace Elerium::Game
{
	class SurvivalNeeds
	{
	public:
		static SurvivalNeeds* GetSingleton();

		// for an effect (its plugin and local id): "next stage in ~2 h 10 min (game)" or empty
		std::string TimerText(std::string_view a_plugin, RE::FormID a_localId, bool a_short = false);
		bool        Tracks(std::string_view a_plugin, RE::FormID a_localId);

	private:
		SurvivalNeeds() = default;
		struct Need
		{
			std::string                       name;
			std::string                       valueId, maxId, rateId;
			std::vector<std::string>          stageIds;   // global editor ids, or numbers
			std::unordered_set<std::string>   effects;    // "plugin|0xLOCAL" lower case
			RE::TESGlobal*                    value{ nullptr };
			RE::TESGlobal*                    max{ nullptr };
			RE::TESGlobal*                    rate{ nullptr };
			std::vector<std::pair<RE::TESGlobal*, float>> stages;
			bool                              resolved{ false };
		};
		void        Load();
		const Need* Find(std::string_view a_plugin, RE::FormID a_localId);
		std::mutex        mtx_;
		bool              loaded_{ false };
		std::vector<Need> needs_;
	};
}
