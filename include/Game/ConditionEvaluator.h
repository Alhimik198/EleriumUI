#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	struct HudTelemetrySnapshot;

	struct ConditionEvalResult
	{
		bool          passed{ true };
		std::uint32_t clausePassMask{ 0 };
		std::uint32_t clauseCount{ 0 };
	};

	class ConditionEvaluator
	{
	public:
		static ConditionEvaluator* GetSingleton();

		void         InvalidateCaches();
		RE::TESForm* ResolveFormCached(std::string_view a_spec);

		ConditionEvalResult EvaluateGroup(
			RE::PlayerCharacter*        a_player,
			const HUD::ConditionGroup&  a_group,
			const HudTelemetrySnapshot& a_snap,
			bool                        a_hasBoss,
			bool                        a_hasCompanions);

	private:
		ConditionEvaluator() = default;

		bool EvaluateClause(
			RE::PlayerCharacter*        a_player,
			const HUD::ConditionClause& a_clause,
			const HudTelemetrySnapshot& a_snap,
			bool                        a_hasBoss,
			bool                        a_hasCompanions);

		std::mutex                                    cacheMutex_;
		std::unordered_map<std::string, RE::TESForm*> formCache_;
	};
}
