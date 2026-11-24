#include "HUD/HudTypes.h"
#include "Utils/FormUtils.h"

namespace Elerium::HUD
{
	namespace
	{
		void AnchorPivotFactors(AnchorPoint a_anchor, float& a_fx, float& a_fy)
		{
			switch (a_anchor) {
			case AnchorPoint::TopLeft: a_fx = 0.0f; a_fy = 0.0f; break;
			case AnchorPoint::TopCenter: a_fx = 0.5f; a_fy = 0.0f; break;
			case AnchorPoint::TopRight: a_fx = 1.0f; a_fy = 0.0f; break;
			case AnchorPoint::MiddleLeft: a_fx = 0.0f; a_fy = 0.5f; break;
			case AnchorPoint::Center: a_fx = 0.5f; a_fy = 0.5f; break;
			case AnchorPoint::MiddleRight: a_fx = 1.0f; a_fy = 0.5f; break;
			case AnchorPoint::BottomLeft: a_fx = 0.0f; a_fy = 1.0f; break;
			case AnchorPoint::BottomCenter: a_fx = 0.5f; a_fy = 1.0f; break;
			case AnchorPoint::BottomRight: a_fx = 1.0f; a_fy = 1.0f; break;
			}
		}

		ImVec2 AnchorScreenPoint(AnchorPoint a_anchor, ImVec2 a_disp, float a_mx, float a_my)
		{
			const float safeL = a_disp.x * std::clamp(a_mx, 0.0f, 0.35f);
			const float safeR = a_disp.x * (1.0f - std::clamp(a_mx, 0.0f, 0.35f));
			const float safeT = a_disp.y * std::clamp(a_my, 0.0f, 0.35f);
			const float safeB = a_disp.y * (1.0f - std::clamp(a_my, 0.0f, 0.35f));
			const float midX = a_disp.x * 0.5f;
			const float midY = a_disp.y * 0.5f;

			switch (a_anchor) {
			case AnchorPoint::TopLeft: return { safeL, safeT };
			case AnchorPoint::TopCenter: return { midX, safeT };
			case AnchorPoint::TopRight: return { safeR, safeT };
			case AnchorPoint::MiddleLeft: return { safeL, midY };
			case AnchorPoint::Center: return { midX, midY };
			case AnchorPoint::MiddleRight: return { safeR, midY };
			case AnchorPoint::BottomLeft: return { safeL, safeB };
			case AnchorPoint::BottomCenter: return { midX, safeB };
			case AnchorPoint::BottomRight: return { safeR, safeB };
			}
			return { safeL, safeT };
		}

		nlohmann::json WorldHudToJson(const WorldHudConfig& a_wh)
		{
			const auto& eb = a_wh.enemyBars;
			const auto& fd = a_wh.floatingDamage;
			const auto& hm = a_wh.hitMarker;
			return {
				{ "enemyBars", {
					{ "enabled", eb.enabled },
					{ "showHostiles", eb.showHostiles },
					{ "showAllies", eb.showAllies },
					{ "showNeutrals", eb.showNeutrals },
					{ "onlyInCombatOrDamaged", eb.onlyInCombatOrDamaged },
					{ "showCrosshairTarget", eb.showCrosshairTarget },
					{ "losCheck", eb.losCheck },
					{ "maxDistance", RoundFloatJson(eb.maxDistance) },
					{ "maxBars", eb.maxBars },
					{ "barWidth", RoundFloatJson(eb.barWidth) },
					{ "barHeight", RoundFloatJson(eb.barHeight) },
					{ "verticalOffset", RoundFloatJson(eb.verticalOffset) },
					{ "scaleWithDistance", eb.scaleWithDistance },
					{ "minScale", RoundFloatJson(eb.minScale) },
					{ "maxScale", RoundFloatJson(eb.maxScale) },
					{ "showName", eb.showName },
					{ "showLevel", eb.showLevel },
					{ "showHpNumbers", eb.showHpNumbers },
					{ "showSubBars", eb.showSubBars },
					{ "showPhantomTrail", eb.showPhantomTrail },
					{ "barShape", static_cast<int>(eb.barShape) },
					{ "hostileStart", ColorToJson(eb.hostileStart) },
					{ "hostileEnd", ColorToJson(eb.hostileEnd) },
					{ "allyStart", ColorToJson(eb.allyStart) },
					{ "allyEnd", ColorToJson(eb.allyEnd) },
					{ "neutralStart", ColorToJson(eb.neutralStart) },
					{ "neutralEnd", ColorToJson(eb.neutralEnd) },
					{ "bossAccent", ColorToJson(eb.bossAccent) },
					{ "bgColor", ColorToJson(eb.bgColor) },
					{ "borderColor", ColorToJson(eb.borderColor) }
				}},
				{ "floatingDamage", {
					{ "enabled", fd.enabled },
					{ "showPlayerDealt", fd.showPlayerDealt },
					{ "showPlayerTaken", fd.showPlayerTaken },
					{ "showNpcVsNpc", fd.showNpcVsNpc },
					{ "showHealing", fd.showHealing },
					{ "showBlocked", fd.showBlocked },
					{ "showTypeIcon", fd.showTypeIcon },
					{ "aggregateDotSec", RoundFloatJson(fd.aggregateDotSec) },
					{ "durationSec", RoundFloatJson(fd.durationSec) },
					{ "fontScale", RoundFloatJson(fd.fontScale) },
					{ "critScaleMul", RoundFloatJson(fd.critScaleMul) },
					{ "initialSpeedY", RoundFloatJson(fd.initialSpeedY) },
					{ "arcGravity", RoundFloatJson(fd.arcGravity) },
					{ "spreadX", RoundFloatJson(fd.spreadX) },
					{ "colorNormal", ColorToJson(fd.colorNormal) },
					{ "colorCrit", ColorToJson(fd.colorCrit) },
					{ "colorSneak", ColorToJson(fd.colorSneak) },
					{ "colorPowerAttack", ColorToJson(fd.colorPowerAttack) },
					{ "colorBlocked", ColorToJson(fd.colorBlocked) },
					{ "colorFire", ColorToJson(fd.colorFire) },
					{ "colorFrost", ColorToJson(fd.colorFrost) },
					{ "colorShock", ColorToJson(fd.colorShock) },
					{ "colorPoison", ColorToJson(fd.colorPoison) },
					{ "colorHeal", ColorToJson(fd.colorHeal) },
					{ "colorPlayerTaken", ColorToJson(fd.colorPlayerTaken) }
				}},
				{ "hitMarker", {
					{ "enabled", hm.enabled },
					{ "size", RoundFloatJson(hm.size) },
					{ "durationSec", RoundFloatJson(hm.durationSec) },
					{ "thickness", RoundFloatJson(hm.thickness) },
					{ "colorNormal", ColorToJson(hm.colorNormal) },
					{ "colorCrit", ColorToJson(hm.colorCrit) },
					{ "colorKill", ColorToJson(hm.colorKill) }
				}}
			};
		}

