#pragma once

#include "UI/Localization.h"

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	struct HudTelemetrySnapshot;

	struct GlobalCatalogEntry
	{
		RE::FormID     formId{ 0 };
		std::string    plugin;
		std::string    edid;
		RE::TESGlobal* ptr{ nullptr };
	};

	struct ActorValueCatalogEntry
	{
		std::uint32_t id{ 0 };
		UI::TrPair    name{};      // name() / category(): in the UI language
		UI::TrPair    category{};
		float         defaultMin{ 0.0f };
		float         defaultMax{ 100.0f };
	};

	struct ResolvedBindingValue
	{
		float       cur{ 0.0f };
		float       minV{ 0.0f };
		float       maxV{ 100.0f };
		float       pct{ 0.0f };
		bool        valid{ false };
		std::string stageLabel;
		bool        hasStageColor{ false };
		ImVec4      stageColor{ 1.0f, 1.0f, 1.0f, 1.0f };
	};

	class DataBindingProvider
	{
	public:
		static DataBindingProvider* GetSingleton();

		void BuildGlobalCatalogOnMainThread();
		void InvalidateRuntimeCaches();

		const std::vector<GlobalCatalogEntry>&    GetGlobalCatalog() const noexcept { return globalCatalog_; }
		static std::span<const ActorValueCatalogEntry> GetActorValueCatalog() noexcept;
		static std::vector<HUD::ValueStage>       GetDefaultStagesForSurvival(HUD::SurvivalPreset a_preset);

		RE::TESGlobal*      ResolveGlobalCached(std::string_view a_spec);
		RE::TESBoundObject* ResolveItemCached(std::string_view a_spec);
		static RE::TESForm* LookupFormBySpec(std::string_view a_spec);

		ResolvedBindingValue EvaluateBinding(
			RE::PlayerCharacter*        a_player,
			const HUD::DataSourceBinding& a_bind,
			const HudTelemetrySnapshot& a_baseSnap);

		static void FormatBindingText(
			const HUD::DataSourceBinding& a_bind,
			const HUD::WidgetStyle&       a_style,
			const ResolvedBindingValue&   a_val,
			char*                         a_outBuf,
			std::size_t                   a_bufCap);

	private:
		DataBindingProvider() = default;

		ResolvedBindingValue EvaluateSurvival(
			RE::PlayerCharacter*        a_player,
			const HUD::DataSourceBinding& a_bind);

		static ResolvedBindingValue EvaluateComputedStat(
			RE::PlayerCharacter*        a_player,
			HUD::ComputedStatKind       a_stat,
			const HudTelemetrySnapshot& a_baseSnap,
			float                       a_minOverride,
			float                       a_maxOverride);

		static void ApplyStages(
			const HUD::DataSourceBinding& a_bind,
			ResolvedBindingValue&         a_val);

		std::vector<GlobalCatalogEntry>                  globalCatalog_;
		std::unordered_map<std::string, RE::TESGlobal*>      globalCache_;
		std::unordered_map<std::string, RE::TESBoundObject*> itemCache_;
		std::mutex                                       cacheMutex_;
	};
}
