#include "Game/DataBindingProvider.h"
#include "Game/GameTelemetry.h"
#include "Utils/FormUtils.h"
#include "Utils/SafeStage.h"
#include "UI/Localization.h"

namespace Elerium::Game
{
	namespace
	{
		const ActorValueCatalogEntry kAvCatalog[] = {
			{ static_cast<std::uint32_t>(RE::ActorValue::kDamageResist), UI::TrP("Armor Rating (DamageResist)", "Рейтинг брони (DamageResist)"), UI::TrP("Defense", "Защита"), 0.0f, 600.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kResistMagic), UI::TrP("Magic Resistance %", "Сопротивление магии %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kResistFire), UI::TrP("Fire Resistance %", "Сопротивление огню %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kResistFrost), UI::TrP("Frost Resistance %", "Сопротивление холоду %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kResistShock), UI::TrP("Shock Resistance %", "Сопротивление электричеству %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kPoisonResist), UI::TrP("Poison Resistance %", "Сопротивление ядам %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kResistDisease), UI::TrP("Disease Resistance %", "Сопротивление болезням %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kAbsorbChance), UI::TrP("Spell Absorption %", "Поглощение заклинаний %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kReflectDamage), UI::TrP("Reflect Damage %", "Отражение урона %"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kWardPower), UI::TrP("Ward Power", "Сила оберега"), UI::TrP("Defense", "Защита"), 0.0f, 100.0f },

			{ static_cast<std::uint32_t>(RE::ActorValue::kAttackDamageMult), UI::TrP("Attack Damage Multiplier", "Множитель урона атаки"), UI::TrP("Combat", "Бой"), 0.0f, 3.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kWeaponSpeedMult), UI::TrP("Weapon Speed Multiplier", "Множитель скорости оружия"), UI::TrP("Combat", "Бой"), 0.0f, 2.5f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kLeftWeaponSpeedMultiply), UI::TrP("Left Weapon Speed Mult", "Множитель скорости левого оружия"), UI::TrP("Combat", "Бой"), 0.0f, 2.5f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kCriticalChance), UI::TrP("Critical Chance %", "Шанс крита %"), UI::TrP("Combat", "Бой"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kMeleeDamage), UI::TrP("Melee Damage Bonus", "Бонус урона в ближнем бою"), UI::TrP("Combat", "Бой"), 0.0f, 200.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kUnarmedDamage), UI::TrP("Unarmed Damage", "Урон без оружия"), UI::TrP("Combat", "Бой"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kBowSpeedBonus), UI::TrP("Bow Draw Speed Bonus", "Бонус скорости натяжения лука"), UI::TrP("Combat", "Бой"), 0.0f, 2.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kSpeedMult), UI::TrP("Movement Speed %", "Скорость передвижения %"), UI::TrP("Utility", "Прочее"), 0.0f, 200.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kShoutRecoveryMult), UI::TrP("Shout Recovery Mult", "Множитель восстановления крика"), UI::TrP("Utility", "Прочее"), 0.0f, 2.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kDragonSouls), UI::TrP("Dragon Souls", "Души драконов"), UI::TrP("Utility", "Прочее"), 0.0f, 25.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kInventoryWeight), UI::TrP("Inventory Weight", "Вес инвентаря"), UI::TrP("Utility", "Прочее"), 0.0f, 400.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kRightItemCharge), UI::TrP("Right Weapon Charge", "Заряд правого оружия"), UI::TrP("Gear", "Снаряжение"), 0.0f, 3000.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kLeftItemCharge), UI::TrP("Left Weapon Charge", "Заряд левого оружия"), UI::TrP("Gear", "Снаряжение"), 0.0f, 3000.0f },

			{ static_cast<std::uint32_t>(RE::ActorValue::kHealRate), UI::TrP("Health Regen Rate", "Восстановление здоровья"), UI::TrP("Regen", "Восстановление"), 0.0f, 10.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kMagickaRate), UI::TrP("Magicka Regen Rate", "Восстановление магии"), UI::TrP("Regen", "Восстановление"), 0.0f, 10.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kStaminaRate), UI::TrP("Stamina Regen Rate", "Восстановление запаса сил"), UI::TrP("Regen", "Восстановление"), 0.0f, 15.0f },

			{ static_cast<std::uint32_t>(RE::ActorValue::kOneHanded), UI::TrP("Skill: One-Handed", "Навык: одноручное"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kTwoHanded), UI::TrP("Skill: Two-Handed", "Навык: двуручное"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kArchery), UI::TrP("Skill: Archery", "Навык: стрельба"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kBlock), UI::TrP("Skill: Block", "Навык: защита"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kSmithing), UI::TrP("Skill: Smithing", "Навык: кузнечное дело"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kHeavyArmor), UI::TrP("Skill: Heavy Armor", "Навык: тяжёлая броня"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kLightArmor), UI::TrP("Skill: Light Armor", "Навык: лёгкая броня"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kSneak), UI::TrP("Skill: Sneak", "Навык: скрытность"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kDestruction), UI::TrP("Skill: Destruction", "Навык: разрушение"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kRestoration), UI::TrP("Skill: Restoration", "Навык: восстановление"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kAlteration), UI::TrP("Skill: Alteration", "Навык: изменение"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kConjuration), UI::TrP("Skill: Conjuration", "Навык: колдовство"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kIllusion), UI::TrP("Skill: Illusion", "Навык: иллюзия"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kEnchanting), UI::TrP("Skill: Enchanting", "Навык: зачарование"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kAlchemy), UI::TrP("Skill: Alchemy", "Навык: алхимия"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kSpeech), UI::TrP("Skill: Speech", "Навык: красноречие"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kLockpicking), UI::TrP("Skill: Lockpicking", "Навык: взлом"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kPickpocket), UI::TrP("Skill: Pickpocket", "Навык: карманные кражи"), UI::TrP("Skills", "Навыки"), 15.0f, 100.0f },

			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable01), UI::TrP("Custom Variable01 (Mod AV)", "Переменная Variable01 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable02), UI::TrP("Custom Variable02 (Mod AV)", "Переменная Variable02 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable03), UI::TrP("Custom Variable03 (Mod AV)", "Переменная Variable03 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable04), UI::TrP("Custom Variable04 (Mod AV)", "Переменная Variable04 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable05), UI::TrP("Custom Variable05 (Mod AV)", "Переменная Variable05 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable06), UI::TrP("Custom Variable06 (Mod AV)", "Переменная Variable06 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable07), UI::TrP("Custom Variable07 (Mod AV)", "Переменная Variable07 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable08), UI::TrP("Custom Variable08 (Mod AV)", "Переменная Variable08 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable09), UI::TrP("Custom Variable09 (Mod AV)", "Переменная Variable09 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f },
			{ static_cast<std::uint32_t>(RE::ActorValue::kVariable10), UI::TrP("Custom Variable10 (Mod AV)", "Переменная Variable10 (модовая AV)"), UI::TrP("ModVars", "Переменные модов"), 0.0f, 100.0f }
		};
	}

	RE::TESForm* DataBindingProvider::LookupFormBySpec(std::string_view a_spec)
	{
		const std::string clean = FormUtils::Trim(a_spec);
		if (clean.empty()) return nullptr;

		const auto pipe = clean.find('|');
		if (pipe != std::string::npos) {
			const std::string modName = FormUtils::Trim(std::string_view(clean).substr(0, pipe));
			std::string       idStr = FormUtils::Trim(std::string_view(clean).substr(pipe + 1));
			if (idStr.starts_with("0x") || idStr.starts_with("0X")) idStr.erase(0, 2);
			try {
				const auto rawId = static_cast<RE::FormID>(std::stoul(idStr, nullptr, 16));
				if (auto* dh = RE::TESDataHandler::GetSingleton(); dh) {
					return dh->LookupForm(rawId, modName);
				}
			} catch (...) {}
			return nullptr;
		}
		if (clean.starts_with("0x") || clean.starts_with("0X")) {
			try {
				const auto rawId = static_cast<RE::FormID>(std::stoul(clean.substr(2), nullptr, 16));
				return RE::TESForm::LookupByID(rawId);
			} catch (...) {}
		}
		return RE::TESForm::LookupByEditorID(clean);
	}

	DataBindingProvider* DataBindingProvider::GetSingleton()
	{
		static DataBindingProvider instance;
		return &instance;
	}

	std::span<const ActorValueCatalogEntry> DataBindingProvider::GetActorValueCatalog() noexcept
	{
		return kAvCatalog;
	}

	std::vector<HUD::ValueStage> DataBindingProvider::GetDefaultStagesForSurvival(HUD::SurvivalPreset a_preset)
	{
		switch (a_preset) {
		case HUD::SurvivalPreset::CC_Hunger:
		case HUD::SurvivalPreset::SunHelm_Hunger:
			return {
				{ 0.00f, "Well Fed", { 0.30f, 0.88f, 0.48f, 1.0f } },
				{ 0.25f, "Peckish",  { 0.72f, 0.90f, 0.34f, 1.0f } },
				{ 0.50f, "Hungry",   { 0.98f, 0.76f, 0.24f, 1.0f } },
				{ 0.75f, "Famished", { 0.96f, 0.42f, 0.20f, 1.0f } },
				{ 0.90f, "Starving", { 0.94f, 0.20f, 0.24f, 1.0f } }
			};
		case HUD::SurvivalPreset::CC_Cold:
		case HUD::SurvivalPreset::SunHelm_Cold:
		case HUD::SurvivalPreset::Frostfall_Exposure:
			return {
				{ 0.00f, "Warm",     { 0.98f, 0.72f, 0.26f, 1.0f } },
				{ 0.22f, "Chilly",   { 0.54f, 0.86f, 0.98f, 1.0f } },
				{ 0.50f, "Cold",     { 0.28f, 0.68f, 0.96f, 1.0f } },
				{ 0.78f, "Freezing", { 0.16f, 0.42f, 0.88f, 1.0f } },
				{ 0.92f, "Numb",     { 0.56f, 0.44f, 0.96f, 1.0f } }
			};
		case HUD::SurvivalPreset::CC_Exhaustion:
		case HUD::SurvivalPreset::SunHelm_Fatigue:
			return {
				{ 0.00f, "Rested",    { 0.32f, 0.84f, 0.72f, 1.0f } },
				{ 0.35f, "Drained",   { 0.96f, 0.78f, 0.26f, 1.0f } },
				{ 0.65f, "Tired",     { 0.96f, 0.48f, 0.22f, 1.0f } },
				{ 0.85f, "Exhausted", { 0.92f, 0.22f, 0.28f, 1.0f } }
			};
		case HUD::SurvivalPreset::SunHelm_Thirst:
			return {
				{ 0.00f, "Quenched",    { 0.30f, 0.86f, 0.98f, 1.0f } },
				{ 0.35f, "Parched",     { 0.98f, 0.76f, 0.24f, 1.0f } },
				{ 0.70f, "Dehydrated",  { 0.94f, 0.24f, 0.26f, 1.0f } }
			};
		case HUD::SurvivalPreset::WarmthRating:
			return {
				{ 0.00f, "Exposed",     { 0.48f, 0.72f, 0.96f, 1.0f } },
				{ 0.35f, "Insulated",   { 0.98f, 0.78f, 0.30f, 1.0f } },
				{ 0.70f, "Cozy",        { 1.00f, 0.52f, 0.18f, 1.0f } }
			};
		default:
			return {};
		}
	}

	void DataBindingProvider::BuildGlobalCatalogOnMainThread()
	{
		std::vector<GlobalCatalogEntry> catalog;
		Utils::SafeStage("DataBinding.BuildGlobals", 0, [&]() {
			auto* dh = RE::TESDataHandler::GetSingleton();
			if (!dh) return;
			const auto& arr = dh->GetFormArray<RE::TESGlobal>();
			catalog.reserve(arr.size());
			for (RE::TESGlobal* glob : arr) {
				if (!glob) continue;
				const char* rawEdid = glob->GetFormEditorID();
				std::string edid = rawEdid ? rawEdid : "";
				const auto* file = glob->GetFile(0);
				std::string plugin = file ? std::string(file->GetFilename()) : "";
				if (edid.empty() && plugin.empty()) continue;
				if (edid.empty()) {
					edid = std::format("{}|0x{:06X}", plugin, glob->GetLocalFormID());
				}
				catalog.push_back({ glob->GetFormID(), std::move(plugin), std::move(edid), glob });
			}
			std::ranges::sort(catalog, [](const GlobalCatalogEntry& a, const GlobalCatalogEntry& b) {
				return FormUtils::ToLower(a.edid) < FormUtils::ToLower(b.edid);
			});
		});
		{
			std::scoped_lock lk(cacheMutex_);
			globalCatalog_ = std::move(catalog);
			globalCache_.clear();
			itemCache_.clear();
		}
		logger::info("[DataBindingProvider] Indexed {} TESGlobal forms.", globalCatalog_.size());
	}

	void DataBindingProvider::InvalidateRuntimeCaches()
	{
		std::scoped_lock lk(cacheMutex_);
		globalCache_.clear();
		itemCache_.clear();
	}

	RE::TESGlobal* DataBindingProvider::ResolveGlobalCached(std::string_view a_spec)
	{
		const std::string key = FormUtils::ToLower(FormUtils::Trim(a_spec));
		if (key.empty()) return nullptr;

		std::scoped_lock lk(cacheMutex_);
		if (const auto it = globalCache_.find(key); it != globalCache_.end()) {
			return it->second;
		}
		RE::TESForm*   f = LookupFormBySpec(a_spec);
		RE::TESGlobal* glob = f ? f->As<RE::TESGlobal>() : nullptr;
		globalCache_.emplace(key, glob);
		return glob;
	}

	RE::TESBoundObject* DataBindingProvider::ResolveItemCached(std::string_view a_spec)
	{
		const std::string key = FormUtils::ToLower(FormUtils::Trim(a_spec));
		if (key.empty()) return nullptr;

		std::scoped_lock lk(cacheMutex_);
		if (const auto it = itemCache_.find(key); it != itemCache_.end()) {
			return it->second;
		}
		RE::TESForm*        f = LookupFormBySpec(a_spec);
		RE::TESBoundObject* obj = f ? f->As<RE::TESBoundObject>() : nullptr;
		itemCache_.emplace(key, obj);
		return obj;
	}

	void DataBindingProvider::ApplyStages(const HUD::DataSourceBinding& a_bind, ResolvedBindingValue& a_val)
	{
		const auto applyList = [&](const std::vector<HUD::ValueStage>& list) {
			const HUD::ValueStage* matched = nullptr;
			for (const auto& st : list) {
				if (a_val.pct >= st.minPct - 0.001f) {
					if (!matched || st.minPct >= matched->minPct) {
						matched = &st;
					}
				}
			}
			if (matched) {
				a_val.stageLabel = matched->label;
				a_val.stageColor = matched->color;
				a_val.hasStageColor = true;
			}
		};

		if (!a_bind.stages.empty()) {
			applyList(a_bind.stages);
		} else if (a_bind.sourceKind == HUD::DataSourceKind::SurvivalPreset) {
			applyList(GetDefaultStagesForSurvival(a_bind.survivalPreset));
		}
	}

	ResolvedBindingValue DataBindingProvider::EvaluateSurvival(
		RE::PlayerCharacter*        a_player,
		const HUD::DataSourceBinding& a_bind)
	{
		ResolvedBindingValue res{};
		// the widget's max is the user's only when changed from the default (100): otherwise the
		// mod's own maximum (a global when it has one) - Survival Mode's needs go to 1000 / 960
		const bool userMax = a_bind.maxVal > 1.0f && std::abs(a_bind.maxVal - 100.0f) > 0.001f;
		auto tryGlobals = [&](std::initializer_list<const char*> edids, float defMax, const char* a_maxEdid = nullptr) -> bool {
			for (const char* edid : edids) {
				if (const auto* g = ResolveGlobalCached(edid); g) {
					res.cur = g->value;
					res.minV = 0.0f;
					float autoMax = defMax;
					if (a_maxEdid) {
						if (const auto* mg = ResolveGlobalCached(a_maxEdid); mg && mg->value > 1.0f) autoMax = mg->value;
					}
					res.maxV = userMax ? a_bind.maxVal : autoMax;
					res.valid = true;
					return true;
				}
			}
			return false;
		};

		switch (a_bind.survivalPreset) {
		case HUD::SurvivalPreset::CC_Hunger:
			tryGlobals({ "Survival_HungerNeedValue" }, 1000.0f, "Survival_HungerNeedMaxValue");
			break;
		case HUD::SurvivalPreset::CC_Cold:
			tryGlobals({ "Survival_ColdNeedValue" }, 1000.0f, "Survival_ColdNeedMaxValue");
			break;
		case HUD::SurvivalPreset::CC_Exhaustion:
			tryGlobals({ "Survival_ExhaustionNeedValue" }, 960.0f, "Survival_ExhaustionNeedMaxValue");
			break;
		case HUD::SurvivalPreset::SunHelm_Hunger:
			// without SunHelm, Survival Mode's need (its own scale, up to 1000) rather than nothing
			if (!tryGlobals({ "_SH_HungerValue", "_SunHelmHungerNeedValue" }, 100.0f)) tryGlobals({ "Survival_HungerNeedValue" }, 1000.0f, "Survival_HungerNeedMaxValue");
			break;
		case HUD::SurvivalPreset::SunHelm_Thirst:
			tryGlobals({ "_SH_ThirstValue", "_SunHelmThirstNeedValue" }, 100.0f);
			break;
		case HUD::SurvivalPreset::SunHelm_Fatigue:
			if (!tryGlobals({ "_SH_FatigueValue" }, 100.0f)) tryGlobals({ "Survival_ExhaustionNeedValue" }, 960.0f, "Survival_ExhaustionNeedMaxValue");
			break;
		case HUD::SurvivalPreset::SunHelm_Cold:
			if (!tryGlobals({ "_SH_ColdValue" }, 100.0f)) tryGlobals({ "Survival_ColdNeedValue" }, 1000.0f, "Survival_ColdNeedMaxValue");
			break;
		case HUD::SurvivalPreset::Frostfall_Exposure:
			// Frostfall 3: _Frost_AttributeExposure (0..120); the older name as a fallback
			if (!tryGlobals({ "_Frost_AttributeExposure" }, 120.0f)) tryGlobals({ "_Frost_Exposure" }, 100.0f);
			break;
		case HUD::SurvivalPreset::Frostfall_Wetness:
			tryGlobals({ "_Frost_AttributeWetness", "_Frost_Wetness" }, 750.0f);
			break;
		case HUD::SurvivalPreset::WarmthRating:
			if (a_player) {
				res.cur = std::max(0.0f, a_player->GetWarmthRating());
				res.minV = 0.0f;
				res.maxV = userMax ? a_bind.maxVal : 200.0f;
				res.valid = true;
			}
			break;
		}
		const float range = std::max(0.001f, res.maxV - res.minV);
		res.pct = std::clamp((res.cur - res.minV) / range, 0.0f, 1.0f);
		return res;
	}

	ResolvedBindingValue DataBindingProvider::EvaluateComputedStat(
		RE::PlayerCharacter*        a_player,
		HUD::ComputedStatKind       a_stat,
		const HudTelemetrySnapshot& a_baseSnap,
		float                       a_minOverride,
		float                       a_maxOverride)
	{
		ResolvedBindingValue res{};
		res.minV = a_minOverride;
		res.maxV = a_maxOverride;
		const auto* av = a_player ? a_player->AsActorValueOwner() : nullptr;

		switch (a_stat) {
		case HUD::ComputedStatKind::EncumbrancePct:
			res.cur = a_baseSnap.carryCur;
			res.minV = 0.0f;
			res.maxV = std::max(1.0f, a_baseSnap.carryMax);
			res.valid = true;
			break;
		case HUD::ComputedStatKind::RightChargePct:
			res.cur = a_baseSnap.rightHand.chargeCur;
			res.minV = 0.0f;
			res.maxV = std::max(1.0f, a_baseSnap.rightHand.chargeMax);
			res.valid = a_baseSnap.rightHand.isEnchanted;
			break;
		case HUD::ComputedStatKind::LeftChargePct:
			res.cur = a_baseSnap.leftHand.chargeCur;
			res.minV = 0.0f;
			res.maxV = std::max(1.0f, a_baseSnap.leftHand.chargeMax);
			res.valid = a_baseSnap.leftHand.isEnchanted;
			break;
		case HUD::ComputedStatKind::ArmorRating:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kDamageResist) : a_baseSnap.armorRating;
			res.minV = 0.0f;
			res.maxV = (a_maxOverride > 1.0f) ? a_maxOverride : 600.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::WarmthRating:
			res.cur = a_player ? a_player->GetWarmthRating() : a_baseSnap.warmthRating;
			res.minV = 0.0f;
			res.maxV = (a_maxOverride > 1.0f) ? a_maxOverride : 200.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::DragonSouls:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kDragonSouls) : static_cast<float>(a_baseSnap.dragonSouls);
			res.minV = 0.0f;
			res.maxV = (a_maxOverride > 1.0f) ? a_maxOverride : 20.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::GoldCount:
			res.cur = static_cast<float>(a_baseSnap.goldAmount);
			res.minV = 0.0f;
			res.maxV = (a_maxOverride > 1.0f) ? a_maxOverride : 10000.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::AmmoCount:
			res.cur = static_cast<float>(a_baseSnap.ammoSlot.ammoCount);
			res.minV = 0.0f;
			res.maxV = (a_maxOverride > 1.0f) ? a_maxOverride : 100.0f;
			res.valid = a_baseSnap.ammoSlot.valid;
			break;
		case HUD::ComputedStatKind::XpPct:
			res.cur = a_baseSnap.xpCur;
			res.minV = 0.0f;
			res.maxV = std::max(1.0f, a_baseSnap.xpMax);
			res.valid = true;
			break;
		case HUD::ComputedStatKind::OxygenPct:
			res.cur = a_baseSnap.oxygenPct * 100.0f;
			res.minV = 0.0f;
			res.maxV = 100.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::ActiveBuffCount:
			res.cur = static_cast<float>(a_baseSnap.activeEffects.size());
			res.minV = 0.0f;
			res.maxV = 16.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::SpeedMult:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kSpeedMult) : 100.0f;
			res.minV = 0.0f;
			res.maxV = (a_maxOverride > 1.0f) ? a_maxOverride : 200.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::CritChance:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kCriticalChance) : 0.0f;
			res.minV = 0.0f;
			res.maxV = 100.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::MagicResist:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kResistMagic) : 0.0f;
			res.minV = 0.0f;
			res.maxV = 100.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::FireResist:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kResistFire) : 0.0f;
			res.minV = 0.0f;
			res.maxV = 100.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::FrostResist:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kResistFrost) : 0.0f;
			res.minV = 0.0f;
			res.maxV = 100.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::ShockResist:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kResistShock) : 0.0f;
			res.minV = 0.0f;
			res.maxV = 100.0f;
			res.valid = true;
			break;
		case HUD::ComputedStatKind::PoisonResist:
			res.cur = av ? av->GetActorValue(RE::ActorValue::kPoisonResist) : 0.0f;
			res.minV = 0.0f;
			res.maxV = 100.0f;
			res.valid = true;
			break;
		}
		const float range = std::max(0.001f, res.maxV - res.minV);
		res.pct = std::clamp((res.cur - res.minV) / range, 0.0f, 1.0f);
		return res;
	}

	ResolvedBindingValue DataBindingProvider::EvaluateBinding(
		RE::PlayerCharacter*        a_player,
		const HUD::DataSourceBinding& a_bind,
		const HudTelemetrySnapshot& a_baseSnap)
	{
		ResolvedBindingValue res{};
		res.minV = a_bind.minVal;
		res.maxV = a_bind.maxVal;

		if (!a_player) return res;

		switch (a_bind.sourceKind) {
		case HUD::DataSourceKind::TESGlobal:
			if (const auto* g = ResolveGlobalCached(a_bind.globalEdid); g) {
				res.cur = g->value;
				res.valid = true;
			}
			break;

		case HUD::DataSourceKind::ActorValue:
			if (a_bind.actorValueId < static_cast<std::uint32_t>(RE::ActorValue::kTotal)) {
				if (const auto* av = a_player->AsActorValueOwner(); av) {
					res.cur = av->GetActorValue(static_cast<RE::ActorValue>(a_bind.actorValueId));
					res.valid = true;
				}
			}
			break;

		case HUD::DataSourceKind::ActorValuePctOfMax:
			if (a_bind.actorValueId < static_cast<std::uint32_t>(RE::ActorValue::kTotal)) {
				const auto avEnum = static_cast<RE::ActorValue>(a_bind.actorValueId);
				if (const auto* av = a_player->AsActorValueOwner(); av) {
					res.cur = av->GetActorValue(avEnum);
					res.minV = 0.0f;
					res.maxV = std::max(1.0f, a_player->GetActorValueMax(avEnum));
					res.valid = true;
				}
			}
			break;

		case HUD::DataSourceKind::SurvivalPreset:
			res = EvaluateSurvival(a_player, a_bind);
			break;

		case HUD::DataSourceKind::ComputedStat:
			res = EvaluateComputedStat(a_player, a_bind.computedStat, a_baseSnap, a_bind.minVal, a_bind.maxVal);
			break;

		case HUD::DataSourceKind::InventoryItemCount:
			if (auto* item = ResolveItemCached(a_bind.itemFormSpec); item) {
				res.cur = static_cast<float>(std::max(0, a_player->GetItemCount(item)));
				res.valid = true;
			}
			break;
		}

		if (a_bind.sourceKind != HUD::DataSourceKind::SurvivalPreset &&
			a_bind.sourceKind != HUD::DataSourceKind::ComputedStat) {
			const float range = std::max(0.001f, res.maxV - res.minV);
			res.pct = std::clamp((res.cur - res.minV) / range, 0.0f, 1.0f);
		}
		if (a_bind.invertFill) {
			res.pct = 1.0f - res.pct;
		}
		ApplyStages(a_bind, res);
		return res;
	}

	void DataBindingProvider::FormatBindingText(
		const HUD::DataSourceBinding& a_bind,
		const HUD::WidgetStyle&       a_style,
		const ResolvedBindingValue&   a_val,
		char*                         a_outBuf,
		std::size_t                   a_bufCap)
	{
		if (!a_outBuf || a_bufCap == 0) return;
		a_outBuf[0] = '\0';

		HUD::ValueFormat fmt = a_bind.valueFormat;
		if (fmt == HUD::ValueFormat::Auto) {
			if (!a_val.stageLabel.empty()) {
				fmt = a_style.showPercent ? HUD::ValueFormat::StageAndPercent : HUD::ValueFormat::StageName;
			} else if (a_style.showValueNumbers && a_style.showPercent) {
				fmt = HUD::ValueFormat::CurrentSlashMax;
			} else if (a_style.showPercent) {
				fmt = HUD::ValueFormat::Percent;
			} else if (a_style.showValueNumbers) {
				fmt = HUD::ValueFormat::CurrentOnly;
			} else {
				return;
			}
		}

		switch (fmt) {
		case HUD::ValueFormat::CurrentSlashMax:
			std::snprintf(a_outBuf, a_bufCap, "%.0f/%.0f", a_val.cur, a_val.maxV);
			break;
		case HUD::ValueFormat::CurrentOnly:
			std::snprintf(a_outBuf, a_bufCap, std::abs(a_val.cur - std::round(a_val.cur)) < 0.05f ? "%.0f" : "%.1f", a_val.cur);
			break;
		case HUD::ValueFormat::Percent:
			std::snprintf(a_outBuf, a_bufCap, "%.0f%%", a_val.pct * 100.0f);
			break;
		case HUD::ValueFormat::StageName:
			std::snprintf(a_outBuf, a_bufCap, "%s", a_val.stageLabel.empty() ? "-" : HUD::WidgetLabel(a_val.stageLabel));
			break;
		case HUD::ValueFormat::StageAndPercent:
			if (!a_val.stageLabel.empty()) {
				std::snprintf(a_outBuf, a_bufCap, "%s (%.0f%%)", HUD::WidgetLabel(a_val.stageLabel), a_val.pct * 100.0f);
			} else {
				std::snprintf(a_outBuf, a_bufCap, "%.0f%%", a_val.pct * 100.0f);
			}
			break;
		case HUD::ValueFormat::StageAndValue:
			if (!a_val.stageLabel.empty()) {
				std::snprintf(a_outBuf, a_bufCap, "%s (%.0f)", HUD::WidgetLabel(a_val.stageLabel), a_val.cur);
			} else {
				std::snprintf(a_outBuf, a_bufCap, "%.0f", a_val.cur);
			}
			break;
		default:
			break;
		}
	}
}
