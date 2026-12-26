#include "HUD/HudTypes.h"
#include "Utils/FormUtils.h"
#include "UI/Localization.h"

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
				eb.maxScale = std::max(eb.minScale, eb.maxScale);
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
		case WidgetKind::QuickSlotBar: return "Quick Slot Bar";
		case WidgetKind::EventBanner: return "Event Banner";
		}
		return "Widget";
	}

	// the same, in the UI language (WidgetKindName stays English: ids)
	const char* WidgetKindTitle(WidgetKind a_kind)
	{
		switch (a_kind) {
		case WidgetKind::HealthBar: return UI::Tr("Health Bar", "Полоса здоровья");
		case WidgetKind::MagickaBar: return UI::Tr("Magicka Bar", "Полоса магии");
		case WidgetKind::StaminaBar: return UI::Tr("Stamina Bar", "Полоса запаса сил");
		case WidgetKind::ShoutCooldown: return UI::Tr("Shout Cooldown", "Перезарядка крика");
		case WidgetKind::TargetBar: return UI::Tr("Target Bar", "Полоса цели");
		case WidgetKind::CompassStrip: return UI::Tr("Compass Strip", "Компас");
		case WidgetKind::StealthIndicator: return UI::Tr("Stealth Eye", "Глаз скрытности");
		case WidgetKind::ActiveEffectsList: return UI::Tr("Active Effects", "Активные эффекты");
		case WidgetKind::EquipmentSummary: return UI::Tr("Equipped Gear", "Экипировка");
		case WidgetKind::PlayerInfoClock: return UI::Tr("Clock / Gold / Carry", "Часы / золото / вес");
		case WidgetKind::CustomGlobalBar: return UI::Tr("Custom Global Bar", "Полоса глобальной переменной");
		case WidgetKind::PerfStats: return UI::Tr("FPS & Perf Stats", "FPS и производительность");
		case WidgetKind::ActorValueBar: return UI::Tr("ActorValue Bar (Non-Vanilla/Stat)", "Полоса ActorValue (стат / модовый)");
		case WidgetKind::SurvivalBar: return UI::Tr("Survival / Need Bar", "Выживание / потребность");
		case WidgetKind::WeaponChargeBar: return UI::Tr("Weapon Enchant Charge", "Заряд зачарования оружия");
		case WidgetKind::OxygenBar: return UI::Tr("Underwater Oxygen Bar", "Воздух под водой");
		case WidgetKind::XpProgressBar: return UI::Tr("Character XP Bar", "Опыт персонажа");
		case WidgetKind::EquipSlotWidget: return UI::Tr("Equip Slot / Diamond Cross", "Слот экипировки / ромб");
		case WidgetKind::CompanionBars: return UI::Tr("Companion / Summon Bars", "Спутники / призванные");
		case WidgetKind::BossBar: return UI::Tr("Boss Health Bar", "Здоровье босса");
		case WidgetKind::NotificationFeed: return UI::Tr("Loot / Event Feed", "Лента добычи и событий");
		case WidgetKind::ExternalPluginWidget: return UI::Tr("External Plugin Widget", "Виджет другого плагина");
		case WidgetKind::QuickSlotBar: return UI::Tr("Quick Slot Bar", "Панель быстрых слотов");
		case WidgetKind::EventBanner: return UI::Tr("Events: quests, skills, places", "События: задания, навыки, места");
		}
		return UI::Tr("Widget", "Виджет");
	}

	const char* WidgetLabel(const std::string& a_label)
	{
		static constexpr UI::TrPair kNames[] = {
			UI::TrP("Health", "Здоровье"),
			UI::TrP("Magicka", "Магия"),
			UI::TrP("Stamina", "Запас сил"),
			UI::TrP("Shout", "Крик"),
			UI::TrP("Target", "Цель"),
			UI::TrP("Compass", "Компас"),
			UI::TrP("Stealth", "Скрытность"),
			UI::TrP("Active Effects", "Активные эффекты"),
			UI::TrP("Equipped", "Снаряжение"),
			UI::TrP("Character Info", "Сведения о персонаже"),
			UI::TrP("Performance", "Производительность"),
			UI::TrP("Events", "События"),
			UI::TrP("Well Fed", "Сытость"),
			UI::TrP("Peckish", "Лёгкий голод"),
			UI::TrP("Hungry", "Голоден"),
			UI::TrP("Famished", "Сильный голод"),
			UI::TrP("Starving", "Истощение от голода"),
			UI::TrP("Warm", "Тепло"),
			UI::TrP("Chilly", "Прохладно"),
			UI::TrP("Cold", "Холодно"),
			UI::TrP("Freezing", "Мороз"),
			UI::TrP("Numb", "Окоченение"),
			UI::TrP("Rested", "Бодрость"),
			UI::TrP("Drained", "Усталость"),
			UI::TrP("Tired", "Сильная усталость"),
			UI::TrP("Exhausted", "Изнеможение"),
			UI::TrP("Quenched", "Жажды нет"),
			UI::TrP("Parched", "Жажда"),
			UI::TrP("Dehydrated", "Обезвоживание"),
			UI::TrP("Exposed", "Без защиты от холода"),
			UI::TrP("Insulated", "Утеплён"),
			UI::TrP("Cozy", "Уютно"),
			UI::TrP("Hunger", "Голод"),
			UI::TrP("Weapon Charge", "Заряд оружия"),
			UI::TrP("Oxygen", "Воздух"),
			UI::TrP("Breath", "Дыхание"),
			UI::TrP("XP Progress", "Опыт"),
			UI::TrP("Level XP", "Опыт уровня"),
			UI::TrP("Hands", "Руки"),
			UI::TrP("Loadout Cross", "Крест снаряжения"),
			UI::TrP("Companions", "Спутники"),
			UI::TrP("Boss", "Босс"),
			UI::TrP("Loot Feed", "Лента добычи"),
			UI::TrP("Quick Slots", "Быстрые слоты"),
			UI::TrP("Quick Slot Bar", "Панель быстрых слотов"),
			UI::TrP("Quiver", "Колчан"),
			UI::TrP("Magic Resist", "Сопротивление магии"),
		};
		for (const auto& n : kNames) {
			if (a_label == n.en) return n();
		}
		return a_label.c_str();
	}

	const char* AnchorPointName(AnchorPoint a_anchor)
	{
		switch (a_anchor) {
		case AnchorPoint::TopLeft: return UI::Tr("Top-Left", "Вверху слева");
		case AnchorPoint::TopCenter: return UI::Tr("Top-Center", "Вверху по центру");
		case AnchorPoint::TopRight: return UI::Tr("Top-Right", "Вверху справа");
		case AnchorPoint::MiddleLeft: return UI::Tr("Middle-Left", "Посередине слева");
		case AnchorPoint::Center: return UI::Tr("Center", "По центру");
		case AnchorPoint::MiddleRight: return UI::Tr("Middle-Right", "Посередине справа");
		case AnchorPoint::BottomLeft: return UI::Tr("Bottom-Left", "Внизу слева");
		case AnchorPoint::BottomCenter: return UI::Tr("Bottom-Center", "Внизу по центру");
		case AnchorPoint::BottomRight: return UI::Tr("Bottom-Right", "Внизу справа");
		}
		return UI::Tr("Top-Left", "Вверху слева");
	}

	const char* FillDirectionName(FillDirection a_dir)
	{
		switch (a_dir) {
		case FillDirection::LeftToRight: return UI::Tr("Left -> Right", "Слева -> направо");
		case FillDirection::RightToLeft: return UI::Tr("Right -> Left", "Справа -> налево");
		case FillDirection::CenterOut: return UI::Tr("Horizontal Center-Out", "От центра в стороны");
		case FillDirection::BottomToTop: return UI::Tr("Bottom -> Top (Vertical)", "Снизу -> вверх (вертикально)");
		case FillDirection::TopToBottom: return UI::Tr("Top -> Bottom (Vertical)", "Сверху -> вниз (вертикально)");
		case FillDirection::VerticalCenterOut: return UI::Tr("Vertical Center-Out", "От центра вверх и вниз");
		}
		return UI::Tr("Left -> Right", "Слева -> направо");
	}

	const char* BarShapeName(BarShape a_shape)
	{
		switch (a_shape) {
		case BarShape::Rounded: return UI::Tr("Rounded", "Скруглённая");
		case BarShape::Skewed: return UI::Tr("Skewed", "Скошенная");
		case BarShape::Sharp: return UI::Tr("Sharp", "Прямоугольная");
		case BarShape::Segmented: return UI::Tr("Segmented", "Сегменты");
		case BarShape::Chevron: return UI::Tr("Chevron (Tapered)", "Шеврон (сужение)");
		case BarShape::RadialRing: return UI::Tr("Radial Ring (360)", "Кольцо (360)");
		case BarShape::RadialArc: return UI::Tr("Radial Arc (240)", "Дуга (240)");
		case BarShape::Pill: return UI::Tr("Pill (Capsule)", "Капсула");
		case BarShape::Beveled: return UI::Tr("Beveled Corners", "Срезанные углы");
		case BarShape::Dots: return UI::Tr("Dots / Pips", "Точки");
		case BarShape::Line: return UI::Tr("Thin Glow Line", "Тонкая светящаяся линия");
		case BarShape::Ornate: return UI::Tr("Ornate Frame", "Узорная рамка");
		case BarShape::Orb: return UI::Tr("Orb (Globe)", "Сфера");
		default: break;
		}
		return UI::Tr("Rounded", "Скруглённая");
	}

	const char* GradientModeName(GradientMode a_mode)
	{
		switch (a_mode) {
		case GradientMode::Axis: return UI::Tr("Along the bar", "Вдоль полосы");
		case GradientMode::Solid: return UI::Tr("Solid colour", "Один цвет");
		case GradientMode::Cross: return UI::Tr("Top -> bottom (tube)", "Сверху вниз (трубка)");
		case GradientMode::ThreeStop: return UI::Tr("Three colours", "Три цвета");
		case GradientMode::ByValue: return UI::Tr("Shift with value", "Меняется со значением");
		default: break;
		}
		return UI::Tr("Along the bar", "Вдоль полосы");
	}

	const char* TextLayoutName(TextLayout a_layout)
	{
		switch (a_layout) {
		case TextLayout::None: return UI::Tr("Hidden", "Скрыт");
		case TextLayout::InsideCenter: return UI::Tr("Inside Center", "Внутри по центру");
		case TextLayout::InsideSplit: return UI::Tr("Inside Split", "Внутри по краям");
		case TextLayout::Above: return UI::Tr("Above Bar", "Над полосой");
		case TextLayout::Below: return UI::Tr("Below Bar", "Под полосой");
		case TextLayout::Left: return UI::Tr("Left of Bar", "Слева от полосы");
		case TextLayout::Right: return UI::Tr("Right of Bar", "Справа от полосы");
		}
		return UI::Tr("Inside Split", "Внутри по краям");
	}

	const char* VisibilityModeName(VisibilityMode a_mode)
	{
		switch (a_mode) {
		case VisibilityMode::Always: return UI::Tr("Always Visible", "Всегда");
		case VisibilityMode::InCombat: return UI::Tr("In Combat", "В бою");
		case VisibilityMode::WeaponDrawn: return UI::Tr("Weapon Drawn", "Оружие обнажено");
		case VisibilityMode::Sneaking: return UI::Tr("While Sneaking", "В скрытности");
		case VisibilityMode::WhenDamaged: return UI::Tr("Below 100%", "Ниже 100%");
		case VisibilityMode::HasTarget: return UI::Tr("When Target Valid", "Есть цель");
		case VisibilityMode::HasActiveEffects: return UI::Tr("When Active Effects", "Есть активные эффекты");
		case VisibilityMode::InCombatOrDamaged: return UI::Tr("Combat or Damaged", "В бою или ранен");
		case VisibilityMode::OutOfCombat: return UI::Tr("Out of Combat", "Вне боя");
		case VisibilityMode::BelowThreshold: return UI::Tr("Below Threshold %", "Ниже порога %");
		case VisibilityMode::AboveThreshold: return UI::Tr("Above Threshold %", "Выше порога %");
		case VisibilityMode::Swimming: return UI::Tr("While Swimming", "Вплавь");
		case VisibilityMode::Underwater: return UI::Tr("While Underwater", "Под водой");
		case VisibilityMode::OnMount: return UI::Tr("While Mounted", "Верхом");
		case VisibilityMode::HasBoss: return UI::Tr("When Boss Active", "Есть босс");
		case VisibilityMode::HasCompanions: return UI::Tr("When Companions Active", "Есть спутники");
		}
		return UI::Tr("Always Visible", "Всегда");
	}

	const char* DisplayModeName(DisplayMode a_mode)
	{
		switch (a_mode) {
		case DisplayMode::TextOnly: return UI::Tr("Text Only", "Только текст");
		case DisplayMode::IconOnly: return UI::Tr("Icon / Thumbnail Only", "Только иконка");
		case DisplayMode::IconAndText: return UI::Tr("Icon + Text", "Иконка + текст");
		case DisplayMode::IconTopTextBottom: return UI::Tr("Icon Top / Text Bottom", "Иконка сверху, текст снизу");
		case DisplayMode::DiamondCross: return UI::Tr("Diamond Cross (Souls)", "Ромб (как в Souls)");
		case DisplayMode::SlotSquares: return UI::Tr("Slot Squares (as quick slots)", "Квадраты (как быстрые слоты)");
		}
		return UI::Tr("Icon + Text", "Иконка + текст");
	}

	const char* EquipSlotTargetName(EquipSlotTarget a_target)
	{
		switch (a_target) {
		case EquipSlotTarget::AllSummary: return UI::Tr("All Equipped Summary", "Вся экипировка");
		case EquipSlotTarget::RightHand: return UI::Tr("Right Hand", "Правая рука");
		case EquipSlotTarget::LeftHand: return UI::Tr("Left Hand", "Левая рука");
		case EquipSlotTarget::ShoutOrPower: return UI::Tr("Shout / Power", "Крик / способность");
		case EquipSlotTarget::Ammo: return UI::Tr("Equipped Ammo", "Боеприпасы");
		case EquipSlotTarget::LoadoutCross: return UI::Tr("4-Slot Diamond Cross", "Ромб из 4 слотов");
		}
		return UI::Tr("All Equipped Summary", "Вся экипировка");
	}

	const char* DataSourceKindName(DataSourceKind a_kind)
	{
		switch (a_kind) {
		case DataSourceKind::TESGlobal: return UI::Tr("TESGlobal Variable (EDID / FormID)", "Глобальная переменная (EDID / FormID)");
		case DataSourceKind::ActorValue: return UI::Tr("ActorValue (Raw)", "ActorValue (как есть)");
		case DataSourceKind::ActorValuePctOfMax: return UI::Tr("ActorValue (% of Max)", "ActorValue (% от максимума)");
		case DataSourceKind::SurvivalPreset: return UI::Tr("Survival Mod Need Preset", "Потребность мода выживания");
		case DataSourceKind::ComputedStat: return UI::Tr("Computed Character Stat", "Вычисляемый стат персонажа");
		case DataSourceKind::InventoryItemCount: return UI::Tr("Inventory Item Count", "Число предметов в инвентаре");
		}
		return UI::Tr("TESGlobal Variable", "Глобальная переменная");
	}

	const char* SurvivalPresetName(SurvivalPreset a_preset)
	{
		switch (a_preset) {
		case SurvivalPreset::CC_Hunger: return UI::Tr("Survival Mode: Hunger", "Режим выживания: голод");
		case SurvivalPreset::CC_Cold: return UI::Tr("Survival Mode: Cold", "Режим выживания: холод");
		case SurvivalPreset::CC_Exhaustion: return UI::Tr("Survival Mode: Fatigue", "Режим выживания: усталость");
		case SurvivalPreset::SunHelm_Hunger: return UI::Tr("SunHelm: Hunger", "SunHelm: голод");
		case SurvivalPreset::SunHelm_Thirst: return UI::Tr("SunHelm: Thirst", "SunHelm: жажда");
		case SurvivalPreset::SunHelm_Fatigue: return UI::Tr("SunHelm: Fatigue", "SunHelm: усталость");
		case SurvivalPreset::SunHelm_Cold: return UI::Tr("SunHelm: Cold", "SunHelm: холод");
		case SurvivalPreset::Frostfall_Exposure: return UI::Tr("Frostfall: Exposure", "Frostfall: переохлаждение");
		case SurvivalPreset::Frostfall_Wetness: return UI::Tr("Frostfall: Wetness", "Frostfall: намокание");
		case SurvivalPreset::WarmthRating: return UI::Tr("Warmth Rating", "Рейтинг тепла");
		}
		return UI::Tr("Survival Mode: Hunger", "Режим выживания: голод");
	}

	const char* ComputedStatName(ComputedStatKind a_stat)
	{
		switch (a_stat) {
		case ComputedStatKind::EncumbrancePct: return UI::Tr("Carry Encumbrance %", "Нагрузка %");
		case ComputedStatKind::RightChargePct: return UI::Tr("Right Weapon Charge %", "Заряд правого оружия %");
		case ComputedStatKind::LeftChargePct: return UI::Tr("Left Weapon Charge %", "Заряд левого оружия %");
		case ComputedStatKind::ArmorRating: return UI::Tr("Armor Rating", "Рейтинг брони");
		case ComputedStatKind::WarmthRating: return UI::Tr("Warmth Rating", "Рейтинг тепла");
		case ComputedStatKind::DragonSouls: return UI::Tr("Dragon Souls", "Души драконов");
		case ComputedStatKind::GoldCount: return UI::Tr("Gold Septims", "Золото (септимы)");
		case ComputedStatKind::AmmoCount: return UI::Tr("Equipped Ammo Count", "Число экипированных стрел");
		case ComputedStatKind::XpPct: return UI::Tr("Character Level XP %", "Опыт уровня %");
		case ComputedStatKind::OxygenPct: return UI::Tr("Underwater Breath %", "Воздух под водой %");
		case ComputedStatKind::ActiveBuffCount: return UI::Tr("Active Timed Effects", "Временные эффекты");
		case ComputedStatKind::SpeedMult: return UI::Tr("Movement Speed %", "Скорость передвижения %");
		case ComputedStatKind::CritChance: return UI::Tr("Critical Chance %", "Шанс крита %");
		case ComputedStatKind::MagicResist: return UI::Tr("Magic Resistance %", "Сопротивление магии %");
		case ComputedStatKind::FireResist: return UI::Tr("Fire Resistance %", "Сопротивление огню %");
		case ComputedStatKind::FrostResist: return UI::Tr("Frost Resistance %", "Сопротивление холоду %");
		case ComputedStatKind::ShockResist: return UI::Tr("Shock Resistance %", "Сопротивление электричеству %");
		case ComputedStatKind::PoisonResist: return UI::Tr("Poison Resistance %", "Сопротивление ядам %");
		}
		return UI::Tr("Armor Rating", "Рейтинг брони");
	}

	const char* ValueFormatName(ValueFormat a_fmt)
	{
		switch (a_fmt) {
		case ValueFormat::Auto: return UI::Tr("Auto", "Авто");
		case ValueFormat::CurrentSlashMax: return UI::Tr("Current / Max", "Текущее / макс.");
		case ValueFormat::CurrentOnly: return UI::Tr("Current Value", "Текущее значение");
		case ValueFormat::Percent: return UI::Tr("Percent (%)", "Проценты (%)");
		case ValueFormat::StageName: return UI::Tr("Stage Label Only", "Только стадия");
		case ValueFormat::StageAndPercent: return UI::Tr("Stage + Percent", "Стадия + проценты");
		case ValueFormat::StageAndValue: return UI::Tr("Stage + Value", "Стадия + значение");
		}
		return UI::Tr("Auto", "Авто");
	}

	const char* ConditionKindName(ConditionKind a_kind)
	{
		switch (a_kind) {
		case ConditionKind::InCombat: return UI::Tr("Player In Combat", "Игрок в бою");
		case ConditionKind::WeaponDrawn: return UI::Tr("Weapon / Magic Drawn", "Оружие / магия в руках");
		case ConditionKind::Sneaking: return UI::Tr("Player Sneaking", "Игрок крадётся");
		case ConditionKind::Swimming: return UI::Tr("Player Swimming", "Игрок плывёт");
		case ConditionKind::Underwater: return UI::Tr("Player Underwater", "Игрок под водой");
		case ConditionKind::OnMount: return UI::Tr("Player On Mount", "Игрок верхом");
		case ConditionKind::Sprinting: return UI::Tr("Player Sprinting", "Игрок бежит");
		case ConditionKind::HasTarget: return UI::Tr("Has Crosshair / Combat Target", "Есть цель (прицел / бой)");
		case ConditionKind::HasBoss: return UI::Tr("Has Active Boss", "Есть босс");
		case ConditionKind::HasCompanions: return UI::Tr("Has Companions / Summons", "Есть спутники / призванные");
		case ConditionKind::HasPerk: return UI::Tr("Has Perk (EDID / FormID)", "Есть перк (EDID / FormID)");
		case ConditionKind::HasSpell: return UI::Tr("Knows Spell (EDID / FormID)", "Знает заклинание (EDID / FormID)");
		case ConditionKind::HasEquippedForm: return UI::Tr("Has Equipped Item/Spell (EDID / FormID)", "Экипирован предмет / заклинание (EDID / FormID)");
		case ConditionKind::EquippedWeaponCategory: return UI::Tr("Equipped Weapon / Hand Category", "Тип оружия в руке");
		case ConditionKind::ActorValueCompare: return UI::Tr("ActorValue Comparison", "Сравнение ActorValue");
		case ConditionKind::GlobalCompare: return UI::Tr("TESGlobal Comparison", "Сравнение глобальной переменной");
		case ConditionKind::HasKeywordOnPlayer: return UI::Tr("Player / Race Has Keyword", "У игрока / расы есть ключевое слово");
		}
		return UI::Tr("Player In Combat", "Игрок в бою");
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
		case WeaponCategory::AnyMelee: return UI::Tr("Any Melee Weapon", "Любое ближнее оружие");
		case WeaponCategory::OneHanded: return UI::Tr("One-Handed Weapon", "Одноручное оружие");
		case WeaponCategory::TwoHanded: return UI::Tr("Two-Handed Weapon", "Двуручное оружие");
		case WeaponCategory::BowOrCrossbow: return UI::Tr("Bow or Crossbow", "Лук или арбалет");
		case WeaponCategory::Spell: return UI::Tr("Equipped Spell", "Заклинание");
		case WeaponCategory::Staff: return UI::Tr("Equipped Staff", "Посох");
		case WeaponCategory::Shield: return UI::Tr("Equipped Shield", "Щит");
		case WeaponCategory::Unarmed: return UI::Tr("Unarmed", "Без оружия");
		}
		return UI::Tr("Any Melee Weapon", "Любое ближнее оружие");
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

	namespace
	{
		int SquareCount(const HudWidgetConfig& a_w)
		{
			return a_w.kind == WidgetKind::QuickSlotBar ? std::clamp(a_w.itemOpts.quickCount, 1, 20) : 4;  // hands: L R V + ammo
		}
		// the name under a square, in widget units (the renderer sizes its font in pixels)
		float SquareCaptionH(const HudWidgetConfig& a_w, float a_side)
		{
			if (!a_w.itemOpts.showNames) return 0.0f;
			const float sc = std::clamp(a_w.scale, 0.4f, 3.0f);
			const float fs = std::clamp(a_side * sc * 0.24f, 9.0f, 18.0f) * std::clamp(a_w.style.fontScale, 0.6f, 1.6f);
			return (fs + 4.0f) / sc;
		}
	}

	bool IsSlotSquares(const HudWidgetConfig& a_w) noexcept
	{
		return a_w.kind == WidgetKind::QuickSlotBar ||
		       ((a_w.kind == WidgetKind::EquipmentSummary || a_w.kind == WidgetKind::EquipSlotWidget) && a_w.itemOpts.displayMode == DisplayMode::SlotSquares);
	}

	void FitSlotSquares(HudWidgetConfig& a_w)
	{
		auto& o = a_w.itemOpts;
		o.iconSize = std::clamp(o.iconSize, 20.0f, 120.0f);
		o.slotSpacing = std::max(0.0f, o.slotSpacing);
		const int   n = SquareCount(a_w);
		const float s = o.iconSize, c = SquareCaptionH(a_w, s);
		const float along = n * s + (n - 1) * o.slotSpacing;
		if (o.vertical) {
			a_w.width = s;
			a_w.height = along + n * c;
		} else {
			a_w.width = along;
			a_w.height = s + c;
		}
	}

	void SlotSquaresFromBox(HudWidgetConfig& a_w, float a_width, float a_height, bool a_useW, bool a_useH)
	{
		auto&       o = a_w.itemOpts;
		const int   n = SquareCount(a_w);
		const float g = std::max(0.0f, o.slotSpacing), c = SquareCaptionH(a_w, o.iconSize);
		const float fromW = o.vertical ? a_width : (a_width - (n - 1) * g) / n;
		const float fromH = o.vertical ? (a_height - (n - 1) * g) / n - c : a_height - c;
		float s = o.iconSize;
		if (a_useW && !a_useH) s = fromW;
		else if (a_useH && !a_useW) s = fromH;
		else if (a_useW && a_useH) s = o.vertical ? fromH : fromW;  // a corner: along the row
		o.iconSize = std::clamp(s, 20.0f, 120.0f);
		FitSlotSquares(a_w);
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
				{ "textGap", RoundFloatJson(a_w.style.textGap) },
				{ "textInset", RoundFloatJson(a_w.style.textInset) },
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
				{ "frameTexturePath", a_w.style.frameTexturePath },
				{ "gradient", static_cast<int>(a_w.style.gradient) },
				{ "fillColorMid", ColorToJson(a_w.style.fillColorMid) },
				{ "gloss", a_w.style.gloss },
				{ "sheen", a_w.style.sheen },
				{ "glow", a_w.style.glow },
				{ "leadingEdge", a_w.style.leadingEdge },
				{ "ticks", a_w.style.ticks }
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
				{ "vertical", a_w.itemOpts.vertical },
				{ "slotSpacing", RoundFloatJson(a_w.itemOpts.slotSpacing) },
				{ "showKeys", a_w.itemOpts.showKeys },
				{ "showCounts", a_w.itemOpts.showCounts },
				{ "showEmpty", a_w.itemOpts.showEmpty },
				{ "showNames", a_w.itemOpts.showNames },
				{ "use3DIcons", a_w.itemOpts.use3DIcons },
				{ "quickFirst", a_w.itemOpts.quickFirst },
				{ "quickCount", a_w.itemOpts.quickCount },
				{ "customIconPath", a_w.itemOpts.customIconPath }
			}},
			{ "kindOpts", {
				{ "showName", a_w.kindOpts.showName },
				{ "showLevel", a_w.kindOpts.showLevel },
				{ "recolorFriendly", a_w.kindOpts.recolorFriendly },
				{ "showCooldown", a_w.kindOpts.showCooldown },
				{ "showStateText", a_w.kindOpts.showStateText },
				{ "showTime", a_w.kindOpts.showTime },
				{ "showGold", a_w.kindOpts.showGold },
				{ "showWeight", a_w.kindOpts.showWeight },
				{ "showDate", a_w.kindOpts.showDate },
				{ "maxRows", a_w.kindOpts.maxRows },
				{ "newestFirst", a_w.kindOpts.newestFirst },
				{ "evQuests", a_w.kindOpts.evQuests },
				{ "evSkills", a_w.kindOpts.evSkills },
				{ "evWords", a_w.kindOpts.evWords },
				{ "evPlaces", a_w.kindOpts.evPlaces },
				{ "evSeconds", RoundFloatJson(a_w.kindOpts.evSeconds) },
				{ "showIcons", a_w.kindOpts.showIcons },
				{ "showSummons", a_w.kindOpts.showSummons },
				{ "rowSpacing", RoundFloatJson(a_w.kindOpts.rowSpacing) }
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
				{ "maxMarkers", a_w.compassOpts.maxMarkers },
				{ "markerSet", a_w.compassOpts.markerSet },
				{ "markers", [&]() {
					nlohmann::json arr = nlohmann::json::array();
					for (const auto& lk : a_w.compassOpts.looks) {
						arr.push_back({ { "icon", lk.icon }, { "tint", lk.tint }, { "useTint", lk.useTint }, { "scale", RoundFloatJson(lk.scale) }, { "hidden", lk.hidden } });
					}
					return arr;
				}() }
			}}
		};
	}

	HudWidgetConfig WidgetFromJson(const nlohmann::json& a_j)
	{
		HudWidgetConfig w;
		if (!a_j.is_object()) return w;
		w.id = a_j.value("id", "");
		w.label = a_j.value("label", "Widget");
		w.kind = static_cast<WidgetKind>(std::clamp(a_j.value("kind", 0), 0, static_cast<int>(WidgetKind::EventBanner)));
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
		w.barShape = static_cast<BarShape>(std::clamp(a_j.value("barShape", 0), 0, static_cast<int>(BarShape::COUNT) - 1));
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
			w.visibility.maxOpacity = std::max(w.visibility.minOpacity, w.visibility.maxOpacity);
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
			w.style.textGap = std::clamp(s.value("textGap", -1.0f), -1.0f, 80.0f);
			w.style.textInset = std::clamp(s.value("textInset", -1.0f), -1.0f, 80.0f);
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
			w.style.gradient = static_cast<GradientMode>(std::clamp(s.value("gradient", 0), 0, static_cast<int>(GradientMode::COUNT) - 1));
			w.style.fillColorMid = ColorFromJson(s.value("fillColorMid", nlohmann::json{}), w.style.fillColorMid);
			w.style.gloss = s.value("gloss", false);
			w.style.sheen = s.value("sheen", false);
			w.style.glow = s.value("glow", false);
			w.style.leadingEdge = s.value("leadingEdge", false);
			w.style.ticks = s.value("ticks", false);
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
			w.itemOpts.displayMode = static_cast<DisplayMode>(std::clamp(o.value("displayMode", static_cast<int>(w.itemOpts.displayMode)), 0, static_cast<int>(DisplayMode::SlotSquares)));
			w.itemOpts.slotTarget = static_cast<EquipSlotTarget>(std::clamp(o.value("slotTarget", static_cast<int>(w.itemOpts.slotTarget)), 0, static_cast<int>(EquipSlotTarget::LoadoutCross)));
			w.itemOpts.iconSize = std::clamp(o.value("iconSize", 24.0f), 10.0f, 120.0f);  // Studio's slot squares go to 120
			w.itemOpts.horizontalLayout = o.value("horizontalLayout", false);
			w.itemOpts.showDamage = o.value("showDamage", true);
			w.itemOpts.showMagickaCost = o.value("showMagickaCost", true);
			w.itemOpts.showChargeBar = o.value("showChargeBar", true);
			w.itemOpts.showPoison = o.value("showPoison", true);
			w.itemOpts.showAmmoCount = o.value("showAmmoCount", true);
			w.itemOpts.showSchoolTag = o.value("showSchoolTag", true);
			w.itemOpts.showWeaponType = o.value("showWeaponType", false);
			w.itemOpts.vertical = o.value("vertical", false);
			w.itemOpts.slotSpacing = std::clamp(o.value("slotSpacing", 4.0f), 0.0f, 40.0f);
			w.itemOpts.showKeys = o.value("showKeys", true);
			w.itemOpts.showCounts = o.value("showCounts", true);
			w.itemOpts.showEmpty = o.value("showEmpty", true);
			w.itemOpts.showNames = o.value("showNames", false);
			w.itemOpts.use3DIcons = o.value("use3DIcons", true);
			w.itemOpts.quickFirst = std::clamp(o.value("quickFirst", 0), 0, 19);
			w.itemOpts.quickCount = std::clamp(o.value("quickCount", 10), 1, 20);
			w.itemOpts.customIconPath = o.value("customIconPath", "");
		}
		if (a_j.contains("kindOpts") && a_j["kindOpts"].is_object()) {
			const auto& k = a_j["kindOpts"];
			auto& o = w.kindOpts;
			o.showName = k.value("showName", true);
			o.showLevel = k.value("showLevel", true);
			o.recolorFriendly = k.value("recolorFriendly", true);
			o.showCooldown = k.value("showCooldown", true);
			o.showStateText = k.value("showStateText", true);
			o.showTime = k.value("showTime", true);
			o.showGold = k.value("showGold", true);
			o.showWeight = k.value("showWeight", true);
			o.showDate = k.value("showDate", true);
			o.maxRows = std::clamp(k.value("maxRows", 0), 0, 20);
			o.newestFirst = k.value("newestFirst", true);
			o.evQuests = k.value("evQuests", true);
			o.evSkills = k.value("evSkills", true);
			o.evWords = k.value("evWords", true);
			o.evPlaces = k.value("evPlaces", true);
			o.evSeconds = std::clamp(k.value("evSeconds", 0.0f), 0.0f, 20.0f);
			o.showIcons = k.value("showIcons", true);
			o.showSummons = k.value("showSummons", true);
			o.rowSpacing = std::clamp(k.value("rowSpacing", -1.0f), -1.0f, 40.0f);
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
			if (c.contains("markerSet") && c["markerSet"].is_string()) w.compassOpts.markerSet = c["markerSet"].get<std::string>();
			if (c.contains("markers") && c["markers"].is_array()) {
				const auto& arr = c["markers"];
				for (std::size_t i = 0; i < arr.size() && i < w.compassOpts.looks.size(); ++i) {
					const auto& m = arr[i];
					if (!m.is_object()) continue;
					auto& lk = w.compassOpts.looks[i];
					if (m.contains("icon") && m["icon"].is_string()) lk.icon = m["icon"].get<std::string>();
					if (m.contains("tint") && m["tint"].is_array() && m["tint"].size() == 4) {
						for (std::size_t k = 0; k < 4; ++k) {
							if (m["tint"][k].is_number()) lk.tint[k] = std::clamp(m["tint"][k].get<float>(), 0.0f, 1.0f);
						}
					}
					if (m.contains("useTint") && m["useTint"].is_boolean()) lk.useTint = m["useTint"].get<bool>();
					if (m.contains("scale") && m["scale"].is_number()) lk.scale = std::clamp(m["scale"].get<float>(), 0.3f, 3.0f);
					if (m.contains("hidden") && m["hidden"].is_boolean()) lk.hidden = m["hidden"].get<bool>();
				}
			}
		}
		return w;
	}

	nlohmann::json PresetToJson(const HudPreset& a_p)
	{
		nlohmann::json arr = nlohmann::json::array();
		for (const auto& w : a_p.widgets) {
			arr.push_back(WidgetToJson(w));
		}
		nlohmann::json out = {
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
				{ "hideChargeMeters", a_p.vanillaHud.hideChargeMeters },
				{ "hideActivatePrompt", a_p.vanillaHud.hideActivatePrompt },
				{ "hideSubtitles", a_p.vanillaHud.hideSubtitles },
				{ "hideNotifications", a_p.vanillaHud.hideNotifications },
				{ "hideQuestUpdates", a_p.vanillaHud.hideQuestUpdates },
				{ "hideLevelMeter", a_p.vanillaHud.hideLevelMeter },
				{ "hideLocationName", a_p.vanillaHud.hideLocationName },
				{ "hideArrowCount", a_p.vanillaHud.hideArrowCount },
				{ "hideQuestMarker", a_p.vanillaHud.hideQuestMarker },
				// what of other mods is hidden or moved is the player's, not the preset's: HudLayoutEngine keeps it apart
				{ "hideTutorials", a_p.vanillaHud.hideTutorials }
			}},
			{ "worldHud", WorldHudToJson(a_p.worldHud) },
			{ "tweenMenu", TweenLayoutToJson(a_p.tween) },
			{ "sleepWait", SleepWaitLayoutToJson(a_p.sleepWait) },
			{ "widgets", std::move(arr) }
		};
		if (a_p.stock) out["stock"] = true;
		if (!a_p.basedOn.empty()) out["basedOn"] = a_p.basedOn;
		return out;
	}

	nlohmann::json TweenLayoutToJson(const TweenLayout& a_t)
	{
		nlohmann::json entries = nlohmann::json::array();
		for (const auto& e : a_t.entries) {
			entries.push_back({ { "id", e.id }, { "category", e.category }, { "order", e.order }, { "hidden", e.hidden } });
		}
		return {
			{ "style", a_t.style == 1 ? "column" : "cross" },
			{ "scale", a_t.scale },
			{ "offsetX", a_t.offsetX },
			{ "offsetY", a_t.offsetY },
			{ "spread", a_t.spread },
			{ "names", { { "top", a_t.names[0] }, { "left", a_t.names[1] }, { "right", a_t.names[2] }, { "bottom", a_t.names[3] } } },
			{ "entries", std::move(entries) }
		};
	}

	nlohmann::json SleepWaitLayoutToJson(const SleepWaitLayout& a_s)
	{
		static constexpr const char* kStyles[4] = { "band", "dial24", "dial12", "compact" };
		return {
			{ "style", kStyles[std::clamp(a_s.style, 0, 3)] },
			{ "scale", a_s.scale },
			{ "offsetX", a_s.offsetX },
			{ "offsetY", a_s.offsetY },
			{ "showDate", a_s.showDate },
			{ "showQuick", a_s.showQuick },
			{ "showEnd", a_s.showEnd },
			{ "dayNight", a_s.dayNight },
			{ "allNumbers", a_s.allNumbers },
			{ "timeFormat", a_s.timeFormat == 1 ? "24h" : a_s.timeFormat == 2 ? "12h" : "auto" }
		};
	}

	SleepWaitLayout SleepWaitLayoutFromJson(const nlohmann::json& a_j)
	{
		SleepWaitLayout s;
		if (!a_j.is_object()) return s;
		const auto st = a_j.value("style", std::string("band"));
		s.style = st == "dial24" ? 1 : st == "dial12" ? 2 : st == "compact" ? 3 : 0;
		s.scale = std::clamp(a_j.value("scale", 1.0f), 0.5f, 2.0f);
		s.offsetX = std::clamp(a_j.value("offsetX", 0.0f), -0.45f, 0.45f);
		s.offsetY = std::clamp(a_j.value("offsetY", 0.0f), -0.45f, 0.45f);
		s.showDate = a_j.value("showDate", true);
		s.showQuick = a_j.value("showQuick", true);
		s.showEnd = a_j.value("showEnd", true);
		s.dayNight = a_j.value("dayNight", true);
		s.allNumbers = a_j.value("allNumbers", false);
		{
			const auto tf = a_j.value("timeFormat", std::string("auto"));
			s.timeFormat = tf == "24h" ? 1 : tf == "12h" ? 2 : 0;
		}
		return s;
	}

	TweenLayout TweenLayoutFromJson(const nlohmann::json& a_j)
	{
		TweenLayout t;
		if (!a_j.is_object()) return t;
		t.style = a_j.value("style", std::string("cross")) == "column" ? 1 : 0;
		t.scale = std::clamp(a_j.value("scale", 1.0f), 0.5f, 2.0f);
		t.offsetX = std::clamp(a_j.value("offsetX", 0.0f), -0.45f, 0.45f);
		t.offsetY = std::clamp(a_j.value("offsetY", 0.0f), -0.45f, 0.45f);
		t.spread = std::clamp(a_j.value("spread", 1.0f), 0.5f, 1.8f);
		if (a_j.contains("names") && a_j["names"].is_object()) {
			const auto& n = a_j["names"];
			const char* keys[4] = { "top", "left", "right", "bottom" };
			for (int i = 0; i < 4; ++i) t.names[static_cast<std::size_t>(i)] = n.value(keys[i], std::string{});
		}
		if (a_j.contains("entries") && a_j["entries"].is_array()) {
			for (const auto& e : a_j["entries"]) {
				if (!e.is_object() || !e.contains("id") || !e["id"].is_string()) continue;
				TweenEntryConfig c;
				c.id = e["id"].get<std::string>();
				c.category = std::clamp(e.value("category", 0), 0, 3);
				c.order = e.value("order", 0);
				c.hidden = e.value("hidden", false);
				t.entries.push_back(std::move(c));
			}
		}
		return t;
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
		p.stock = a_j.value("stock", false);
		p.basedOn = a_j.value("basedOn", "");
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
			p.vanillaHud.hideActivatePrompt = v.value("hideActivatePrompt", false);
			p.vanillaHud.hideSubtitles = v.value("hideSubtitles", false);
			p.vanillaHud.hideNotifications = v.value("hideNotifications", false);
			p.vanillaHud.hideQuestUpdates = v.value("hideQuestUpdates", false);
			p.vanillaHud.hideLevelMeter = v.value("hideLevelMeter", false);
			p.vanillaHud.hideLocationName = v.value("hideLocationName", false);
			p.vanillaHud.hideArrowCount = v.value("hideArrowCount", false);
			p.vanillaHud.hideQuestMarker = v.value("hideQuestMarker", false);
			p.vanillaHud.hideTutorials = v.value("hideTutorials", false);
			if (v.contains("hiddenExternal") && v["hiddenExternal"].is_array()) {
				for (const auto& e : v["hiddenExternal"]) {
					if (!e.is_string()) continue;
					auto key = e.get<std::string>();
					if (std::ranges::find(p.vanillaHud.hiddenExternal, key) == p.vanillaHud.hiddenExternal.end()) p.vanillaHud.hiddenExternal.push_back(std::move(key));
				}
			}
			if (v.contains("movedExternal") && v["movedExternal"].is_array()) {
				for (const auto& e : v["movedExternal"]) {
					if (!e.is_object() || !e.contains("key") || !e["key"].is_string()) continue;
					ExternalTransform t;
					t.key = e["key"].get<std::string>();
					t.x = std::clamp(e.value("x", 0.0f), -1.0f, 1.0f);
					t.y = std::clamp(e.value("y", 0.0f), -1.0f, 1.0f);
					t.scale = std::clamp(e.value("scale", 1.0f), 0.2f, 4.0f);
					p.vanillaHud.movedExternal.push_back(std::move(t));
				}
			}
		}
		if (a_j.contains("worldHud") && a_j["worldHud"].is_object()) {
			p.worldHud = WorldHudFromJson(a_j["worldHud"]);
		}
		if (a_j.contains("sleepWait") && a_j["sleepWait"].is_object()) {
			p.sleepWait = SleepWaitLayoutFromJson(a_j["sleepWait"]);
		}
		if (a_j.contains("tweenMenu") && a_j["tweenMenu"].is_object()) {
			p.tween = TweenLayoutFromJson(a_j["tweenMenu"]);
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