		WorldHudConfig WorldHudFromJson(const nlohmann::json& a_j)
		{
			WorldHudConfig wh;
			if (!a_j.is_object()) return wh;
			if (a_j.contains("enemyBars") && a_j["enemyBars"].is_object()) {
				const auto& j = a_j["enemyBars"];
				auto& eb = wh.enemyBars;
				eb.enabled = j.value("enabled", eb.enabled);
				eb.showHostiles = j.value("showHostiles", eb.showHostiles);
				eb.showAllies = j.value("showAllies", eb.showAllies);
				eb.showNeutrals = j.value("showNeutrals", eb.showNeutrals);
				eb.onlyInCombatOrDamaged = j.value("onlyInCombatOrDamaged", eb.onlyInCombatOrDamaged);
				eb.showCrosshairTarget = j.value("showCrosshairTarget", eb.showCrosshairTarget);
				eb.losCheck = j.value("losCheck", eb.losCheck);
				eb.maxDistance = std::clamp(j.value("maxDistance", eb.maxDistance), 400.0f, 8000.0f);
				eb.maxBars = std::clamp(j.value("maxBars", eb.maxBars), 1, 32);
				eb.barWidth = std::clamp(j.value("barWidth", eb.barWidth), 32.0f, 400.0f);
				eb.barHeight = std::clamp(j.value("barHeight", eb.barHeight), 4.0f, 40.0f);
				eb.verticalOffset = std::clamp(j.value("verticalOffset", eb.verticalOffset), -40.0f, 120.0f);
				eb.scaleWithDistance = j.value("scaleWithDistance", eb.scaleWithDistance);
				eb.minScale = std::clamp(j.value("minScale", eb.minScale), 0.3f, 1.5f);
				eb.maxScale = std::clamp(j.value("maxScale", eb.maxScale), 0.5f, 2.5f);
				eb.showName = j.value("showName", eb.showName);
				eb.showLevel = j.value("showLevel", eb.showLevel);
				eb.showHpNumbers = j.value("showHpNumbers", eb.showHpNumbers);
				eb.showSubBars = j.value("showSubBars", eb.showSubBars);
				eb.showPhantomTrail = j.value("showPhantomTrail", eb.showPhantomTrail);
				eb.barShape = static_cast<BarShape>(std::clamp(j.value("barShape", static_cast<int>(eb.barShape)), 0, static_cast<int>(BarShape::Chevron)));
				eb.hostileStart = ColorFromJson(j.value("hostileStart", nlohmann::json{}), eb.hostileStart);
				eb.hostileEnd = ColorFromJson(j.value("hostileEnd", nlohmann::json{}), eb.hostileEnd);
				eb.allyStart = ColorFromJson(j.value("allyStart", nlohmann::json{}), eb.allyStart);
				eb.allyEnd = ColorFromJson(j.value("allyEnd", nlohmann::json{}), eb.allyEnd);
				eb.neutralStart = ColorFromJson(j.value("neutralStart", nlohmann::json{}), eb.neutralStart);
				eb.neutralEnd = ColorFromJson(j.value("neutralEnd", nlohmann::json{}), eb.neutralEnd);
				eb.bossAccent = ColorFromJson(j.value("bossAccent", nlohmann::json{}), eb.bossAccent);
				eb.bgColor = ColorFromJson(j.value("bgColor", nlohmann::json{}), eb.bgColor);
				eb.borderColor = ColorFromJson(j.value("borderColor", nlohmann::json{}), eb.borderColor);
			}
			if (a_j.contains("floatingDamage") && a_j["floatingDamage"].is_object()) {
				const auto& j = a_j["floatingDamage"];
				auto& fd = wh.floatingDamage;
				fd.enabled = j.value("enabled", fd.enabled);
				fd.showPlayerDealt = j.value("showPlayerDealt", fd.showPlayerDealt);
				fd.showPlayerTaken = j.value("showPlayerTaken", fd.showPlayerTaken);
				fd.showNpcVsNpc = j.value("showNpcVsNpc", fd.showNpcVsNpc);
				fd.showHealing = j.value("showHealing", fd.showHealing);
				fd.showBlocked = j.value("showBlocked", fd.showBlocked);
				fd.showTypeIcon = j.value("showTypeIcon", fd.showTypeIcon);
				fd.aggregateDotSec = std::clamp(j.value("aggregateDotSec", fd.aggregateDotSec), 0.0f, 1.5f);
				fd.durationSec = std::clamp(j.value("durationSec", fd.durationSec), 0.3f, 4.0f);
				fd.fontScale = std::clamp(j.value("fontScale", fd.fontScale), 0.6f, 3.0f);
				fd.critScaleMul = std::clamp(j.value("critScaleMul", fd.critScaleMul), 1.0f, 2.5f);
				fd.initialSpeedY = std::clamp(j.value("initialSpeedY", fd.initialSpeedY), -400.0f, 100.0f);
				fd.arcGravity = std::clamp(j.value("arcGravity", fd.arcGravity), 0.0f, 600.0f);
				fd.spreadX = std::clamp(j.value("spreadX", fd.spreadX), 0.0f, 200.0f);
				fd.colorNormal = ColorFromJson(j.value("colorNormal", nlohmann::json{}), fd.colorNormal);
				fd.colorCrit = ColorFromJson(j.value("colorCrit", nlohmann::json{}), fd.colorCrit);
				fd.colorSneak = ColorFromJson(j.value("colorSneak", nlohmann::json{}), fd.colorSneak);
				fd.colorPowerAttack = ColorFromJson(j.value("colorPowerAttack", nlohmann::json{}), fd.colorPowerAttack);
				fd.colorBlocked = ColorFromJson(j.value("colorBlocked", nlohmann::json{}), fd.colorBlocked);
				fd.colorFire = ColorFromJson(j.value("colorFire", nlohmann::json{}), fd.colorFire);
				fd.colorFrost = ColorFromJson(j.value("colorFrost", nlohmann::json{}), fd.colorFrost);
				fd.colorShock = ColorFromJson(j.value("colorShock", nlohmann::json{}), fd.colorShock);
				fd.colorPoison = ColorFromJson(j.value("colorPoison", nlohmann::json{}), fd.colorPoison);
				fd.colorHeal = ColorFromJson(j.value("colorHeal", nlohmann::json{}), fd.colorHeal);
				fd.colorPlayerTaken = ColorFromJson(j.value("colorPlayerTaken", nlohmann::json{}), fd.colorPlayerTaken);
			}
			if (a_j.contains("hitMarker") && a_j["hitMarker"].is_object()) {
				const auto& j = a_j["hitMarker"];
				auto& hm = wh.hitMarker;
				hm.enabled = j.value("enabled", hm.enabled);
				hm.size = std::clamp(j.value("size", hm.size), 4.0f, 32.0f);
				hm.durationSec = std::clamp(j.value("durationSec", hm.durationSec), 0.05f, 0.8f);
				hm.thickness = std::clamp(j.value("thickness", hm.thickness), 1.0f, 6.0f);
				hm.colorNormal = ColorFromJson(j.value("colorNormal", nlohmann::json{}), hm.colorNormal);
				hm.colorCrit = ColorFromJson(j.value("colorCrit", nlohmann::json{}), hm.colorCrit);
				hm.colorKill = ColorFromJson(j.value("colorKill", nlohmann::json{}), hm.colorKill);
			}
			return wh;
		}
	}

	double RoundFloatJson(float a_v)
	{
		if (!std::isfinite(a_v)) return 0.0;
		const std::string s = std::format("{:.6g}", a_v);
		double out = static_cast<double>(a_v);
		std::from_chars(s.data(), s.data() + s.size(), out);
		return out;
	}

	nlohmann::json ColorToJson(const ImVec4& a_c)
	{
		const auto r = static_cast<int>(std::clamp(std::lround(a_c.x * 255.0f), 0L, 255L));
		const auto g = static_cast<int>(std::clamp(std::lround(a_c.y * 255.0f), 0L, 255L));
		const auto b = static_cast<int>(std::clamp(std::lround(a_c.z * 255.0f), 0L, 255L));
		const auto a = static_cast<int>(std::clamp(std::lround(a_c.w * 255.0f), 0L, 255L));
		return std::format("#{:02X}{:02X}{:02X}{:02X}", r, g, b, a);
	}

	ImVec4 ColorFromJson(const nlohmann::json& a_j, const ImVec4& a_fallback)
	{
		if (a_j.is_string()) {
			std::string s = FormUtils::Trim(a_j.get<std::string>());
			if (s.starts_with('#')) s.erase(0, 1);
			else if (s.starts_with("0x") || s.starts_with("0X")) s.erase(0, 2);
			if (s.size() == 6 || s.size() == 8) {
				try {
					const auto hex = static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
					if (s.size() == 6) {
						return ImVec4(
							((hex >> 16) & 0xFF) / 255.0f,
							((hex >> 8) & 0xFF) / 255.0f,
							(hex & 0xFF) / 255.0f,
							1.0f);
					}
					return ImVec4(
						((hex >> 24) & 0xFF) / 255.0f,
						((hex >> 16) & 0xFF) / 255.0f,
						((hex >> 8) & 0xFF) / 255.0f,
						(hex & 0xFF) / 255.0f);
				} catch (...) {}
			}
		} else if (a_j.is_array() && a_j.size() >= 3) {
			return ImVec4(
				a_j[0].get<float>(),
				a_j[1].get<float>(),
				a_j[2].get<float>(),
				a_j.size() >= 4 ? a_j[3].get<float>() : 1.0f);
		}
		return a_fallback;
	}

	const char* WidgetKindName(WidgetKind a_kind)
	{
		switch (a_kind) {
		case WidgetKind::HealthBar: return "Health Bar";
		case WidgetKind::MagickaBar: return "Magicka Bar";
		case WidgetKind::StaminaBar: return "Stamina Bar";
		case WidgetKind::ShoutCooldown: return "Shout Cooldown";
		case WidgetKind::TargetBar: return "Target Bar";
		case WidgetKind::CompassStrip: return "Compass Strip";
		case WidgetKind::StealthIndicator: return "Stealth Eye";
		case WidgetKind::ActiveEffectsList: return "Active Effects";
		case WidgetKind::EquipmentSummary: return "Equipped Gear";
		case WidgetKind::PlayerInfoClock: return "Clock / Gold / Carry";
		case WidgetKind::CustomGlobalBar: return "Custom Global Bar";
		case WidgetKind::PerfStats: return "FPS & Perf Stats";
		case WidgetKind::ActorValueBar: return "ActorValue Bar (Non-Vanilla/Stat)";
		case WidgetKind::SurvivalBar: return "Survival / Need Bar";
		case WidgetKind::WeaponChargeBar: return "Weapon Enchant Charge";
		case WidgetKind::OxygenBar: return "Underwater Oxygen Bar";
		case WidgetKind::XpProgressBar: return "Character XP Bar";
		case WidgetKind::EquipSlotWidget: return "Equip Slot / Diamond Cross";
		case WidgetKind::CompanionBars: return "Companion / Summon Bars";
		case WidgetKind::BossBar: return "Boss Health Bar";
		case WidgetKind::NotificationFeed: return "Loot / Event Feed";
		case WidgetKind::ExternalPluginWidget: return "External Plugin Widget";
		}
		return "Widget";
	}

	const char* AnchorPointName(AnchorPoint a_anchor)
	{
		switch (a_anchor) {
		case AnchorPoint::TopLeft: return "Top-Left";
		case AnchorPoint::TopCenter: return "Top-Center";
		case AnchorPoint::TopRight: return "Top-Right";
		case AnchorPoint::MiddleLeft: return "Middle-Left";
		case AnchorPoint::Center: return "Center";
		case AnchorPoint::MiddleRight: return "Middle-Right";
		case AnchorPoint::BottomLeft: return "Bottom-Left";
		case AnchorPoint::BottomCenter: return "Bottom-Center";
		case AnchorPoint::BottomRight: return "Bottom-Right";
		}
		return "Top-Left";
	}

	const char* FillDirectionName(FillDirection a_dir)
	{
		switch (a_dir) {
		case FillDirection::LeftToRight: return "Left -> Right";
		case FillDirection::RightToLeft: return "Right -> Left";
		case FillDirection::CenterOut: return "Horizontal Center-Out";
		case FillDirection::BottomToTop: return "Bottom -> Top (Vertical)";
		case FillDirection::TopToBottom: return "Top -> Bottom (Vertical)";
		case FillDirection::VerticalCenterOut: return "Vertical Center-Out";
		}
		return "Left -> Right";
	}

	const char* BarShapeName(BarShape a_shape)
	{
		switch (a_shape) {
		case BarShape::Rounded: return "Rounded";
		case BarShape::Skewed: return "Skewed";
		case BarShape::Sharp: return "Sharp";
		case BarShape::Segmented: return "Segmented";
		case BarShape::Chevron: return "Chevron (Tapered)";
		case BarShape::RadialRing: return "Radial Ring (360)";
		case BarShape::RadialArc: return "Radial Arc (240)";
		}
		return "Rounded";
	}

	const char* TextLayoutName(TextLayout a_layout)
	{
		switch (a_layout) {
		case TextLayout::None: return "Hidden";
		case TextLayout::InsideCenter: return "Inside Center";
		case TextLayout::InsideSplit: return "Inside Split";
		case TextLayout::Above: return "Above Bar";
		case TextLayout::Below: return "Below Bar";
		case TextLayout::Left: return "Left of Bar";
		case TextLayout::Right: return "Right of Bar";
		}
		return "Inside Split";
	}

	const char* VisibilityModeName(VisibilityMode a_mode)
	{
		switch (a_mode) {
		case VisibilityMode::Always: return "Always Visible";
		case VisibilityMode::InCombat: return "In Combat";
		case VisibilityMode::WeaponDrawn: return "Weapon Drawn";
		case VisibilityMode::Sneaking: return "While Sneaking";
		case VisibilityMode::WhenDamaged: return "Below 100%";
		case VisibilityMode::HasTarget: return "When Target Valid";
		case VisibilityMode::HasActiveEffects: return "When Active Effects";
		case VisibilityMode::InCombatOrDamaged: return "Combat or Damaged";
		case VisibilityMode::OutOfCombat: return "Out of Combat";
		case VisibilityMode::BelowThreshold: return "Below Threshold %";
		case VisibilityMode::AboveThreshold: return "Above Threshold %";
		case VisibilityMode::Swimming: return "While Swimming";
		case VisibilityMode::Underwater: return "While Underwater";
		case VisibilityMode::OnMount: return "While Mounted";
		case VisibilityMode::HasBoss: return "When Boss Active";
		case VisibilityMode::HasCompanions: return "When Companions Active";
		}
		return "Always Visible";
	}

	const char* DisplayModeName(DisplayMode a_mode)
	{
		switch (a_mode) {
		case DisplayMode::TextOnly: return "Text Only";
		case DisplayMode::IconOnly: return "Icon / Thumbnail Only";
		case DisplayMode::IconAndText: return "Icon + Text";
		case DisplayMode::IconTopTextBottom: return "Icon Top / Text Bottom";
		case DisplayMode::DiamondCross: return "Diamond Cross (Souls)";
		}
		return "Icon + Text";
	}

	const char* EquipSlotTargetName(EquipSlotTarget a_target)
	{
		switch (a_target) {
		case EquipSlotTarget::AllSummary: return "All Equipped Summary";
		case EquipSlotTarget::RightHand: return "Right Hand";
		case EquipSlotTarget::LeftHand: return "Left Hand";
		case EquipSlotTarget::ShoutOrPower: return "Shout / Power";
		case EquipSlotTarget::Ammo: return "Equipped Ammo";
		case EquipSlotTarget::LoadoutCross: return "4-Slot Diamond Cross";
		}
		return "All Equipped Summary";
	}

	const char* DataSourceKindName(DataSourceKind a_kind)
	{
		switch (a_kind) {
		case DataSourceKind::TESGlobal: return "TESGlobal Variable (EDID / FormID)";
		case DataSourceKind::ActorValue: return "ActorValue (Raw)";
		case DataSourceKind::ActorValuePctOfMax: return "ActorValue (% of Max)";
		case DataSourceKind::SurvivalPreset: return "Survival Mod Need Preset";
		case DataSourceKind::ComputedStat: return "Computed Character Stat";
		case DataSourceKind::InventoryItemCount: return "Inventory Item Count";
		}
		return "TESGlobal Variable";
	}

	const char* SurvivalPresetName(SurvivalPreset a_preset)
	{
		switch (a_preset) {
		case SurvivalPreset::CC_Hunger: return "Survival Mode: Hunger";
		case SurvivalPreset::CC_Cold: return "Survival Mode: Cold";
		case SurvivalPreset::CC_Exhaustion: return "Survival Mode: Fatigue";
		case SurvivalPreset::SunHelm_Hunger: return "SunHelm: Hunger";
		case SurvivalPreset::SunHelm_Thirst: return "SunHelm: Thirst";
		case SurvivalPreset::SunHelm_Fatigue: return "SunHelm: Fatigue";
		case SurvivalPreset::SunHelm_Cold: return "SunHelm: Cold";
		case SurvivalPreset::Frostfall_Exposure: return "Frostfall: Exposure";
		case SurvivalPreset::Frostfall_Wetness: return "Frostfall: Wetness";
		case SurvivalPreset::WarmthRating: return "Warmth Rating";
		}
		return "Survival Mode: Hunger";
	}

	const char* ComputedStatName(ComputedStatKind a_stat)
	{
		switch (a_stat) {
		case ComputedStatKind::EncumbrancePct: return "Carry Encumbrance %";
		case ComputedStatKind::RightChargePct: return "Right Weapon Charge %";
		case ComputedStatKind::LeftChargePct: return "Left Weapon Charge %";
		case ComputedStatKind::ArmorRating: return "Armor Rating";
		case ComputedStatKind::WarmthRating: return "Warmth Rating";
		case ComputedStatKind::DragonSouls: return "Dragon Souls";
		case ComputedStatKind::GoldCount: return "Gold Septims";
		case ComputedStatKind::AmmoCount: return "Equipped Ammo Count";
		case ComputedStatKind::XpPct: return "Character Level XP %";
		case ComputedStatKind::OxygenPct: return "Underwater Breath %";
		case ComputedStatKind::ActiveBuffCount: return "Active Timed Effects";
		case ComputedStatKind::SpeedMult: return "Movement Speed %";
		case ComputedStatKind::CritChance: return "Critical Chance %";
		case ComputedStatKind::MagicResist: return "Magic Resistance %";
		case ComputedStatKind::FireResist: return "Fire Resistance %";
		case ComputedStatKind::FrostResist: return "Frost Resistance %";
		case ComputedStatKind::ShockResist: return "Shock Resistance %";
		case ComputedStatKind::PoisonResist: return "Poison Resistance %";
		}
		return "Armor Rating";
	}

	const char* ValueFormatName(ValueFormat a_fmt)
	{
		switch (a_fmt) {
		case ValueFormat::Auto: return "Auto";
		case ValueFormat::CurrentSlashMax: return "Current / Max";
		case ValueFormat::CurrentOnly: return "Current Value";
		case ValueFormat::Percent: return "Percent (%)";
		case ValueFormat::StageName: return "Stage Label Only";
		case ValueFormat::StageAndPercent: return "Stage + Percent";
		case ValueFormat::StageAndValue: return "Stage + Value";
		}
		return "Auto";
	}

	const char* ConditionKindName(ConditionKind a_kind)
	{
		switch (a_kind) {
		case ConditionKind::InCombat: return "Player In Combat";
		case ConditionKind::WeaponDrawn: return "Weapon / Magic Drawn";
		case ConditionKind::Sneaking: return "Player Sneaking";
		case ConditionKind::Swimming: return "Player Swimming";
		case ConditionKind::Underwater: return "Player Underwater";
		case ConditionKind::OnMount: return "Player On Mount";
		case ConditionKind::Sprinting: return "Player Sprinting";
		case ConditionKind::HasTarget: return "Has Crosshair / Combat Target";
		case ConditionKind::HasBoss: return "Has Active Boss";
		case ConditionKind::HasCompanions: return "Has Companions / Summons";
		case ConditionKind::HasPerk: return "Has Perk (EDID / FormID)";
		case ConditionKind::HasSpell: return "Knows Spell (EDID / FormID)";
		case ConditionKind::HasEquippedForm: return "Has Equipped Item/Spell (EDID / FormID)";
		case ConditionKind::EquippedWeaponCategory: return "Equipped Weapon / Hand Category";
		case ConditionKind::ActorValueCompare: return "ActorValue Comparison";
		case ConditionKind::GlobalCompare: return "TESGlobal Comparison";
		case ConditionKind::HasKeywordOnPlayer: return "Player / Race Has Keyword";
		}
		return "Player In Combat";
	}

	const char* CompareOpName(CompareOp a_op)
	{
		switch (a_op) {
		case CompareOp::Greater: return ">";
		case CompareOp::GreaterEq: return ">=";
		case CompareOp::Less: return "<";
		case CompareOp::LessEq: return "<=";
		case CompareOp::Equal: return "==";
		case CompareOp::NotEqual: return "!=";
		}
		return ">=";
	}

	const char* WeaponCategoryName(WeaponCategory a_cat)
	{
		switch (a_cat) {
		case WeaponCategory::AnyMelee: return "Any Melee Weapon";
		case WeaponCategory::OneHanded: return "One-Handed Weapon";
		case WeaponCategory::TwoHanded: return "Two-Handed Weapon";
		case WeaponCategory::BowOrCrossbow: return "Bow or Crossbow";
		case WeaponCategory::Spell: return "Equipped Spell";
		case WeaponCategory::Staff: return "Equipped Staff";
		case WeaponCategory::Shield: return "Equipped Shield";
		case WeaponCategory::Unarmed: return "Unarmed";
		}
		return "Any Melee Weapon";
	}

	WidgetRect ComputeWidgetRect(
		const HudWidgetConfig& a_w,
		ImVec2                 a_displaySize,
		float                  a_safeMarginX,
		float                  a_safeMarginY)
	{
		const float effW = std::max(6.0f, a_w.width * std::clamp(a_w.scale, 0.4f, 3.0f));
		const float effH = std::max(6.0f, a_w.height * std::clamp(a_w.scale, 0.4f, 3.0f));
		const ImVec2 anc = AnchorScreenPoint(a_w.anchor, a_displaySize, a_safeMarginX, a_safeMarginY);
		float fx = 0.0f, fy = 0.0f;
		AnchorPivotFactors(a_w.anchor, fx, fy);

		const float minX = anc.x + a_w.offsetX - fx * effW;
		const float minY = anc.y + a_w.offsetY - fy * effH;
		return { ImVec2(minX, minY), ImVec2(minX + effW, minY + effH), anc };
	}

	ImVec2 ComputeOffsetForTopLeft(
		const HudWidgetConfig& a_w,
		ImVec2                 a_topLeft,
		ImVec2                 a_displaySize,
		float                  a_safeMarginX,
		float                  a_safeMarginY)
	{
		const float effW = std::max(6.0f, a_w.width * std::clamp(a_w.scale, 0.4f, 3.0f));
		const float effH = std::max(6.0f, a_w.height * std::clamp(a_w.scale, 0.4f, 3.0f));
		const ImVec2 anc = AnchorScreenPoint(a_w.anchor, a_displaySize, a_safeMarginX, a_safeMarginY);
		float fx = 0.0f, fy = 0.0f;
		AnchorPivotFactors(a_w.anchor, fx, fy);
		return ImVec2(a_topLeft.x + fx * effW - anc.x, a_topLeft.y + fy * effH - anc.y);
	}

	nlohmann::json WidgetToJson(const HudWidgetConfig& a_w)
	{
		nlohmann::json stagesArr = nlohmann::json::array();
		for (const auto& st : a_w.dataBinding.stages) {
			stagesArr.push_back({
				{ "minPct", RoundFloatJson(st.minPct) },
				{ "label", st.label },
				{ "color", ColorToJson(st.color) }
			});
		}

		const std::string& edidOut = !a_w.dataBinding.globalEdid.empty() ? a_w.dataBinding.globalEdid : a_w.customGlobalEdid;

		nlohmann::json clausesArr = nlohmann::json::array();
		for (const auto& cl : a_w.visibility.conditions.clauses) {
			clausesArr.push_back({
				{ "kind", static_cast<int>(cl.kind) },
				{ "negate", cl.negate },
				{ "op", static_cast<int>(cl.op) },
				{ "compareValue", RoundFloatJson(cl.compareValue) },
				{ "actorValueId", cl.actorValueId },
				{ "weaponCat", static_cast<int>(cl.weaponCat) },
				{ "formSpec", cl.formSpec }
			});
		}

		return {
			{ "id", a_w.id },
			{ "label", a_w.label },
			{ "kind", static_cast<int>(a_w.kind) },
			{ "enabled", a_w.enabled },
			{ "locked", a_w.locked },
			{ "zOrder", a_w.zOrder },
			{ "anchor", static_cast<int>(a_w.anchor) },
			{ "offsetX", RoundFloatJson(a_w.offsetX) },
			{ "offsetY", RoundFloatJson(a_w.offsetY) },
			{ "width", RoundFloatJson(a_w.width) },
			{ "height", RoundFloatJson(a_w.height) },
			{ "scale", RoundFloatJson(a_w.scale) },
			{ "fillDir", static_cast<int>(a_w.fillDir) },
			{ "barShape", static_cast<int>(a_w.barShape) },
			{ "textLayout", static_cast<int>(a_w.textLayout) },
			{ "customGlobalEdid", edidOut },
			{ "customMin", RoundFloatJson(a_w.dataBinding.minVal) },
			{ "customMax", RoundFloatJson(a_w.dataBinding.maxVal) },
			{ "externalPlugin", a_w.externalPlugin },
			{ "externalKey", a_w.externalKey },
			{ "visibility", {
				{ "mode", static_cast<int>(a_w.visibility.mode) },
				{ "hideInMenus", a_w.visibility.hideInMenus },
				{ "hideInDialogue", a_w.visibility.hideInDialogue },
				{ "minOpacity", RoundFloatJson(a_w.visibility.minOpacity) },
				{ "maxOpacity", RoundFloatJson(a_w.visibility.maxOpacity) },
				{ "fadeInSpeed", RoundFloatJson(a_w.visibility.fadeInSpeed) },
				{ "fadeOutSpeed", RoundFloatJson(a_w.visibility.fadeOutSpeed) },
				{ "thresholdPct", RoundFloatJson(a_w.visibility.thresholdPct) },
				{ "conditions", {
					{ "enabled", a_w.visibility.conditions.enabled },
					{ "matchAll", a_w.visibility.conditions.matchAll },
					{ "clauses", std::move(clausesArr) }
				}}
			}},
			{ "style", {
				{ "fillColorStart", ColorToJson(a_w.style.fillColorStart) },
				{ "fillColorEnd", ColorToJson(a_w.style.fillColorEnd) },
				{ "phantomColor", ColorToJson(a_w.style.phantomColor) },
				{ "bgColor", ColorToJson(a_w.style.bgColor) },
				{ "borderColor", ColorToJson(a_w.style.borderColor) },
				{ "textColor", ColorToJson(a_w.style.textColor) },
				{ "rounding", RoundFloatJson(a_w.style.rounding) },
				{ "borderThickness", RoundFloatJson(a_w.style.borderThickness) },
				{ "skewDeg", RoundFloatJson(a_w.style.skewDeg) },
				{ "segments", a_w.style.segments },
				{ "fontScale", RoundFloatJson(a_w.style.fontScale) },
				{ "showTextShadow", a_w.style.showTextShadow },
				{ "showValueNumbers", a_w.style.showValueNumbers },
				{ "showPercent", a_w.style.showPercent },
				{ "enablePhantom", a_w.style.enablePhantom },
				{ "phantomHoldSec", RoundFloatJson(a_w.style.phantomHoldSec) },
				{ "phantomSpeed", RoundFloatJson(a_w.style.phantomSpeed) },
				{ "pulseWhenLow", a_w.style.pulseWhenLow },
				{ "lowThreshold", RoundFloatJson(a_w.style.lowThreshold) },
				{ "sliceMargin", RoundFloatJson(a_w.style.sliceMargin) },
				{ "radialThickness", RoundFloatJson(a_w.style.radialThickness) },
				{ "radialStartAngleDeg", RoundFloatJson(a_w.style.radialStartAngleDeg) },
				{ "bgTexturePath", a_w.style.bgTexturePath },
				{ "frameTexturePath", a_w.style.frameTexturePath }
			}},
			{ "dataBinding", {
				{ "sourceKind", static_cast<int>(a_w.dataBinding.sourceKind) },
				{ "globalEdid", edidOut },
				{ "actorValueId", a_w.dataBinding.actorValueId },
				{ "survivalPreset", static_cast<int>(a_w.dataBinding.survivalPreset) },
				{ "computedStat", static_cast<int>(a_w.dataBinding.computedStat) },
				{ "itemFormSpec", a_w.dataBinding.itemFormSpec },
				{ "weaponLeftHand", a_w.dataBinding.weaponLeftHand },
				{ "minVal", RoundFloatJson(a_w.dataBinding.minVal) },
				{ "maxVal", RoundFloatJson(a_w.dataBinding.maxVal) },
				{ "invertFill", a_w.dataBinding.invertFill },
				{ "valueFormat", static_cast<int>(a_w.dataBinding.valueFormat) },
				{ "stages", std::move(stagesArr) }
			}},
			{ "itemOpts", {
				{ "displayMode", static_cast<int>(a_w.itemOpts.displayMode) },
				{ "slotTarget", static_cast<int>(a_w.itemOpts.slotTarget) },
				{ "iconSize", RoundFloatJson(a_w.itemOpts.iconSize) },
				{ "horizontalLayout", a_w.itemOpts.horizontalLayout },
				{ "showDamage", a_w.itemOpts.showDamage },
				{ "showMagickaCost", a_w.itemOpts.showMagickaCost },
				{ "showChargeBar", a_w.itemOpts.showChargeBar },
				{ "showPoison", a_w.itemOpts.showPoison },
				{ "showAmmoCount", a_w.itemOpts.showAmmoCount },
				{ "showSchoolTag", a_w.itemOpts.showSchoolTag },
				{ "showWeaponType", a_w.itemOpts.showWeaponType },
				{ "customIconPath", a_w.itemOpts.customIconPath }
			}},
			{ "compassOpts", {
				{ "fovDeg", RoundFloatJson(a_w.compassOpts.fovDeg) },
				{ "showQuestMarkers", a_w.compassOpts.showQuestMarkers },
				{ "showCustomWaypoint", a_w.compassOpts.showCustomWaypoint },
				{ "showLocations", a_w.compassOpts.showLocations },
				{ "showUndiscoveredLocations", a_w.compassOpts.showUndiscoveredLocations },
				{ "showEnemies", a_w.compassOpts.showEnemies },
				{ "showDistanceMeters", a_w.compassOpts.showDistanceMeters },
				{ "showElevationArrows", a_w.compassOpts.showElevationArrows },
				{ "showFocusedObjective", a_w.compassOpts.showFocusedObjective },
				{ "maxLocationDistance", RoundFloatJson(a_w.compassOpts.maxLocationDistance) },
				{ "maxEnemyDistance", RoundFloatJson(a_w.compassOpts.maxEnemyDistance) },
				{ "iconScale", RoundFloatJson(a_w.compassOpts.iconScale) },
				{ "maxMarkers", a_w.compassOpts.maxMarkers }
			}}
		};
	}

	HudWidgetConfig WidgetFromJson(const nlohmann::json& a_j)
	{
		HudWidgetConfig w;
		if (!a_j.is_object()) return w;
		w.id = a_j.value("id", "");
		w.label = a_j.value("label", "Widget");
		w.kind = static_cast<WidgetKind>(std::clamp(a_j.value("kind", 0), 0, static_cast<int>(WidgetKind::ExternalPluginWidget)));
		w.enabled = a_j.value("enabled", true);
		w.locked = a_j.value("locked", false);
		w.zOrder = a_j.value("zOrder", 0);
		w.anchor = static_cast<AnchorPoint>(std::clamp(a_j.value("anchor", 0), 0, static_cast<int>(AnchorPoint::BottomRight)));
		w.offsetX = a_j.value("offsetX", 40.0f);
		w.offsetY = a_j.value("offsetY", 40.0f);
		w.width = std::clamp(a_j.value("width", 260.0f), 6.0f, 3840.0f);
		w.height = std::clamp(a_j.value("height", 18.0f), 6.0f, 2160.0f);
		w.scale = std::clamp(a_j.value("scale", 1.0f), 0.4f, 3.0f);
		w.fillDir = static_cast<FillDirection>(std::clamp(a_j.value("fillDir", 0), 0, static_cast<int>(FillDirection::VerticalCenterOut)));
		w.barShape = static_cast<BarShape>(std::clamp(a_j.value("barShape", 0), 0, static_cast<int>(BarShape::RadialArc)));
		w.textLayout = static_cast<TextLayout>(std::clamp(a_j.value("textLayout", 2), 0, static_cast<int>(TextLayout::Right)));

		w.customGlobalEdid = a_j.value("customGlobalEdid", "");
		w.customMin = a_j.value("customMin", 0.0f);
		w.customMax = a_j.value("customMax", 100.0f);
		w.externalPlugin = a_j.value("externalPlugin", "");
		w.externalKey = a_j.value("externalKey", "");

		w.dataBinding.globalEdid = w.customGlobalEdid;
		w.dataBinding.minVal = w.customMin;
		w.dataBinding.maxVal = w.customMax;
		if (w.kind == WidgetKind::ActorValueBar) w.dataBinding.sourceKind = DataSourceKind::ActorValue;
		else if (w.kind == WidgetKind::SurvivalBar) w.dataBinding.sourceKind = DataSourceKind::SurvivalPreset;
		else if (w.kind == WidgetKind::WeaponChargeBar) w.dataBinding.sourceKind = DataSourceKind::ComputedStat;

		if (a_j.contains("visibility") && a_j["visibility"].is_object()) {
			const auto& v = a_j["visibility"];
			w.visibility.mode = static_cast<VisibilityMode>(std::clamp(v.value("mode", 0), 0, static_cast<int>(VisibilityMode::HasCompanions)));
			w.visibility.hideInMenus = v.value("hideInMenus", true);
			w.visibility.hideInDialogue = v.value("hideInDialogue", true);
			w.visibility.minOpacity = std::clamp(v.value("minOpacity", 0.0f), 0.0f, 1.0f);
			w.visibility.maxOpacity = std::clamp(v.value("maxOpacity", 0.95f), 0.0f, 1.0f);
			w.visibility.fadeInSpeed = std::clamp(v.value("fadeInSpeed", 8.0f), 0.5f, 30.0f);
			w.visibility.fadeOutSpeed = std::clamp(v.value("fadeOutSpeed", 3.0f), 0.2f, 30.0f);
			w.visibility.thresholdPct = std::clamp(v.value("thresholdPct", 0.75f), 0.0f, 1.0f);
			if (v.contains("conditions") && v["conditions"].is_object()) {
				const auto& cg = v["conditions"];
				w.visibility.conditions.enabled = cg.value("enabled", false);
				w.visibility.conditions.matchAll = cg.value("matchAll", true);
				if (cg.contains("clauses") && cg["clauses"].is_array()) {
					w.visibility.conditions.clauses.clear();
					for (const auto& cj : cg["clauses"]) {
						if (!cj.is_object()) continue;
						ConditionClause cl;
						cl.kind = static_cast<ConditionKind>(std::clamp(cj.value("kind", 0), 0, static_cast<int>(ConditionKind::HasKeywordOnPlayer)));
						cl.negate = cj.value("negate", false);
						cl.op = static_cast<CompareOp>(std::clamp(cj.value("op", 1), 0, static_cast<int>(CompareOp::NotEqual)));
						cl.compareValue = cj.value("compareValue", 0.0f);
						cl.actorValueId = cj.value("actorValueId", 24u);
						cl.weaponCat = static_cast<WeaponCategory>(std::clamp(cj.value("weaponCat", 0), 0, static_cast<int>(WeaponCategory::Unarmed)));
						cl.formSpec = cj.value("formSpec", "");
						w.visibility.conditions.clauses.push_back(std::move(cl));
					}
				}
			}
		}
		if (a_j.contains("style") && a_j["style"].is_object()) {
			const auto& s = a_j["style"];
			w.style.fillColorStart = ColorFromJson(s.value("fillColorStart", nlohmann::json{}), w.style.fillColorStart);
			w.style.fillColorEnd = ColorFromJson(s.value("fillColorEnd", nlohmann::json{}), w.style.fillColorEnd);
			w.style.phantomColor = ColorFromJson(s.value("phantomColor", nlohmann::json{}), w.style.phantomColor);
			w.style.bgColor = ColorFromJson(s.value("bgColor", nlohmann::json{}), w.style.bgColor);
			w.style.borderColor = ColorFromJson(s.value("borderColor", nlohmann::json{}), w.style.borderColor);
			w.style.textColor = ColorFromJson(s.value("textColor", nlohmann::json{}), w.style.textColor);
			w.style.rounding = std::clamp(s.value("rounding", w.style.rounding), 0.0f, 32.0f);
			w.style.borderThickness = std::clamp(s.value("borderThickness", w.style.borderThickness), 0.0f, 8.0f);
			w.style.skewDeg = std::clamp(s.value("skewDeg", w.style.skewDeg), -25.0f, 25.0f);
			w.style.segments = std::clamp(s.value("segments", w.style.segments), 2, 40);
			w.style.fontScale = std::clamp(s.value("fontScale", w.style.fontScale), 0.5f, 2.5f);
			w.style.showTextShadow = s.value("showTextShadow", w.style.showTextShadow);
			w.style.showValueNumbers = s.value("showValueNumbers", w.style.showValueNumbers);
			w.style.showPercent = s.value("showPercent", w.style.showPercent);
			w.style.enablePhantom = s.value("enablePhantom", w.style.enablePhantom);
			w.style.phantomHoldSec = std::clamp(s.value("phantomHoldSec", w.style.phantomHoldSec), 0.0f, 3.0f);
			w.style.phantomSpeed = std::clamp(s.value("phantomSpeed", w.style.phantomSpeed), 0.2f, 15.0f);
			w.style.pulseWhenLow = s.value("pulseWhenLow", w.style.pulseWhenLow);
			w.style.lowThreshold = std::clamp(s.value("lowThreshold", w.style.lowThreshold), 0.05f, 0.75f);
			w.style.sliceMargin = std::clamp(s.value("sliceMargin", 0.0f), 0.0f, 64.0f);
			w.style.radialThickness = std::clamp(s.value("radialThickness", 8.0f), 2.0f, 40.0f);
			w.style.radialStartAngleDeg = std::clamp(s.value("radialStartAngleDeg", -90.0f), -360.0f, 360.0f);
			w.style.bgTexturePath = s.value("bgTexturePath", "");
			w.style.frameTexturePath = s.value("frameTexturePath", "");
		}
		if (a_j.contains("dataBinding") && a_j["dataBinding"].is_object()) {
			const auto& b = a_j["dataBinding"];
			w.dataBinding.sourceKind = static_cast<DataSourceKind>(std::clamp(b.value("sourceKind", static_cast<int>(w.dataBinding.sourceKind)), 0, static_cast<int>(DataSourceKind::InventoryItemCount)));
			w.dataBinding.globalEdid = b.value("globalEdid", w.dataBinding.globalEdid);
			w.dataBinding.actorValueId = b.value("actorValueId", w.dataBinding.actorValueId);
			w.dataBinding.survivalPreset = static_cast<SurvivalPreset>(std::clamp(b.value("survivalPreset", 0), 0, static_cast<int>(SurvivalPreset::WarmthRating)));
			w.dataBinding.computedStat = static_cast<ComputedStatKind>(std::clamp(b.value("computedStat", 0), 0, static_cast<int>(ComputedStatKind::PoisonResist)));
			w.dataBinding.itemFormSpec = b.value("itemFormSpec", "");
			w.dataBinding.weaponLeftHand = b.value("weaponLeftHand", false);
			w.dataBinding.minVal = b.value("minVal", w.dataBinding.minVal);
			w.dataBinding.maxVal = b.value("maxVal", w.dataBinding.maxVal);
			w.dataBinding.invertFill = b.value("invertFill", false);
			w.dataBinding.valueFormat = static_cast<ValueFormat>(std::clamp(b.value("valueFormat", 0), 0, static_cast<int>(ValueFormat::StageAndValue)));
			if (b.contains("stages") && b["stages"].is_array()) {
				w.dataBinding.stages.clear();
				for (const auto& sj : b["stages"]) {
					if (!sj.is_object()) continue;
					ValueStage st;
					st.minPct = std::clamp(sj.value("minPct", 0.0f), 0.0f, 1.0f);
					st.label = sj.value("label", "");
					st.color = ColorFromJson(sj.value("color", nlohmann::json{}), ImVec4(1, 1, 1, 1));
					w.dataBinding.stages.push_back(std::move(st));
				}
			}
			w.customGlobalEdid = w.dataBinding.globalEdid;
			w.customMin = w.dataBinding.minVal;
			w.customMax = w.dataBinding.maxVal;
		}
		if (a_j.contains("itemOpts") && a_j["itemOpts"].is_object()) {
			const auto& o = a_j["itemOpts"];
			w.itemOpts.displayMode = static_cast<DisplayMode>(std::clamp(o.value("displayMode", static_cast<int>(w.itemOpts.displayMode)), 0, static_cast<int>(DisplayMode::DiamondCross)));
			w.itemOpts.slotTarget = static_cast<EquipSlotTarget>(std::clamp(o.value("slotTarget", static_cast<int>(w.itemOpts.slotTarget)), 0, static_cast<int>(EquipSlotTarget::LoadoutCross)));
			w.itemOpts.iconSize = std::clamp(o.value("iconSize", 24.0f), 10.0f, 96.0f);
			w.itemOpts.horizontalLayout = o.value("horizontalLayout", false);
			w.itemOpts.showDamage = o.value("showDamage", true);
			w.itemOpts.showMagickaCost = o.value("showMagickaCost", true);
			w.itemOpts.showChargeBar = o.value("showChargeBar", true);
			w.itemOpts.showPoison = o.value("showPoison", true);
			w.itemOpts.showAmmoCount = o.value("showAmmoCount", true);
			w.itemOpts.showSchoolTag = o.value("showSchoolTag", true);
			w.itemOpts.showWeaponType = o.value("showWeaponType", false);
			w.itemOpts.customIconPath = o.value("customIconPath", "");
		}
		if (a_j.contains("compassOpts") && a_j["compassOpts"].is_object()) {
			const auto& c = a_j["compassOpts"];
			w.compassOpts.fovDeg = std::clamp(c.value("fovDeg", w.compassOpts.fovDeg), 60.0f, 240.0f);
			w.compassOpts.showQuestMarkers = c.value("showQuestMarkers", w.compassOpts.showQuestMarkers);
			w.compassOpts.showCustomWaypoint = c.value("showCustomWaypoint", w.compassOpts.showCustomWaypoint);
			w.compassOpts.showLocations = c.value("showLocations", w.compassOpts.showLocations);
			w.compassOpts.showUndiscoveredLocations = c.value("showUndiscoveredLocations", w.compassOpts.showUndiscoveredLocations);
			w.compassOpts.showEnemies = c.value("showEnemies", w.compassOpts.showEnemies);
			w.compassOpts.showDistanceMeters = c.value("showDistanceMeters", w.compassOpts.showDistanceMeters);
			w.compassOpts.showElevationArrows = c.value("showElevationArrows", w.compassOpts.showElevationArrows);
			w.compassOpts.showFocusedObjective = c.value("showFocusedObjective", w.compassOpts.showFocusedObjective);
			w.compassOpts.maxLocationDistance = std::clamp(c.value("maxLocationDistance", w.compassOpts.maxLocationDistance), 1000.0f, 40000.0f);
			w.compassOpts.maxEnemyDistance = std::clamp(c.value("maxEnemyDistance", w.compassOpts.maxEnemyDistance), 400.0f, 8000.0f);
			w.compassOpts.iconScale = std::clamp(c.value("iconScale", w.compassOpts.iconScale), 0.5f, 2.5f);
			w.compassOpts.maxMarkers = std::clamp(c.value("maxMarkers", w.compassOpts.maxMarkers), 4, 64);
		}
		return w;
	}

	nlohmann::json PresetToJson(const HudPreset& a_p)
	{
		nlohmann::json arr = nlohmann::json::array();
		for (const auto& w : a_p.widgets) {
			arr.push_back(WidgetToJson(w));
		}
		return {
			{ "format", "EleriumUI-Preset" },
			{ "version", 3 },
			{ "name", a_p.name },
			{ "author", a_p.author },
			{ "savedAt", a_p.savedAt },
			{ "activeSkin", a_p.activeSkin },
			{ "safeZoneMarginX", RoundFloatJson(a_p.safeZoneMarginX) },
			{ "safeZoneMarginY", RoundFloatJson(a_p.safeZoneMarginY) },
			{ "vanillaHud", {
				{ "hideHealth", a_p.vanillaHud.hideHealth },
				{ "hideMagicka", a_p.vanillaHud.hideMagicka },
				{ "hideStamina", a_p.vanillaHud.hideStamina },
				{ "hideCompass", a_p.vanillaHud.hideCompass },
				{ "hideShout", a_p.vanillaHud.hideShout },
				{ "hideStealth", a_p.vanillaHud.hideStealth },
				{ "hideCrosshair", a_p.vanillaHud.hideCrosshair },
				{ "hideEnemyHealth", a_p.vanillaHud.hideEnemyHealth },
				{ "hideChargeMeters", a_p.vanillaHud.hideChargeMeters }
			}},
			{ "worldHud", WorldHudToJson(a_p.worldHud) },
			{ "widgets", std::move(arr) }
		};
	}

	HudPreset PresetFromJson(const nlohmann::json& a_j, std::string_view a_fallbackName)
	{
		HudPreset p;
		p.name = std::string(a_fallbackName);
		if (!a_j.is_object()) return p;
		p.name = a_j.value("name", p.name);
		p.author = a_j.value("author", "User");
		p.savedAt = a_j.value("savedAt", "");
		p.activeSkin = a_j.value("activeSkin", "EleriumObsidian");
		p.safeZoneMarginX = std::clamp(a_j.value("safeZoneMarginX", 0.0f), 0.0f, 0.35f);
		p.safeZoneMarginY = std::clamp(a_j.value("safeZoneMarginY", 0.0f), 0.0f, 0.35f);

		if (a_j.contains("vanillaHud") && a_j["vanillaHud"].is_object()) {
			const auto& v = a_j["vanillaHud"];
			p.vanillaHud.hideHealth = v.value("hideHealth", false);
			p.vanillaHud.hideMagicka = v.value("hideMagicka", false);
			p.vanillaHud.hideStamina = v.value("hideStamina", false);
			p.vanillaHud.hideCompass = v.value("hideCompass", false);
			p.vanillaHud.hideShout = v.value("hideShout", false);
			p.vanillaHud.hideStealth = v.value("hideStealth", false);
			p.vanillaHud.hideCrosshair = v.value("hideCrosshair", false);
			p.vanillaHud.hideEnemyHealth = v.value("hideEnemyHealth", false);
			p.vanillaHud.hideChargeMeters = v.value("hideChargeMeters", false);
		}
		if (a_j.contains("worldHud") && a_j["worldHud"].is_object()) {
			p.worldHud = WorldHudFromJson(a_j["worldHud"]);
		}
		if (a_j.contains("widgets") && a_j["widgets"].is_array()) {
			for (const auto& wj : a_j["widgets"]) {
				auto w = WidgetFromJson(wj);
				if (!w.id.empty()) {
					p.widgets.push_back(std::move(w));
				}
			}
		}
		return p;
	}
}
