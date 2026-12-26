#include "HUD/HudLayoutEngine.h"
#include "Core/Config.h"
#include "Game/DataBindingProvider.h"
#include "Game/ProfileAutoSwitcher.h"
#include "HUD/SkinManager.h"
#include "HUD/TextureManager.h"
#include "UI/Localization.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"

namespace Elerium::HUD
{
	namespace
	{
		constexpr std::size_t kMaxUndoDepth = 64;
	}

	HudLayoutEngine* HudLayoutEngine::GetSingleton()
	{
		static HudLayoutEngine instance;
		return &instance;
	}

	std::filesystem::path HudLayoutEngine::GetPresetsDirectory()
	{
		return UserFiles::ModRoot() / "Presets";
	}

	HudWidgetConfig HudLayoutEngine::CreateDefaultWidget(
		WidgetKind       a_kind,
		std::string_view a_id,
		std::string_view a_label,
		int              a_zOrder)
	{
		HudWidgetConfig w;
		w.id = std::string(a_id);
		w.label = std::string(a_label);
		w.kind = a_kind;
		w.zOrder = a_zOrder;
		w.enabled = true;

		switch (a_kind) {
		case WidgetKind::HealthBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -98.0f;
			w.width = 270.0f;
			w.height = 19.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.88f, 0.18f, 0.22f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.58f, 0.09f, 0.14f, 1.0f);
			w.style.pulseWhenLow = true;
			break;
		case WidgetKind::MagickaBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -68.0f;
			w.width = 235.0f;
			w.height = 17.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.20f, 0.56f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.11f, 0.30f, 0.68f, 1.0f);
			w.style.pulseWhenLow = true;
			break;
		case WidgetKind::StaminaBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -39.0f;
			w.width = 235.0f;
			w.height = 17.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.22f, 0.82f, 0.44f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.11f, 0.52f, 0.24f, 1.0f);
			w.style.pulseWhenLow = true;
			break;
		case WidgetKind::ShoutCooldown:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -126.0f;
			w.width = 220.0f;
			w.height = 14.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.28f, 0.88f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.14f, 0.55f, 0.78f, 1.0f);
			w.style.enablePhantom = false;
			w.visibility.mode = VisibilityMode::WhenDamaged;
			break;
		case WidgetKind::TargetBar:
			w.anchor = AnchorPoint::TopCenter;
			w.offsetX = 0.0f;
			w.offsetY = 82.0f;
			w.width = 360.0f;
			w.height = 20.0f;
			w.barShape = BarShape::Rounded;
			w.style.rounding = 4.0f;
			w.style.fillColorStart = ImVec4(0.88f, 0.22f, 0.22f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.56f, 0.10f, 0.14f, 1.0f);
			w.textLayout = TextLayout::InsideSplit;
			w.visibility.mode = VisibilityMode::HasTarget;
			break;
		case WidgetKind::CompassStrip:
			w.anchor = AnchorPoint::TopCenter;
			w.offsetX = 0.0f;
			w.offsetY = 22.0f;
			w.width = 440.0f;
			w.height = 42.0f;
			w.textLayout = TextLayout::InsideCenter;
			w.style.fillColorStart = ImVec4(0.22f, 0.80f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.96f, 0.66f, 0.22f, 1.0f);
			break;
		case WidgetKind::StealthIndicator:
			w.anchor = AnchorPoint::Center;
			w.offsetX = 0.0f;
			w.offsetY = 72.0f;
			w.width = 160.0f;
			w.height = 22.0f;
			w.textLayout = TextLayout::InsideCenter;
			w.style.fillColorStart = ImVec4(0.28f, 0.85f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.95f, 0.28f, 0.26f, 1.0f);
			w.visibility.mode = VisibilityMode::Sneaking;
			break;
		case WidgetKind::ActiveEffectsList:
			w.anchor = AnchorPoint::TopRight;
			w.offsetX = -26.0f;
			w.offsetY = 24.0f;
			w.width = 230.0f;
			w.height = 180.0f;
			w.style.fillColorStart = ImVec4(0.24f, 0.82f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.94f, 0.34f, 0.30f, 1.0f);
			w.itemOpts.displayMode = DisplayMode::IconAndText;
			w.itemOpts.iconSize = 18.0f;
			w.visibility.mode = VisibilityMode::HasActiveEffects;
			break;
		case WidgetKind::EquipmentSummary:
			w.anchor = AnchorPoint::BottomRight;
			w.offsetX = -28.0f;
			w.offsetY = -36.0f;
			w.width = 276.0f;
			w.height = 104.0f;
			w.style.fillColorStart = ImVec4(0.24f, 0.82f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.96f, 0.66f, 0.22f, 1.0f);
			w.itemOpts.displayMode = DisplayMode::IconAndText;
			w.itemOpts.slotTarget = EquipSlotTarget::AllSummary;
			w.itemOpts.iconSize = 22.0f;
			w.visibility.mode = VisibilityMode::WeaponDrawn;
			break;
		case WidgetKind::PlayerInfoClock:
			w.anchor = AnchorPoint::TopLeft;
			w.offsetX = 28.0f;
			w.offsetY = 24.0f;
			w.width = 240.0f;
			w.height = 68.0f;
			w.style.fillColorStart = ImVec4(0.96f, 0.72f, 0.26f, 1.0f);
			break;
		case WidgetKind::CustomGlobalBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -152.0f;
			w.width = 220.0f;
			w.height = 14.0f;
			w.style.fillColorStart = ImVec4(0.96f, 0.66f, 0.22f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.75f, 0.38f, 0.10f, 1.0f);
			w.customGlobalEdid = "TimeScale";
			w.customMin = 0.0f;
			w.customMax = 40.0f;
			w.dataBinding.sourceKind = DataSourceKind::TESGlobal;
			w.dataBinding.globalEdid = "TimeScale";
			w.dataBinding.minVal = 0.0f;
			w.dataBinding.maxVal = 40.0f;
			break;
		case WidgetKind::PerfStats:
			w.anchor = AnchorPoint::TopLeft;
			w.offsetX = 28.0f;
			w.offsetY = 102.0f;
			w.width = 260.0f;
			w.height = 56.0f;
			w.enabled = false;
			w.style.fillColorStart = ImVec4(0.34f, 0.85f, 0.52f, 1.0f);
			break;
		case WidgetKind::ActorValueBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -176.0f;
			w.width = 220.0f;
			w.height = 15.0f;
			w.style.fillColorStart = ImVec4(0.40f, 0.82f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.18f, 0.48f, 0.76f, 1.0f);
			w.dataBinding.sourceKind = DataSourceKind::ActorValue;
			w.dataBinding.actorValueId = static_cast<std::uint32_t>(RE::ActorValue::kDamageResist);
			w.dataBinding.minVal = 0.0f;
			w.dataBinding.maxVal = 600.0f;
			break;
		case WidgetKind::SurvivalBar:
			w.anchor = AnchorPoint::TopLeft;
			w.offsetX = 28.0f;
			w.offsetY = 104.0f;
			w.width = 210.0f;
			w.height = 16.0f;
			w.style.fillColorStart = ImVec4(0.96f, 0.70f, 0.24f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.84f, 0.30f, 0.16f, 1.0f);
			w.style.enablePhantom = false;
			w.dataBinding.sourceKind = DataSourceKind::SurvivalPreset;
			w.dataBinding.survivalPreset = SurvivalPreset::CC_Hunger;
			w.dataBinding.minVal = 0.0f;
			w.dataBinding.maxVal = 1000.0f;
			w.dataBinding.valueFormat = ValueFormat::StageAndPercent;
			w.dataBinding.stages = Game::DataBindingProvider::GetDefaultStagesForSurvival(SurvivalPreset::CC_Hunger);
			break;
		case WidgetKind::WeaponChargeBar:
			w.anchor = AnchorPoint::BottomRight;
			w.offsetX = -28.0f;
			w.offsetY = -148.0f;
			w.width = 190.0f;
			w.height = 12.0f;
			w.style.fillColorStart = ImVec4(0.54f, 0.74f, 1.00f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.30f, 0.42f, 0.88f, 1.0f);
			w.style.enablePhantom = false;
			w.dataBinding.sourceKind = DataSourceKind::ComputedStat;
			w.dataBinding.computedStat = ComputedStatKind::RightChargePct;
			w.dataBinding.maxVal = 1000.0f;
			w.visibility.mode = VisibilityMode::WeaponDrawn;
			break;
		case WidgetKind::OxygenBar:
			w.anchor = AnchorPoint::Center;
			w.offsetX = 0.0f;
			w.offsetY = 108.0f;
			w.width = 220.0f;
			w.height = 12.0f;
			w.style.fillColorStart = ImVec4(0.32f, 0.88f, 0.98f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.14f, 0.56f, 0.88f, 1.0f);
			w.visibility.mode = VisibilityMode::Underwater;
			break;
		case WidgetKind::XpProgressBar:
			w.anchor = AnchorPoint::TopLeft;
			w.offsetX = 28.0f;
			w.offsetY = 126.0f;
			w.width = 210.0f;
			w.height = 11.0f;
			w.style.fillColorStart = ImVec4(0.96f, 0.82f, 0.30f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.76f, 0.52f, 0.14f, 1.0f);
			w.style.enablePhantom = false;
			break;
		case WidgetKind::EquipSlotWidget:
			w.anchor = AnchorPoint::BottomRight;
			w.offsetX = -32.0f;
			w.offsetY = -36.0f;
			w.width = 176.0f;
			w.height = 176.0f;
			w.itemOpts.displayMode = DisplayMode::DiamondCross;
			w.itemOpts.slotTarget = EquipSlotTarget::LoadoutCross;
			w.itemOpts.iconSize = 36.0f;
			break;
		case WidgetKind::CompanionBars:
			w.anchor = AnchorPoint::MiddleLeft;
			w.offsetX = 28.0f;
			w.offsetY = -80.0f;
			w.width = 215.0f;
			w.height = 130.0f;
			w.style.fillColorStart = ImVec4(0.30f, 0.84f, 0.52f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.16f, 0.54f, 0.32f, 1.0f);
			w.visibility.mode = VisibilityMode::HasCompanions;
			break;
		case WidgetKind::BossBar:
			w.anchor = AnchorPoint::BottomCenter;
			w.offsetX = 0.0f;
			w.offsetY = -115.0f;
			w.width = 560.0f;
			w.height = 24.0f;
			w.barShape = BarShape::Chevron;
			w.style.fillColorStart = ImVec4(0.94f, 0.20f, 0.22f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.56f, 0.08f, 0.12f, 1.0f);
			w.style.borderColor = ImVec4(0.96f, 0.74f, 0.26f, 0.90f);
			w.textLayout = TextLayout::Above;
			w.visibility.mode = VisibilityMode::HasBoss;
			break;
		case WidgetKind::NotificationFeed:
			w.anchor = AnchorPoint::MiddleRight;
			w.offsetX = -26.0f;
			w.offsetY = 60.0f;
			w.width = 260.0f;
			w.height = 170.0f;
			w.style.fillColorStart = ImVec4(0.24f, 0.82f, 0.96f, 1.0f);
			break;
		case WidgetKind::EventBanner:
			w.anchor = AnchorPoint::TopCenter;
			w.offsetX = 0.0f;
			w.offsetY = 170.0f;
			w.width = 520.0f;
			w.height = 84.0f;
			w.style.borderThickness = 1.0f;
			break;
		case WidgetKind::QuickSlotBar:
			w.anchor = AnchorPoint::BottomCenter;
			w.offsetX = 0.0f;
			w.offsetY = -150.0f;
			w.itemOpts.displayMode = DisplayMode::SlotSquares;
			w.itemOpts.iconSize = 46.0f;
			w.itemOpts.slotSpacing = 5.0f;
			w.itemOpts.quickCount = 10;
			w.width = 10 * 46.0f + 9 * 5.0f;
			w.height = 46.0f;
			w.style.bgColor = ImVec4(0.03f, 0.03f, 0.03f, 0.72f);
			w.style.borderColor = ImVec4(0.75f, 0.72f, 0.66f, 0.85f);
			w.style.textColor = ImVec4(0.93f, 0.92f, 0.88f, 1.0f);
			break;
		case WidgetKind::ExternalPluginWidget:
			w.anchor = AnchorPoint::MiddleLeft;
			w.offsetX = 32.0f;
			w.offsetY = -120.0f;
			w.width = 220.0f;
			w.height = 18.0f;
			w.style.fillColorStart = ImVec4(0.42f, 0.74f, 1.00f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.22f, 0.44f, 0.88f, 1.0f);
			w.externalPlugin = "EleriumDemo";
			w.externalKey = "arcane_resonance";
			break;
		}
		return w;
	}

	HudPreset HudLayoutEngine::CreateDefaultPreset()
	{
		HudPreset p;
		p.name = "EleriumDefault";
		p.author = "Elerium UI";
		p.activeSkin = "EleriumObsidian";
		p.savedAt = FormUtils::FormatTimestampNow();
		p.widgets = {
			CreateDefaultWidget(WidgetKind::HealthBar, "player_hp", "Health", 10),
			CreateDefaultWidget(WidgetKind::MagickaBar, "player_mp", "Magicka", 11),
			CreateDefaultWidget(WidgetKind::StaminaBar, "player_sp", "Stamina", 12),
			CreateDefaultWidget(WidgetKind::ShoutCooldown, "player_shout", "Shout", 13),
			CreateDefaultWidget(WidgetKind::OxygenBar, "player_oxygen", "Breath", 14),
			CreateDefaultWidget(WidgetKind::CompassStrip, "compass_main", "Compass", 20),
			CreateDefaultWidget(WidgetKind::TargetBar, "target_bar", "Target", 25),
			CreateDefaultWidget(WidgetKind::BossBar, "boss_bar", "Boss", 26),
			CreateDefaultWidget(WidgetKind::StealthIndicator, "stealth_eye", "Stealth", 30),
			CreateDefaultWidget(WidgetKind::ActiveEffectsList, "active_effects", "Active Effects", 35),
			CreateDefaultWidget(WidgetKind::EquipmentSummary, "equipped_gear", "Equipped", 40),
			CreateDefaultWidget(WidgetKind::PlayerInfoClock, "info_clock", "Character Info", 45),
			CreateDefaultWidget(WidgetKind::CompanionBars, "companions", "Companions", 46),
			CreateDefaultWidget(WidgetKind::NotificationFeed, "loot_feed", "Loot Feed", 47),
			CreateDefaultWidget(WidgetKind::PerfStats, "perf_stats", "Performance", 50)
		};
		// the same warm look as the inventory and every Elerium window
		for (const auto& s : SkinManager::BuildInSkins()) {
			if (s.name == "EleriumHearth") {
				SkinManager::GetSingleton()->ApplySkinToPreset(p, s);
				break;
			}
		}
		return p;
	}

	HudPreset HudLayoutEngine::CreateMinimalistCenterPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "MinimalistCenter";
		p.activeSkin = "UntarnishedMinimal";
		p.vanillaHud.hideHealth = true;
		p.vanillaHud.hideMagicka = true;
		p.vanillaHud.hideStamina = true;
		p.vanillaHud.hideCompass = true;
		p.vanillaHud.hideStealth = true;

		for (auto& w : p.widgets) {
			w.barShape = BarShape::Sharp;
			w.style.skewDeg = 0.0f;
			w.style.rounding = 2.0f;
			if (w.kind == WidgetKind::HealthBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 0.0f;
				w.offsetY = -66.0f;
				w.width = 280.0f;
				w.height = 12.0f;
				w.fillDir = FillDirection::CenterOut;
				w.visibility.mode = VisibilityMode::InCombatOrDamaged;
			} else if (w.kind == WidgetKind::MagickaBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = -148.0f;
				w.offsetY = -44.0f;
				w.width = 210.0f;
				w.height = 10.0f;
				w.fillDir = FillDirection::RightToLeft;
				w.visibility.mode = VisibilityMode::InCombatOrDamaged;
			} else if (w.kind == WidgetKind::StaminaBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 148.0f;
				w.offsetY = -44.0f;
				w.width = 210.0f;
				w.height = 10.0f;
				w.visibility.mode = VisibilityMode::InCombatOrDamaged;
			} else if (w.kind == WidgetKind::ShoutCooldown) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 0.0f;
				w.offsetY = -24.0f;
				w.width = 180.0f;
				w.height = 8.0f;
			} else if (w.kind == WidgetKind::PlayerInfoClock || w.kind == WidgetKind::EquipmentSummary) {
				w.visibility.mode = VisibilityMode::WeaponDrawn;
			}
		}
		return p;
	}

	HudPreset HudLayoutEngine::CreateUltrawideSafePreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "UltrawideSafe";
		p.safeZoneMarginX = 0.14f;
		p.safeZoneMarginY = 0.03f;
		return p;
	}

	HudPreset HudLayoutEngine::CreateVerticalSidebarsPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "VerticalSidebars";
		p.activeSkin = "EleriumObsidian";
		p.vanillaHud.hideHealth = true;
		p.vanillaHud.hideMagicka = true;
		p.vanillaHud.hideStamina = true;
		p.vanillaHud.hideShout = true;
		p.vanillaHud.hideEnemyHealth = true;

		for (auto& w : p.widgets) {
			if (w.kind == WidgetKind::HealthBar) {
				w.anchor = AnchorPoint::MiddleLeft;
				w.offsetX = 28.0f;
				w.offsetY = 0.0f;
				w.width = 18.0f;
				w.height = 250.0f;
				w.fillDir = FillDirection::BottomToTop;
				w.barShape = BarShape::Rounded;
				w.textLayout = TextLayout::Below;
			} else if (w.kind == WidgetKind::MagickaBar) {
				w.anchor = AnchorPoint::MiddleLeft;
				w.offsetX = 56.0f;
				w.offsetY = 14.0f;
				w.width = 14.0f;
				w.height = 220.0f;
				w.fillDir = FillDirection::BottomToTop;
				w.barShape = BarShape::Rounded;
				w.textLayout = TextLayout::None;
			} else if (w.kind == WidgetKind::StaminaBar) {
				w.anchor = AnchorPoint::MiddleLeft;
				w.offsetX = 78.0f;
				w.offsetY = 14.0f;
				w.width = 14.0f;
				w.height = 220.0f;
				w.fillDir = FillDirection::BottomToTop;
				w.barShape = BarShape::Rounded;
				w.textLayout = TextLayout::None;
			} else if (w.kind == WidgetKind::ShoutCooldown) {
				w.anchor = AnchorPoint::BottomLeft;
				w.offsetX = 32.0f;
				w.offsetY = -36.0f;
				w.width = 76.0f;
				w.height = 76.0f;
				w.barShape = BarShape::RadialRing;
				w.textLayout = TextLayout::InsideCenter;
				w.visibility.mode = VisibilityMode::Always;
			} else if (w.kind == WidgetKind::EquipmentSummary) {
				w.kind = WidgetKind::EquipSlotWidget;
				w.width = 168.0f;
				w.height = 168.0f;
				w.itemOpts.displayMode = DisplayMode::DiamondCross;
				w.itemOpts.slotTarget = EquipSlotTarget::LoadoutCross;
				w.itemOpts.iconSize = 34.0f;
				w.visibility.mode = VisibilityMode::Always;
			}
		}
		return p;
	}

	HudPreset HudLayoutEngine::CreateMageArcanePreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "MageArcane";
		p.activeSkin = "ArcaneSegmented";
		p.vanillaHud.hideHealth = true;
		p.vanillaHud.hideMagicka = true;
		p.vanillaHud.hideStamina = true;
		p.vanillaHud.hideCompass = true;
		p.vanillaHud.hideEnemyHealth = true;

		for (auto& w : p.widgets) {
			if (w.kind == WidgetKind::MagickaBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 0.0f;
				w.offsetY = -88.0f;
				w.width = 340.0f;
				w.height = 18.0f;
				w.fillDir = FillDirection::CenterOut;
				w.barShape = BarShape::Segmented;
				w.style.segments = 12;
				w.style.fillColorStart = ImVec4(0.24f, 0.68f, 1.00f, 1.0f);
				w.style.fillColorEnd = ImVec4(0.46f, 0.28f, 0.96f, 1.0f);
				w.visibility.mode = VisibilityMode::Always;
			} else if (w.kind == WidgetKind::HealthBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = -190.0f;
				w.offsetY = -58.0f;
				w.width = 180.0f;
				w.height = 13.0f;
			} else if (w.kind == WidgetKind::StaminaBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 190.0f;
				w.offsetY = -58.0f;
				w.width = 180.0f;
				w.height = 13.0f;
			} else if (w.kind == WidgetKind::ActiveEffectsList) {
				w.anchor = AnchorPoint::TopRight;
				w.offsetX = -24.0f;
				w.offsetY = 24.0f;
				w.width = 250.0f;
				w.height = 190.0f;
				w.itemOpts.displayMode = DisplayMode::IconOnly;
				w.itemOpts.iconSize = 32.0f;
			} else if (w.kind == WidgetKind::EquipmentSummary) {
				w.kind = WidgetKind::EquipSlotWidget;
				w.anchor = AnchorPoint::BottomRight;
				w.offsetX = -28.0f;
				w.offsetY = -32.0f;
				w.width = 280.0f;
				w.height = 78.0f;
				w.itemOpts.slotTarget = EquipSlotTarget::AllSummary;
				w.itemOpts.horizontalLayout = true;
				w.itemOpts.displayMode = DisplayMode::IconAndText;
				w.itemOpts.showSchoolTag = true;
				w.itemOpts.showMagickaCost = true;
				w.visibility.mode = VisibilityMode::Always;
			}
		}

		auto mr = CreateDefaultWidget(WidgetKind::ActorValueBar, "magic_resist", "Magic Resist", 48);
		mr.anchor = AnchorPoint::TopLeft;
		mr.offsetX = 28.0f;
		mr.offsetY = 104.0f;
		mr.width = 190.0f;
		mr.height = 14.0f;
		mr.dataBinding.actorValueId = static_cast<std::uint32_t>(RE::ActorValue::kResistMagic);
		mr.dataBinding.maxVal = 85.0f;
		mr.style.fillColorStart = ImVec4(0.56f, 0.42f, 0.98f, 1.0f);
		mr.style.fillColorEnd = ImVec4(0.28f, 0.72f, 0.96f, 1.0f);
		p.widgets.push_back(std::move(mr));
		return p;
	}

	HudPreset HudLayoutEngine::CreateStealthArcherPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "StealthArcher";
		p.activeSkin = "UntarnishedMinimal";
		p.vanillaHud.hideHealth = true;
		p.vanillaHud.hideMagicka = true;
		p.vanillaHud.hideStamina = true;
		p.vanillaHud.hideCompass = true;
		p.vanillaHud.hideStealth = true;
		p.vanillaHud.hideEnemyHealth = true;

		for (auto& w : p.widgets) {
			w.barShape = BarShape::Sharp;
			w.style.skewDeg = 0.0f;
			if (w.kind == WidgetKind::StealthIndicator) {
				w.anchor = AnchorPoint::Center;
				w.offsetX = 0.0f;
				w.offsetY = 46.0f;
				w.width = 170.0f;
				w.height = 20.0f;
				w.visibility.mode = VisibilityMode::Sneaking;
			} else if (w.kind == WidgetKind::HealthBar ||
			           w.kind == WidgetKind::StaminaBar ||
			           w.kind == WidgetKind::MagickaBar) {
				w.visibility.mode = VisibilityMode::InCombatOrDamaged;
			} else if (w.kind == WidgetKind::EquipmentSummary) {
				w.kind = WidgetKind::EquipSlotWidget;
				w.label = "Quiver";
				w.anchor = AnchorPoint::BottomRight;
				w.offsetX = -32.0f;
				w.offsetY = -42.0f;
				w.width = 210.0f;
				w.height = 56.0f;
				w.itemOpts.slotTarget = EquipSlotTarget::Ammo;
				w.itemOpts.displayMode = DisplayMode::IconAndText;
				w.itemOpts.showAmmoCount = true;
				w.visibility.conditions.enabled = true;
				w.visibility.conditions.matchAll = true;
				w.visibility.conditions.clauses = {
					{ ConditionKind::WeaponDrawn },
					{ ConditionKind::EquippedWeaponCategory, false, CompareOp::GreaterEq, 0.0f, 24u, WeaponCategory::BowOrCrossbow, "" }
				};
			}
		}

		auto bowTile = CreateDefaultWidget(WidgetKind::EquipSlotWidget, "bow_slot", "Bow / Crossbow", 42);
		bowTile.anchor = AnchorPoint::BottomRight;
		bowTile.offsetX = -32.0f;
		bowTile.offsetY = -106.0f;
		bowTile.width = 210.0f;
		bowTile.height = 56.0f;
		bowTile.barShape = BarShape::Sharp;
		bowTile.itemOpts.slotTarget = EquipSlotTarget::RightHand;
		bowTile.itemOpts.displayMode = DisplayMode::IconAndText;
		bowTile.visibility.conditions.enabled = true;
		bowTile.visibility.conditions.matchAll = true;
		bowTile.visibility.conditions.clauses = {
			{ ConditionKind::WeaponDrawn },
			{ ConditionKind::EquippedWeaponCategory, false, CompareOp::GreaterEq, 0.0f, 24u, WeaponCategory::BowOrCrossbow, "" }
		};
		p.widgets.push_back(std::move(bowTile));
		return p;
	}

	namespace
	{
		void ApplyBuiltInSkin(HudPreset& a_p, std::string_view a_skin)
		{
			for (const auto& s : SkinManager::BuildInSkins()) {
				if (s.name == a_skin) {
					SkinManager::GetSingleton()->ApplySkinToPreset(a_p, s);
					return;
				}
			}
		}

		HudWidgetConfig* Find(HudPreset& a_p, WidgetKind a_kind)
		{
			for (auto& w : a_p.widgets) {
				if (w.kind == a_kind) return &w;
			}
			return nullptr;
		}

		void HideVanillaBars(HudPreset& a_p)
		{
			a_p.vanillaHud.hideHealth = true;
			a_p.vanillaHud.hideMagicka = true;
			a_p.vanillaHud.hideStamina = true;
		}
	}

	// Health and magicka globes either side of the screen centre, stamina as a glowing line between.
	HudPreset HudLayoutEngine::CreateDiabloOrbsPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "DiabloOrbs";
		ApplyBuiltInSkin(p, "InfernalGold");
		HideVanillaBars(p);
		p.vanillaHud.hideShout = true;
		if (auto* w = Find(p, WidgetKind::HealthBar)) {
			w->anchor = AnchorPoint::BottomCenter;
			w->offsetX = -250.0f;
			w->offsetY = -30.0f;
			w->width = 128.0f;
			w->height = 128.0f;
			w->barShape = BarShape::Orb;
			w->fillDir = FillDirection::BottomToTop;
			w->textLayout = TextLayout::InsideCenter;
			w->style.fontScale = 1.15f;
		}
		if (auto* w = Find(p, WidgetKind::MagickaBar)) {
			w->anchor = AnchorPoint::BottomCenter;
			w->offsetX = 250.0f;
			w->offsetY = -30.0f;
			w->width = 128.0f;
			w->height = 128.0f;
			w->barShape = BarShape::Orb;
			w->fillDir = FillDirection::BottomToTop;
			w->textLayout = TextLayout::InsideCenter;
			w->style.fontScale = 1.15f;
		}
		if (auto* w = Find(p, WidgetKind::StaminaBar)) {
			w->anchor = AnchorPoint::BottomCenter;
			w->offsetX = 0.0f;
			w->offsetY = -40.0f;
			w->width = 330.0f;
			w->height = 16.0f;
			w->barShape = BarShape::Line;
			w->fillDir = FillDirection::CenterOut;
			w->textLayout = TextLayout::None;
			w->visibility.mode = VisibilityMode::InCombatOrDamaged;
		}
		if (auto* w = Find(p, WidgetKind::ShoutCooldown)) {
			w->anchor = AnchorPoint::BottomCenter;
			w->offsetX = 0.0f;
			w->offsetY = -70.0f;
			w->width = 56.0f;
			w->height = 56.0f;
			w->barShape = BarShape::RadialRing;
			w->textLayout = TextLayout::None;
		}
		return p;
	}

	// Souls-style: long, thin bars stacked in the top-left corner.
	HudPreset HudLayoutEngine::CreateSoulsLikePreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "SoulsLike";
		ApplyBuiltInSkin(p, "AshenSouls");
		HideVanillaBars(p);
		float y = 36.0f;
		for (const auto kind : { WidgetKind::HealthBar, WidgetKind::MagickaBar, WidgetKind::StaminaBar }) {
			if (auto* w = Find(p, kind)) {
				w->anchor = AnchorPoint::TopLeft;
				w->offsetX = 40.0f;
				w->offsetY = y;
				w->width = kind == WidgetKind::HealthBar ? 420.0f : 320.0f;
				w->height = kind == WidgetKind::HealthBar ? 11.0f : 8.0f;
				w->barShape = BarShape::Sharp;
				w->fillDir = FillDirection::LeftToRight;
				w->textLayout = TextLayout::None;
				w->visibility.mode = VisibilityMode::Always;
				y += w->height + 8.0f;
			}
		}
		if (auto* w = Find(p, WidgetKind::BossBar)) {
			w->barShape = BarShape::Ornate;
			w->style.leadingEdge = true;
		}
		if (auto* w = Find(p, WidgetKind::ShoutCooldown)) {
			w->anchor = AnchorPoint::TopLeft;
			w->offsetX = 40.0f;
			w->offsetY = y + 2.0f;
			w->width = 180.0f;
			w->height = 14.0f;
			w->barShape = BarShape::Line;
			w->textLayout = TextLayout::None;
		}
		return p;
	}

	// Neon capsules with a sweeping sheen, centred under the crosshair line.
	HudPreset HudLayoutEngine::CreateNeonPulsePreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "NeonPulse";
		ApplyBuiltInSkin(p, "NeonSynth");
		HideVanillaBars(p);
		const struct
		{
			WidgetKind k;
			float      x, y, w, h;
		} layout[] = {
			{ WidgetKind::HealthBar, 0.0f, -78.0f, 360.0f, 16.0f },
			{ WidgetKind::MagickaBar, -96.0f, -52.0f, 170.0f, 12.0f },
			{ WidgetKind::StaminaBar, 96.0f, -52.0f, 170.0f, 12.0f },
		};
		for (const auto& l : layout) {
			if (auto* w = Find(p, l.k)) {
				w->anchor = AnchorPoint::BottomCenter;
				w->offsetX = l.x;
				w->offsetY = l.y;
				w->width = l.w;
				w->height = l.h;
				w->barShape = BarShape::Pill;
				w->fillDir = l.k == WidgetKind::MagickaBar ? FillDirection::RightToLeft : (l.k == WidgetKind::HealthBar ? FillDirection::CenterOut : FillDirection::LeftToRight);
				w->textLayout = l.k == WidgetKind::HealthBar ? TextLayout::InsideCenter : TextLayout::None;
			}
		}
		return p;
	}

	// Brass gauges in the bottom-left with quarter ticks.
	HudPreset HudLayoutEngine::CreateDwemerGaugesPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "DwemerGauges";
		ApplyBuiltInSkin(p, "DwemerBrass");
		HideVanillaBars(p);
		for (auto& w : p.widgets) {
			if (w.kind == WidgetKind::HealthBar || w.kind == WidgetKind::MagickaBar || w.kind == WidgetKind::StaminaBar) {
				w.barShape = BarShape::Beveled;
				w.style.skewDeg = 0.0f;
				w.height += 3.0f;
			}
		}
		return p;
	}

	// Vertical pips along the left edge, aurora colours.
	HudPreset HudLayoutEngine::CreateFrostAuroraPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "FrostAurora";
		ApplyBuiltInSkin(p, "FrostAurora");
		HideVanillaBars(p);
		float x = 34.0f;
		for (const auto kind : { WidgetKind::HealthBar, WidgetKind::MagickaBar, WidgetKind::StaminaBar }) {
			if (auto* w = Find(p, kind)) {
				w->anchor = AnchorPoint::MiddleLeft;
				w->offsetX = x;
				w->offsetY = 0.0f;
				w->width = 16.0f;
				w->height = 240.0f;
				w->barShape = BarShape::Dots;
				w->style.segments = 14;
				w->fillDir = FillDirection::BottomToTop;
				w->textLayout = kind == WidgetKind::HealthBar ? TextLayout::Below : TextLayout::None;
				x += 26.0f;
			}
		}
		return p;
	}

	// The default layout in tinted-glass capsules whose colour follows the value.
	HudPreset HudLayoutEngine::CreateRoyalGlassPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "RoyalGlass";
		ApplyBuiltInSkin(p, "RoyalGlass");
		HideVanillaBars(p);
		for (auto& w : p.widgets) {
			if (w.kind == WidgetKind::HealthBar || w.kind == WidgetKind::MagickaBar || w.kind == WidgetKind::StaminaBar) {
				w.barShape = BarShape::Pill;
				w.style.skewDeg = 0.0f;
			}
		}
		if (auto* w = Find(p, WidgetKind::TargetBar)) {
			w->barShape = BarShape::Pill;
			w->style.gradient = GradientMode::ByValue;
		}
		return p;
	}

	// Blood-red chevrons that darken as they empty.
	HudPreset HudLayoutEngine::CreateDaedricPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "DaedricBlood";
		ApplyBuiltInSkin(p, "DaedricBlood");
		HideVanillaBars(p);
		return p;
	}

	// Warm sunset blades (default layout).
	HudPreset HudLayoutEngine::CreateEmberSunsetPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "EmberSunset";
		ApplyBuiltInSkin(p, "EmberSunset");
		HideVanillaBars(p);
		return p;
	}


	// Genre presets: each borrows the mood of a kind of game (positions, shapes, what shows when),
	// with its own skin. Data-driven so adding one is a table row.
	// Everything that is not a vital bar gets a place that fits the layout: the shout bar next to the
	// stack, the compass (ours, the vanilla one hidden), the target bar, the hands and the info block,
	// so nothing sits on top of the bars.
	void HudLayoutEngine::ArrangeGameStyleExtras(HudPreset& a_p, int a_layout, float a_otherW, float a_otherH, bool a_cross)
	{
		enum { TopLeftStack, BottomLeftStack, BottomCenter, BottomCorners, TopCenter, UnitFrame };
		auto* hp = Find(a_p, WidgetKind::HealthBar);
		auto* mp = Find(a_p, WidgetKind::MagickaBar);
		auto* sp = Find(a_p, WidgetKind::StaminaBar);
		if (!hp || !mp || !sp) return;
		a_p.vanillaHud.hideCompass = true;
		const float shoutW = std::max(90.0f, a_otherW * 0.6f);
		const float shoutH = std::max(4.0f, a_otherH * 0.6f);

		if (auto* sh = Find(a_p, WidgetKind::ShoutCooldown)) {
			sh->width = shoutW;
			sh->height = shoutH;
			switch (a_layout) {
			case TopLeftStack:
			case UnitFrame:
				sh->anchor = AnchorPoint::TopLeft;
				sh->offsetX = sp->offsetX;
				sh->offsetY = sp->offsetY + sp->height + 7.0f;
				break;
			case BottomLeftStack:
				sh->anchor = AnchorPoint::BottomLeft;
				sh->offsetX = hp->offsetX;
				sh->offsetY = hp->offsetY - hp->height - 7.0f;
				break;
			case BottomCenter:
				sh->anchor = AnchorPoint::BottomCenter;
				sh->offsetX = 0.0f;
				sh->offsetY = hp->offsetY - hp->height - 8.0f;
				break;
			case BottomCorners:
				sh->anchor = AnchorPoint::BottomCenter;
				sh->offsetX = 0.0f;
				sh->offsetY = sp->offsetY - sp->height - 8.0f;
				break;
			case TopCenter:
				sh->anchor = AnchorPoint::TopCenter;
				sh->offsetX = 0.0f;
				sh->offsetY = mp->offsetY + mp->height + 8.0f;
				break;
			}
		}
		if (auto* info = Find(a_p, WidgetKind::PlayerInfoClock); info && a_layout == TopLeftStack) {
			// under the stack, not on it
			const auto* sh = Find(a_p, WidgetKind::ShoutCooldown);
			info->anchor = AnchorPoint::TopLeft;
			info->offsetX = hp->offsetX;
			info->offsetY = (sh ? sh->offsetY + sh->height : sp->offsetY + sp->height) + 14.0f;
		}
		if (a_layout == TopCenter) {
			// the bars own the top: compass to the bottom, the target bar under the bars
			if (auto* c = Find(a_p, WidgetKind::CompassStrip)) {
				c->anchor = AnchorPoint::BottomCenter;
				c->offsetY = -46.0f;
			}
			if (auto* t = Find(a_p, WidgetKind::TargetBar)) t->offsetY = mp->offsetY + mp->height + 44.0f;
			if (auto* b = Find(a_p, WidgetKind::BossBar)) b->offsetY = mp->offsetY + mp->height + 80.0f;
		}

		// hands: a loadout cross of icons, or the text summary
		const float handsY = a_layout == BottomCorners ? mp->offsetY - mp->height - 22.0f : -36.0f;
		if (a_cross) {
			if (auto* sum = Find(a_p, WidgetKind::EquipmentSummary)) sum->enabled = false;
			auto* cross = Find(a_p, WidgetKind::EquipSlotWidget);
			if (!cross) {
				a_p.widgets.push_back(CreateDefaultWidget(WidgetKind::EquipSlotWidget, "hands_cross", "Hands", 41));
				cross = &a_p.widgets.back();
			}
			cross->enabled = true;
			cross->anchor = AnchorPoint::BottomRight;
			cross->offsetX = -32.0f;
			cross->offsetY = handsY;
			cross->itemOpts.slotTarget = EquipSlotTarget::LoadoutCross;
		} else if (auto* sum = Find(a_p, WidgetKind::EquipmentSummary)) {
			sum->enabled = true;
			sum->anchor = AnchorPoint::BottomRight;
			sum->offsetY = handsY;
		}
	}

	std::vector<HudPreset> HudLayoutEngine::CreateGameStylePresets()
	{
		enum class Layout
		{
			TopLeftStack,     // long bars stacked top-left
			BottomLeftStack,  // compact stack bottom-left
			BottomCenter,     // health centred low, the others either side
			BottomCorners,    // health bottom-left, magicka bottom-right, stamina centre
			TopCenter,        // big bars across the top
			UnitFrame,        // MMO-style frame top-left with numbers
		};
		struct Row
		{
			const char* name;
			const char* skin;
			Layout      layout;
			float       hpW, hpH, otherW, otherH;
			TextLayout  text;
			VisibilityMode others;  // when magicka / stamina show
			bool           cross;   // hands as a loadout cross (icons) instead of the text summary
		};
		const Row rows[] = {
			{ "HunterSilver", "SilverHunter", Layout::TopLeftStack, 380, 14, 300, 9, TextLayout::None, VisibilityMode::Always, false },
			{ "WastelandTerminal", "PipAmber", Layout::BottomCorners, 260, 16, 220, 14, TextLayout::Above, VisibilityMode::Always, false },
			{ "VanguardShield", "VanguardShield", Layout::BottomCenter, 420, 18, 220, 10, TextLayout::None, VisibilityMode::InCombatOrDamaged, true },
			{ "HeartContainers", "HeartPips", Layout::TopLeftStack, 300, 26, 220, 10, TextLayout::None, VisibilityMode::InCombatOrDamaged, true },
			{ "Netrunner", "Netrunner", Layout::BottomLeftStack, 340, 16, 280, 10, TextLayout::Right, VisibilityMode::Always, false },
			{ "GuildFrames", "GuildFrames", Layout::UnitFrame, 260, 22, 260, 14, TextLayout::InsideCenter, VisibilityMode::Always, true },
			{ "GothicHunt", "GothicHunt", Layout::TopLeftStack, 460, 8, 340, 6, TextLayout::None, VisibilityMode::Always, false },
			{ "NorseRune", "NorseRune", Layout::TopLeftStack, 400, 16, 300, 12, TextLayout::None, VisibilityMode::Always, true },
			{ "RetroArcade", "RetroArcade", Layout::TopCenter, 520, 22, 360, 14, TextLayout::Left, VisibilityMode::Always, true },
			{ "ZoneGrunge", "ZoneGrunge", Layout::BottomLeftStack, 200, 9, 200, 6, TextLayout::None, VisibilityMode::InCombatOrDamaged, true },
			{ "InkAndPetal", "InkAndPetal", Layout::BottomCenter, 360, 10, 200, 7, TextLayout::None, VisibilityMode::InCombatOrDamaged, false },
			{ "PaleSoul", "PaleSoul", Layout::TopLeftStack, 260, 28, 120, 12, TextLayout::None, VisibilityMode::Always, true },
		};

		std::vector<HudPreset> out;
		for (const auto& r : rows) {
			HudPreset p = CreateDefaultPreset();
			p.name = r.name;
			ApplyBuiltInSkin(p, r.skin);
			HideVanillaBars(p);
			auto* hp = Find(p, WidgetKind::HealthBar);
			auto* mp = Find(p, WidgetKind::MagickaBar);
			auto* sp = Find(p, WidgetKind::StaminaBar);
			if (!hp || !mp || !sp) continue;
			for (auto* w : { hp, mp, sp }) {
				const bool health = w == hp;
				w->width = health ? r.hpW : r.otherW;
				w->height = health ? r.hpH : r.otherH;
				w->textLayout = r.text;
				w->fillDir = FillDirection::LeftToRight;
				w->visibility.mode = health ? VisibilityMode::Always : r.others;
			}
			switch (r.layout) {
			case Layout::TopLeftStack:
				{
					float y = 34.0f;
					for (auto* w : { hp, mp, sp }) {
						w->anchor = AnchorPoint::TopLeft;
						w->offsetX = 38.0f;
						w->offsetY = y;
						y += w->height + 7.0f;
					}
					break;
				}
			case Layout::BottomLeftStack:
				{
					float y = -60.0f;
					for (auto* w : { sp, mp, hp }) {
						w->anchor = AnchorPoint::BottomLeft;
						w->offsetX = 46.0f;
						w->offsetY = y;
						y -= w->height + 7.0f;
					}
					break;
				}
			case Layout::BottomCenter:
				hp->anchor = mp->anchor = sp->anchor = AnchorPoint::BottomCenter;
				hp->offsetX = 0.0f;
				hp->offsetY = -64.0f;
				mp->offsetX = -r.otherW * 0.5f - 8.0f;
				mp->offsetY = -64.0f + r.hpH + 10.0f;
				sp->offsetX = r.otherW * 0.5f + 8.0f;
				sp->offsetY = mp->offsetY;
				break;
			case Layout::BottomCorners:
				hp->anchor = AnchorPoint::BottomLeft;
				hp->offsetX = 46.0f;
				hp->offsetY = -48.0f;
				mp->anchor = AnchorPoint::BottomRight;
				mp->offsetX = -46.0f;
				mp->offsetY = -48.0f;
				sp->anchor = AnchorPoint::BottomCenter;
				sp->offsetX = 0.0f;
				sp->offsetY = -48.0f;
				break;
			case Layout::TopCenter:
				hp->anchor = mp->anchor = sp->anchor = AnchorPoint::TopCenter;
				hp->offsetX = 0.0f;
				hp->offsetY = 30.0f;
				mp->offsetX = -r.otherW * 0.5f - 6.0f;
				mp->offsetY = 30.0f + r.hpH + 8.0f;
				sp->offsetX = r.otherW * 0.5f + 6.0f;
				sp->offsetY = mp->offsetY;
				if (r.text == TextLayout::Left) sp->textLayout = TextLayout::Right;  // on the left is the magicka bar
				break;
			case Layout::UnitFrame:
				{
					float y = 40.0f;
					for (auto* w : { hp, mp, sp }) {
						w->anchor = AnchorPoint::TopLeft;
						w->offsetX = 120.0f;  // room for a portrait-sized info block on the left
						w->offsetY = y;
						w->style.showValueNumbers = true;
						y += w->height + 3.0f;
					}
					if (auto* info = Find(p, WidgetKind::PlayerInfoClock)) {
						info->anchor = AnchorPoint::TopLeft;
						info->offsetX = 20.0f;
						info->offsetY = 36.0f;
						info->visibility.mode = VisibilityMode::Always;
					}
					break;
				}
			}
			ArrangeGameStyleExtras(p, static_cast<int>(r.layout), r.otherW, r.otherH, r.cross);
			p.author = "Elerium UI (game styles 2)";
			out.push_back(std::move(p));
		}
		return out;
	}

	namespace
	{
		constexpr const char* kPresetsRev = "presets 4";  // in the author line of built-in presets written by this build

		// Every built-in preset gets the whole HUD: compass, target / boss, stealth, effects, the hands as
		// slot squares, the quick slot bar, info, companions and the feed - on, placed clear of the bars and
		// in the preset's skin (the compass and the info widgets take the skin's accent, not the shout's colour).
		bool IsBarKind(WidgetKind a_k)
		{
			switch (a_k) {
			case WidgetKind::HealthBar:
			case WidgetKind::MagickaBar:
			case WidgetKind::StaminaBar:
			case WidgetKind::ShoutCooldown:
			case WidgetKind::OxygenBar:
			case WidgetKind::SurvivalBar:
			case WidgetKind::WeaponChargeBar:
			case WidgetKind::XpProgressBar:
			case WidgetKind::TargetBar:
			case WidgetKind::BossBar:
			case WidgetKind::ActorValueBar:
			case WidgetKind::CustomGlobalBar:
				return true;
			default:
				return false;
			}
		}

		// One look in a preset: the frame of every widget (background, border, text, effects) follows the
		// preset's health bar; bars also take its shape details. Fill colours stay each widget's own.
		void HarmonizeStyle(HudPreset& a_p, HudWidgetConfig* a_only = nullptr)
		{
			const HudWidgetConfig* ref = nullptr;
			for (const auto& w : a_p.widgets) {
				if (w.kind == WidgetKind::HealthBar && w.enabled) ref = &w;
			}
			if (!ref) return;
			const WidgetStyle rs = ref->style;
			for (auto& w : a_p.widgets) {
				if (&w == ref || (a_only && &w != a_only)) continue;
				auto& s = w.style;
				s.bgColor = rs.bgColor;
				s.borderColor = rs.borderColor;
				s.textColor = rs.textColor;
				s.borderThickness = rs.borderThickness;
				s.showTextShadow = rs.showTextShadow;
				s.gloss = rs.gloss;
				s.sheen = rs.sheen;
				s.glow = rs.glow;
				if (rs.rounding <= 12.0f) s.rounding = rs.rounding;  // an orb / round gauge's rounding stays with the bars
				if (IsBarKind(w.kind)) {
					s.leadingEdge = rs.leadingEdge;
					s.skewDeg = rs.skewDeg;
				}
				if (IsBarKind(w.kind) && w.kind != WidgetKind::XpProgressBar) {  // the thin level line keeps no frame texture
					s.sliceMargin = rs.sliceMargin;
					s.bgTexturePath = rs.bgTexturePath;
					s.frameTexturePath = rs.frameTexturePath;
				}
			}
		}

		// Put a newly added widget where nothing else is: from its default place, step away from the
		// edge it is anchored to until it overlaps no enabled widget (checked on 16:9 and 21:9).
		void PlaceFree(HudPreset& a_p, HudWidgetConfig& a_w)
		{
			static constexpr ImVec2 kScreens[] = { { 1920.0f, 1080.0f }, { 3440.0f, 1440.0f } };
			auto drawn = [&](const HudWidgetConfig& a_o, ImVec2 a_disp) {
				auto r = ComputeWidgetRect(a_o, a_disp, a_p.safeZoneMarginX, a_p.safeZoneMarginY);
				if (!IsBarKind(a_o.kind)) return r;
				const float fs = 17.5f * std::clamp(a_o.style.fontScale * a_o.scale, 0.55f, 2.5f) + 5.0f;
				if (a_o.textLayout == TextLayout::Above) r.min.y -= fs;
				else if (a_o.textLayout == TextLayout::Below) r.max.y += fs;
				else if (a_o.textLayout == TextLayout::Left) r.min.x -= fs * 5.0f;
				else if (a_o.textLayout == TextLayout::Right) r.max.x += fs * 5.0f;
				return r;
			};
			auto overlaps = [&]() {
				for (const auto disp : kScreens) {
					const auto r = drawn(a_w, disp);
					if (r.min.x < 0 || r.min.y < 0 || r.max.x > disp.x || r.max.y > disp.y) return true;
					for (const auto& o : a_p.widgets) {
						if (&o == &a_w || !o.enabled || o.kind == WidgetKind::PerfStats) continue;
						const auto q = drawn(o, disp);
						if (r.min.x < q.max.x + 4 && r.max.x + 4 > q.min.x && r.min.y < q.max.y + 4 && r.max.y + 4 > q.min.y) return true;
					}
				}
				return false;
			};
			const bool  bottom = a_w.anchor == AnchorPoint::BottomLeft || a_w.anchor == AnchorPoint::BottomCenter || a_w.anchor == AnchorPoint::BottomRight;
			const float step = bottom ? -8.0f : 8.0f;
			const float y0 = a_w.offsetY;
			for (int i = 0; i < 90 && overlaps(); ++i) a_w.offsetY = y0 + step * static_cast<float>(i + 1);
			if (overlaps()) a_w.offsetY = y0;  // no room found: its default place (Studio can move it)
		}

		// Where the widgets of the built-in presets lie clear of each other with all their text: worked out
		// by tools/arrange_presets.py from what each of them really draws.
		void PlaceBuiltIn(HudPreset& a_p)
		{
			struct Place
			{
				std::string_view preset;
				int              kind, anchor;
				float            x, y;
				float            width, height;  // 0: as they are
				int              text;
			};
			static constexpr Place kPlaces[] = {
#include "BuiltInPlacement.inc"
			};
			for (const auto& pl : kPlaces) {
				if (pl.preset != a_p.name) continue;
				for (auto& w : a_p.widgets) {
					if (static_cast<int>(w.kind) != pl.kind) continue;
					w.anchor = static_cast<AnchorPoint>(pl.anchor);
					w.offsetX = pl.x;
					w.offsetY = pl.y;
					if (pl.width > 0.0f) {
						w.width = pl.width;
						w.height = pl.height;
						w.textLayout = static_cast<TextLayout>(pl.text);
					}
				}
			}
		}

		void CompletePreset(HudPreset& a_p)
		{
			SkinPack skin;
			bool     haveSkin = false;
			for (const auto& sk : SkinManager::BuildInSkins()) {
				if (sk.name == a_p.activeSkin) {
					skin = sk;
					haveSkin = true;
				}
			}
			auto find = [&](WidgetKind a_k) -> HudWidgetConfig* {
				for (auto& w : a_p.widgets) {
					if (w.kind == a_k) return &w;
				}
				return nullptr;
			};
			int z = 60;
			auto ensure = [&](WidgetKind a_k, const char* a_id, const char* a_label) -> HudWidgetConfig& {
				if (auto* w = find(a_k)) {
					w->enabled = true;
					return *w;
				}
				a_p.widgets.push_back(HudLayoutEngine::CreateDefaultWidget(a_k, a_id, a_label, z++));
				a_p.widgets.back().enabled = true;
				return a_p.widgets.back();
			};
			ensure(WidgetKind::CompassStrip, "compass_main", "Compass");
			ensure(WidgetKind::TargetBar, "target_bar", "Target");
			ensure(WidgetKind::BossBar, "boss_bar", "Boss");
			ensure(WidgetKind::StealthIndicator, "stealth_eye", "Stealth");
			ensure(WidgetKind::ActiveEffectsList, "active_effects", "Active Effects");
			ensure(WidgetKind::PlayerInfoClock, "info_clock", "Character Info");
			ensure(WidgetKind::CompanionBars, "companions", "Companions");
			ensure(WidgetKind::NotificationFeed, "loot_feed", "Loot Feed");
			// bars that show only when they matter (survival mods, an enchanted weapon, a level's progress)
			for (const auto& [k, id, label] : { std::tuple{ WidgetKind::SurvivalBar, "survival", "Survival" },
					 std::tuple{ WidgetKind::WeaponChargeBar, "weapon_charge", "Weapon Charge" },
					 std::tuple{ WidgetKind::XpProgressBar, "xp_progress", "Level Progress" } }) {
				const bool had = find(k) != nullptr;
				auto&      w = ensure(k, id, label);
				if (!had) PlaceFree(a_p, w);
			}

			// the hands: slot squares (left, right, voice, ammo) - the text summary stays in the list, off
			const bool hadHands = find(WidgetKind::EquipSlotWidget) != nullptr;
			auto&      hands = ensure(WidgetKind::EquipSlotWidget, "hands", "Hands");
			if (!hadHands) {
				hands.anchor = AnchorPoint::BottomRight;
				hands.offsetX = -32.0f;
				hands.offsetY = -36.0f;
			}
			hands.itemOpts.displayMode = DisplayMode::SlotSquares;
			hands.itemOpts.slotTarget = EquipSlotTarget::AllSummary;
			hands.itemOpts.iconSize = 46.0f;
			hands.itemOpts.slotSpacing = 5.0f;
			hands.itemOpts.vertical = false;
			hands.width = 4 * 46.0f + 3 * 5.0f;
			hands.height = 46.0f;
			if (auto* sum = find(WidgetKind::EquipmentSummary)) sum->enabled = false;

			// quick slots: bottom centre, above whatever already sits there
			auto& quick = ensure(WidgetKind::QuickSlotBar, "quick_slots", "Quick Slots");
			quick.anchor = AnchorPoint::BottomCenter;
			quick.offsetX = 0.0f;
			float y = -40.0f;
			for (const auto& w : a_p.widgets) {
				if (&w == &quick || !w.enabled || w.anchor != AnchorPoint::BottomCenter || w.kind == WidgetKind::PerfStats) continue;
				y = std::min(y, w.offsetY - w.height * std::clamp(w.scale, 0.4f, 3.0f) - 12.0f);
			}
			quick.offsetY = y;

			if (auto* perf = find(WidgetKind::PerfStats)) perf->enabled = false;  // a developer's tool

			if (haveSkin) {
				for (auto& w : a_p.widgets) {
					switch (w.kind) {
					case WidgetKind::CompassStrip:
					case WidgetKind::StealthIndicator:
					case WidgetKind::ActiveEffectsList:
					case WidgetKind::EquipmentSummary:
					case WidgetKind::EquipSlotWidget:
					case WidgetKind::QuickSlotBar:
					case WidgetKind::NotificationFeed:
					case WidgetKind::PlayerInfoClock:
					case WidgetKind::TargetBar:
					case WidgetKind::BossBar:
					case WidgetKind::CompanionBars:
						SkinManager::ApplySkinToWidget(w, skin);
						break;
					default:
						break;
					}
				}
			}
			HarmonizeStyle(a_p);
			PlaceBuiltIn(a_p);
			a_p.author = std::string("Elerium UI (") + kPresetsRev + ")";
		}
	}

	void HudLayoutEngine::EnsureBuiltInPresetsExist()
	{
		const auto dir = GetPresetsDirectory();
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);

		// A built-in preset is written when missing, and rewritten once when an older build wrote it
		// (the old file is kept as <name>_v2_backup.json): they get the whole HUD in their skin.
		auto ensureFile = [&](HudPreset a_preset) {
			CompletePreset(a_preset);
			a_preset.stock = true;
			const auto path = dir / FormUtils::Utf8ToPath(a_preset.name + ".json");
			if (std::filesystem::exists(path, ec)) {
				std::ifstream in(path, std::ios::binary);
				const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				in.close();
				if (raw.find(kPresetsRev) != std::string::npos) return;
				std::filesystem::copy_file(path, dir / FormUtils::Utf8ToPath(a_preset.name + "_v2_backup.json"), std::filesystem::copy_options::skip_existing, ec);
				logger::info("[HudLayoutEngine] built-in preset '{}' updated (whole HUD, skin accent); backup kept.", a_preset.name);
			}
			FormUtils::WriteTextFileAtomic(path, PresetToJson(a_preset).dump(2));
		};

		ensureFile(CreateDefaultPreset());
		ensureFile(CreateMinimalistCenterPreset());
		ensureFile(CreateUltrawideSafePreset());
		ensureFile(CreateVerticalSidebarsPreset());
		ensureFile(CreateMageArcanePreset());
		ensureFile(CreateStealthArcherPreset());
		ensureFile(CreateDiabloOrbsPreset());
		ensureFile(CreateSoulsLikePreset());
		ensureFile(CreateNeonPulsePreset());
		ensureFile(CreateDwemerGaugesPreset());
		ensureFile(CreateFrostAuroraPreset());
		ensureFile(CreateRoyalGlassPreset());
		ensureFile(CreateDaedricPreset());
		ensureFile(CreateEmberSunsetPreset());
		for (const auto& gp : CreateGameStylePresets()) ensureFile(gp);
		InvalidatePresetList();
	}

	void HudLayoutEngine::LoadActivePresetFromConfig()
	{
		EnsureBuiltInPresetsExist();
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		std::string msg;
		if (!LoadPreset(cfg.activePreset, msg)) {
			std::unique_lock lk(mutex_);
			preset_ = CreateDefaultPreset();
			PutOthersLocked();
			PublishLocked();
		}
		// 0.5: the default preset moves once from the cyan Obsidian skin to Hearth, the inventory's
		// look. Only the colours and bar style change; the old file is kept as a backup.
		if (!cfg.hearthSkinApplied) {
			HudPreset copy;
			bool      migrate = false;
			{
				std::unique_lock lk(mutex_);
				migrate = cfg.uiTheme == 0 && !preset_.stock && preset_.name == "EleriumDefault" && preset_.activeSkin == "EleriumObsidian";
				if (migrate) {
					std::error_code ec;
					std::filesystem::create_directories(UserFiles::Own("Presets"), ec);
					std::filesystem::copy_file(UserFiles::Find("Presets/EleriumDefault.json"), UserFiles::Own("Presets/EleriumDefault_Obsidian_backup.json"),
						std::filesystem::copy_options::skip_existing, ec);
					for (const auto& s : SkinManager::BuildInSkins()) {
						if (s.name == "EleriumHearth") {
							SkinManager::GetSingleton()->ApplySkinToPreset(preset_, s);
							break;
						}
					}
					PublishLocked();
					copy = preset_;
				}
			}
			if (migrate) {
				FormUtils::WriteTextFileAtomic(UserFiles::Own("Presets/EleriumDefault.json"), PresetToJson(copy).dump(2));
				InvalidatePresetList();
				logger::info("[HudLayoutEngine] Default preset moved to the Hearth skin (backup: EleriumDefault_Obsidian_backup.json).");
			}
			Core::ConfigManager::GetSingleton()->Update([](Core::PluginConfig& c) { c.hearthSkinApplied = true; });
			Core::ConfigManager::GetSingleton()->FlushIfDirty();
		}
		logger::info("[HudLayoutEngine] Loaded preset '{}' ({} widgets).",
			preset_.name, preset_.widgets.size());
	}

	std::shared_ptr<const PublishedPreset> HudLayoutEngine::BuildPublished(const HudPreset& a_preset)
	{
		auto pub = std::make_shared<PublishedPreset>();
		pub->preset = a_preset;
		pub->sortedIndices.resize(a_preset.widgets.size());
		for (std::size_t i = 0; i < pub->sortedIndices.size(); ++i) {
			pub->sortedIndices[i] = i;
			const auto& w = a_preset.widgets[i];
			if (!w.enabled) continue;
			if (w.kind == WidgetKind::CompanionBars) pub->needsCompanions = true;
			if (w.kind == WidgetKind::BossBar) pub->needsBoss = true;
			if (w.kind == WidgetKind::CompassStrip && !pub->needsCompass) {
				pub->needsCompass = true;
				pub->activeCompassOpts = w.compassOpts;
			}
		}
		pub->needsWorldActors = a_preset.worldHud.enemyBars.enabled;
		std::ranges::stable_sort(pub->sortedIndices, [&](std::size_t a, std::size_t b) {
			return a_preset.widgets[a].zOrder < a_preset.widgets[b].zOrder;
		});
		return pub;
	}

	namespace
	{
		std::filesystem::path OthersFile() { return UserFiles::Own("other_huds.json"); }

		void WriteOthers(const std::vector<std::string>& a_hidden, const std::vector<ExternalTransform>& a_moved)
		{
			nlohmann::json moved = nlohmann::json::array();
			for (const auto& t : a_moved) moved.push_back({ { "key", t.key }, { "x", t.x }, { "y", t.y }, { "scale", t.scale } });
			FormUtils::WriteTextFileAtomicAsync(OthersFile(), nlohmann::json{ { "hiddenExternal", a_hidden }, { "movedExternal", std::move(moved) } }.dump(2));
		}

		bool OthersOf(const std::filesystem::path& a_file, std::vector<std::string>& a_hidden, std::vector<ExternalTransform>& a_moved)
		{
			std::ifstream in(a_file, std::ios::binary);
			if (!in.is_open()) return false;
			const auto j = nlohmann::json::parse(in, nullptr, false, true);
			if (!j.is_object()) return false;
			// read as a preset's own part: the same names and limits
			const auto p = PresetFromJson({ { "vanillaHud", j.contains("vanillaHud") ? j["vanillaHud"] : j } }, "");
			a_hidden = p.vanillaHud.hiddenExternal;
			a_moved = p.vanillaHud.movedExternal;
			return true;
		}
	}

	void HudLayoutEngine::PutOthersLocked()
	{
		if (!std::exchange(othersRead_, true)) {
			try {
				if (!OthersOf(OthersFile(), othersHidden_, othersMoved_)) {
					// the first time: from the preset in use, else from the player's preset changed last that has any
					othersHidden_ = preset_.vanillaHud.hiddenExternal;
					othersMoved_ = preset_.vanillaHud.movedExternal;
					std::error_code                 ec;
					std::filesystem::file_time_type newest{};
					if (othersHidden_.empty() && othersMoved_.empty()) {
						for (std::filesystem::directory_iterator it(UserFiles::Own("Presets"), ec), end; !ec && it != end; it.increment(ec)) {
							std::vector<std::string>       h;
							std::vector<ExternalTransform> m;
							std::error_code                te;
							const auto                     at = it->last_write_time(te);
							if (te || at <= newest || !FormUtils::EndsWithIgnoreCase(FormUtils::PathToUtf8(it->path().extension()), ".json") || !OthersOf(it->path(), h, m) || (h.empty() && m.empty())) continue;
							newest = at;
							othersHidden_ = std::move(h);
							othersMoved_ = std::move(m);
						}
					}
					logger::info("[HudLayoutEngine] other mods' HUD: {} hidden, {} moved, kept apart from the presets from now on.", othersHidden_.size(), othersMoved_.size());
					WriteOthers(othersHidden_, othersMoved_);
				}
			} catch (const std::exception& e) {
				logger::warn("[HudLayoutEngine] other_huds.json: {}", e.what());
			}
		}
		preset_.vanillaHud.hiddenExternal = othersHidden_;
		preset_.vanillaHud.movedExternal = othersMoved_;
	}

	void HudLayoutEngine::KeepOthersLocked()
	{
		if (!othersRead_ || (preset_.vanillaHud.hiddenExternal == othersHidden_ && preset_.vanillaHud.movedExternal == othersMoved_)) return;
		othersHidden_ = preset_.vanillaHud.hiddenExternal;
		othersMoved_ = preset_.vanillaHud.movedExternal;
		WriteOthers(othersHidden_, othersMoved_);
	}

	void HudLayoutEngine::PublishLocked()
	{
		KeepOthersLocked();
		cachedCustomEdids_.clear();
		auto pub = std::make_shared<PublishedPreset>();
		pub->preset = preset_;
		pub->revision = ++revision_;

		pub->sortedIndices.resize(preset_.widgets.size());
		for (std::size_t i = 0; i < pub->sortedIndices.size(); ++i) {
			pub->sortedIndices[i] = i;
			const auto& w = preset_.widgets[i];
			if (!w.enabled) continue;
			if (w.kind == WidgetKind::CustomGlobalBar && !w.dataBinding.globalEdid.empty()) {
				cachedCustomEdids_.push_back(w.dataBinding.globalEdid);
			}
			if (w.kind == WidgetKind::CompanionBars) pub->needsCompanions = true;
			if (w.kind == WidgetKind::BossBar) pub->needsBoss = true;
			if (w.kind == WidgetKind::CompassStrip && !pub->needsCompass) {
				pub->needsCompass = true;
				pub->activeCompassOpts = w.compassOpts;
			}
		}
		pub->needsWorldActors = preset_.worldHud.enemyBars.enabled;

		std::ranges::stable_sort(pub->sortedIndices, [&](std::size_t a, std::size_t b) {
			return preset_.widgets[a].zOrder < preset_.widgets[b].zOrder;
		});

		published_ = std::move(pub);
	}

	void HudLayoutEngine::PushUndoLocked()
	{
		undoStack_.push_back(preset_);
		if (undoStack_.size() > kMaxUndoDepth) {
			undoStack_.erase(undoStack_.begin());
		}
		redoStack_.clear();
	}

	std::shared_ptr<const PublishedPreset> HudLayoutEngine::GetPublished() const
	{
		std::shared_lock lk(mutex_);
		return published_;
	}

	HudPreset HudLayoutEngine::GetPresetCopy() const
	{
		std::shared_lock lk(mutex_);
		return preset_;
	}

	void HudLayoutEngine::WithPresetWrite(const std::function<void(HudPreset&)>& a_mutator, bool a_pushUndo)
	{
		if (!a_mutator) return;
		{
			std::unique_lock lk(mutex_);
			if (preset_.stock) {
				// a write that changes nothing must not make a copy of a ready-made preset
				HudPreset next = preset_;
				a_mutator(next);
				if (PresetToJson(next) == PresetToJson(preset_)) {
					// other mods' elements are not the preset's: kept, and it stays as it is
					preset_.vanillaHud = std::move(next.vanillaHud);
					PublishLocked();
					return;
				}
				if (a_pushUndo) PushUndoLocked();
				preset_ = std::move(next);
			} else {
				if (a_pushUndo) PushUndoLocked();
				a_mutator(preset_);
			}
			PublishLocked();
		}
		MarkPresetDirty();
	}

	bool HudLayoutEngine::HasCustomGlobalWidgets() const
	{
		std::shared_lock lk(mutex_);
		return !cachedCustomEdids_.empty();
	}

	std::vector<std::string> HudLayoutEngine::GetCustomGlobalEdids() const
	{
		std::shared_lock lk(mutex_);
		return cachedCustomEdids_;
	}

	VanillaHudFlags HudLayoutEngine::GetVanillaFlags() const
	{
		std::shared_lock lk(mutex_);
		return preset_.vanillaHud;
	}

	TweenLayout HudLayoutEngine::GetTweenLayout() const
	{
		std::shared_lock lk(mutex_);
		return preset_.tween;
	}

	SleepWaitLayout HudLayoutEngine::GetSleepWaitLayout() const
	{
		std::shared_lock lk(mutex_);
		return preset_.sleepWait;
	}

	void HudLayoutEngine::PushUndoSnapshot()
	{
		std::unique_lock lk(mutex_);
		PushUndoLocked();
	}

	bool HudLayoutEngine::Undo()
	{
		HudPreset from;
		{
			std::unique_lock lk(mutex_);
			if (undoStack_.empty()) return false;
			from = preset_;
			redoStack_.push_back(preset_);
			preset_ = std::move(undoStack_.back());
			undoStack_.pop_back();
			// the selection may name a widget this step took away
			if (std::ranges::none_of(preset_.widgets, [&](const HudWidgetConfig& w) { return w.id == selectedId_; })) {
				selectedId_.clear();
			}
			PublishLocked();
		}
		AfterStep(from);
		return true;
	}

	bool HudLayoutEngine::Redo()
	{
		HudPreset from;
		{
			std::unique_lock lk(mutex_);
			if (redoStack_.empty()) return false;
			from = preset_;
			undoStack_.push_back(preset_);
			preset_ = std::move(redoStack_.back());
			redoStack_.pop_back();
			// the selection may name a widget this step took away
			if (std::ranges::none_of(preset_.widgets, [&](const HudWidgetConfig& w) { return w.id == selectedId_; })) {
				selectedId_.clear();
			}
			PublishLocked();
		}
		AfterStep(from);
		return true;
	}

	void HudLayoutEngine::AfterStep(const HudPreset& a_from)
	{
		std::string name;
		bool        stock = false, sameCopy = false;
		{
			std::shared_lock lk(mutex_);
			name = preset_.name;
			stock = preset_.stock;
			sameCopy = !copyName_.empty() && ((name == copyBase_ && a_from.name == copyName_) || (name == copyName_ && a_from.name == copyBase_));
		}
		if (name != a_from.name) {
			// the other preset's last changes are written before it is left
			if (!a_from.stock && dirty_.exchange(false, std::memory_order_acq_rel)) {
				FormUtils::WriteTextFileAtomicAsync(UserFiles::Own(UserFiles::Json("Presets", FormUtils::SanitizeFilename(a_from.name))),
					PresetToJson(a_from).dump(2));
			}
			// a step back over a preset load brings the other preset back: it is the active one again
			UseAsActive(name);
			if (sameCopy) Game::ProfileAutoSwitcher::GetSingleton()->RenamePreset(a_from.name, name);
		}
		if (!stock) ScheduleSave();  // a ready-made preset in memory is always as its file is
	}

	void HudLayoutEngine::UseAsActive(const std::string& a_name)
	{
		if (a_name.empty() || Core::ConfigManager::GetSingleton()->Get().activePreset == a_name) return;
		Core::ConfigManager::GetSingleton()->Update([a_name](Core::PluginConfig& c) { c.activePreset = a_name; });
	}

	bool HudLayoutEngine::CanUndo() const
	{
		std::shared_lock lk(mutex_);
		return !undoStack_.empty();
	}

	bool HudLayoutEngine::CanRedo() const
	{
		std::shared_lock lk(mutex_);
		return !redoStack_.empty();
	}

	std::string HudLayoutEngine::GetSelectedWidgetId() const
	{
		std::shared_lock lk(mutex_);
		return selectedId_;
	}

	void HudLayoutEngine::SetSelectedWidgetId(std::string_view a_id)
	{
		std::unique_lock lk(mutex_);
		selectedId_ = std::string(a_id);
	}

	std::string HudLayoutEngine::AddWidget(WidgetKind a_kind)
	{
		std::string newId;
		{
			std::unique_lock lk(mutex_);
			PushUndoLocked();
			int maxZ = 0;
			std::unordered_set<std::string> ids;
			for (const auto& w : preset_.widgets) {
				maxZ = std::max(maxZ, w.zOrder);
				ids.insert(w.id);
			}
			for (int n = 1; n < 999; ++n) {
				const auto cand = std::format("widget_{}_{}", static_cast<int>(a_kind), n);
				if (!ids.contains(cand)) {
					newId = cand;
					break;
				}
			}
			auto created = CreateDefaultWidget(a_kind, newId, WidgetKindName(a_kind), maxZ + 1);
			created.anchor = AnchorPoint::Center;
			created.offsetX = 0.0f;
			created.offsetY = 0.0f;
			created.enabled = true;
			preset_.widgets.push_back(std::move(created));
			selectedId_ = newId;
			PublishLocked();
		}
		MarkPresetDirty();
		return newId;
	}

	std::string HudLayoutEngine::DuplicateSelectedWidget()
	{
		std::string newId;
		{
			std::unique_lock lk(mutex_);
			const auto it = std::ranges::find_if(preset_.widgets, [&](const HudWidgetConfig& w) {
				return w.id == selectedId_;
			});
			if (it == preset_.widgets.end()) return {};
			PushUndoLocked();

			std::unordered_set<std::string> ids;
			int maxZ = 0;
			for (const auto& w : preset_.widgets) {
				ids.insert(w.id);
				maxZ = std::max(maxZ, w.zOrder);
			}
			for (int n = 2; n < 999; ++n) {
				const auto cand = std::format("{}_{}", it->id, n);
				if (!ids.contains(cand)) {
					newId = cand;
					break;
				}
			}
			HudWidgetConfig copy = *it;
			copy.id = newId;
			copy.label += " Copy";
			copy.offsetX += 18.0f;
			copy.offsetY += 18.0f;
			copy.zOrder = maxZ + 1;
			preset_.widgets.push_back(std::move(copy));
			selectedId_ = newId;
			PublishLocked();
		}
		MarkPresetDirty();
		return newId;
	}

	bool HudLayoutEngine::DeleteSelectedWidget()
	{
		bool deleted = false;
		{
			std::unique_lock lk(mutex_);
			const auto it = std::ranges::find_if(preset_.widgets, [&](const HudWidgetConfig& w) {
				return w.id == selectedId_;
			});
			if (it == preset_.widgets.end()) return false;
			PushUndoLocked();
			preset_.widgets.erase(it);
			selectedId_.clear();
			PublishLocked();
			deleted = true;
		}
		if (deleted) MarkPresetDirty();
		return deleted;
	}

	bool HudLayoutEngine::MoveSelectedZOrder(int a_delta)
	{
		bool moved = false;
		{
			std::unique_lock lk(mutex_);
			for (auto& w : preset_.widgets) {
				if (w.id == selectedId_) {
					PushUndoLocked();
					w.zOrder += a_delta;
					PublishLocked();
					moved = true;
					break;
				}
			}
		}
		if (moved) MarkPresetDirty();
		return moved;
	}

	bool HudLayoutEngine::ReparentWidgetAnchor(std::string_view a_id, AnchorPoint a_newAnchor, ImVec2 a_dispSize)
	{
		if (a_dispSize.x <= 1.0f || a_dispSize.y <= 1.0f) return false;
		bool changed = false;
		{
			std::unique_lock lk(mutex_);
			for (auto& w : preset_.widgets) {
				if (w.id == a_id && w.anchor != a_newAnchor) {
					PushUndoLocked();
					const auto oldRect = ComputeWidgetRect(w, a_dispSize, preset_.safeZoneMarginX, preset_.safeZoneMarginY);
					w.anchor = a_newAnchor;
					const ImVec2 newOff = ComputeOffsetForTopLeft(
						w, oldRect.min, a_dispSize, preset_.safeZoneMarginX, preset_.safeZoneMarginY);
					w.offsetX = newOff.x;
					w.offsetY = newOff.y;
					PublishLocked();
					changed = true;
					break;
				}
			}
		}
		if (changed) MarkPresetDirty();
		return changed;
	}

	bool HudLayoutEngine::NudgeSelectedWidget(float a_dx, float a_dy)
	{
		bool nudged = false;
		{
			std::unique_lock lk(mutex_);
			for (auto& w : preset_.widgets) {
				if (w.id == selectedId_ && !w.locked) {
					PushUndoLocked();
					w.offsetX += a_dx;
					w.offsetY += a_dy;
					PublishLocked();
					nudged = true;
					break;
				}
			}
		}
		if (nudged) MarkPresetDirty();
		return nudged;
	}

	bool HudLayoutEngine::FlipSelectedOrientation()
	{
		bool flipped = false;
		{
			std::unique_lock lk(mutex_);
			for (auto& w : preset_.widgets) {
				if (w.id == selectedId_) {
					PushUndoLocked();
					std::swap(w.width, w.height);
					switch (w.fillDir) {
					case FillDirection::LeftToRight: w.fillDir = FillDirection::BottomToTop; break;
					case FillDirection::RightToLeft: w.fillDir = FillDirection::TopToBottom; break;
					case FillDirection::CenterOut: w.fillDir = FillDirection::VerticalCenterOut; break;
					case FillDirection::BottomToTop: w.fillDir = FillDirection::LeftToRight; break;
					case FillDirection::TopToBottom: w.fillDir = FillDirection::RightToLeft; break;
					case FillDirection::VerticalCenterOut: w.fillDir = FillDirection::CenterOut; break;
					}
					PublishLocked();
					flipped = true;
					break;
				}
			}
		}
		if (flipped) MarkPresetDirty();
		return flipped;
	}

	std::string HudLayoutEngine::ExportSelectedWidgetJson() const
	{
		std::shared_lock lk(mutex_);
		for (const auto& w : preset_.widgets) {
			if (w.id == selectedId_) {
				return nlohmann::json{
					{ "format", "EleriumUI-Widget" },
					{ "version", 2 },
					{ "widget", WidgetToJson(w) }
				}.dump(2);
			}
		}
		return {};
	}

	bool HudLayoutEngine::ImportWidgetFromJson(std::string_view a_json, std::string& a_outMsg)
	{
		const auto root = nlohmann::json::parse(a_json, nullptr, false, true);
		if (!root.is_object()) {
			a_outMsg = "Clipboard does not contain valid JSON.";
			return false;
		}
		const nlohmann::json& wj = root.contains("widget") && root["widget"].is_object() ? root["widget"] : root;
		HudWidgetConfig imported;
		try {
			imported = WidgetFromJson(wj);
		} catch (const nlohmann::json::exception& e) {
			a_outMsg = std::format("Widget JSON has a value of the wrong type: {}", e.what());
			return false;
		}
		if (imported.label.empty() && imported.id.empty()) {
			a_outMsg = "JSON is not an Elerium UI widget.";
			return false;
		}

		std::string finalId;
		{
			std::unique_lock lk(mutex_);
			PushUndoLocked();
			std::unordered_set<std::string> ids;
			int maxZ = 0;
			for (const auto& w : preset_.widgets) {
				ids.insert(w.id);
				maxZ = std::max(maxZ, w.zOrder);
			}
			const std::string base = imported.id.empty() ? std::format("widget_{}", static_cast<int>(imported.kind)) : imported.id;
			finalId = base;
			for (int n = 2; ids.contains(finalId) && n < 999; ++n) {
				finalId = std::format("{}_{}", base, n);
			}
			imported.id = finalId;
			imported.zOrder = maxZ + 1;
			imported.offsetX += 16.0f;
			imported.offsetY += 16.0f;
			preset_.widgets.push_back(std::move(imported));
			selectedId_ = finalId;
			PublishLocked();
		}
		MarkPresetDirty();
		a_outMsg = std::format("Imported widget '{}'.", finalId);
		return true;
	}

	bool HudLayoutEngine::ApplySkinPack(std::string_view a_skinName, std::string& a_outMsg)
	{
		SkinPack skin;
		if (!SkinManager::GetSingleton()->LoadSkin(a_skinName, skin)) {
			a_outMsg = std::format("Failed to load skin '{}'.", a_skinName);
			return false;
		}
		WithPresetWrite([&](HudPreset& p) {
			SkinManager::GetSingleton()->ApplySkinToPreset(p, skin);
		}, true);
		a_outMsg = std::format("Applied skin '{}'.", skin.name);
		return true;
	}

	namespace
	{
		// a widget of a kind the preset lacks: in its skin, where it overlaps nothing
		void AddPlaced(HudPreset& a_p, WidgetKind a_k, int a_z, const SkinPack* a_skin)
		{
			auto w = HudLayoutEngine::CreateDefaultWidget(a_k, std::format("{}_{}", WidgetKindName(a_k), a_z), WidgetKindName(a_k), a_z);
			for (auto& c : w.id) {
				if (c == ' ' || c == '/') c = '_';
			}
			if (a_k == WidgetKind::EquipSlotWidget) {
				w.itemOpts.displayMode = DisplayMode::SlotSquares;
				w.itemOpts.slotTarget = EquipSlotTarget::AllSummary;
				w.itemOpts.iconSize = 46.0f;
				w.itemOpts.slotSpacing = 5.0f;
				w.width = 4 * 46.0f + 3 * 5.0f;
				w.height = 46.0f;
			}
			if (a_skin) SkinManager::ApplySkinToWidget(w, *a_skin);
			a_p.widgets.push_back(std::move(w));
			PlaceFree(a_p, a_p.widgets.back());
			HarmonizeStyle(a_p, &a_p.widgets.back());  // the frame of the preset's own bars
		}
	}

	void HudLayoutEngine::SetScreenElements(std::span<const ScreenChange> a_changes)
	{
		SkinPack   skin;
		bool       haveSkin = false;
		const auto now = GetPresetCopy();
		const auto lacks = [&](const ScreenChange& c) {
			return c.kind && c.ours && std::ranges::none_of(now.widgets, [&](const HudWidgetConfig& w) { return w.kind == *c.kind; });
		};
		if (std::ranges::any_of(a_changes, lacks)) haveSkin = SkinManager::GetSingleton()->LoadSkin(now.activeSkin, skin);
		WithPresetWrite([&](HudPreset& p) {
			for (const auto& c : a_changes) {
				if (c.gameFlag) p.vanillaHud.*c.gameFlag = c.hideGame;
				if (!c.kind) continue;
				std::vector<HudWidgetConfig*> of;
				for (auto& w : p.widgets) {
					if (w.kind == *c.kind) of.push_back(&w);
				}
				const bool any = std::ranges::any_of(of, [](const auto* w) { return w->enabled; });
				auto&      parked = parkedWidgets_[*c.kind];  // under mutex_: the mutator runs with it held
				if (!c.ours) {
					if (any) parked.clear();
					for (auto* w : of) {
						if (w->enabled) parked.push_back(w->id);
						w->enabled = false;
					}
				} else if (!any) {
					bool back = false;
					for (auto* w : of) {
						if (std::ranges::find(parked, w->id) == parked.end()) continue;
						w->enabled = true;
						back = true;
					}
					if (!back && !of.empty()) {
						of.front()->enabled = true;
					} else if (!back) {
						int z = 0;
						for (const auto& w : p.widgets) z = std::max(z, w.zOrder);
						AddPlaced(p, *c.kind, z + 1, haveSkin ? &skin : nullptr);
					}
				}
			}
		}, true);
	}

	int HudLayoutEngine::AddMissingWidgets(std::string& a_outMsg)
	{
		SkinPack skin;
		bool     haveSkin = false;
		{
			const std::string name = GetPresetCopy().activeSkin;
			haveSkin = SkinManager::GetSingleton()->LoadSkin(name, skin);
		}
		int added = 0;
		WithPresetWrite([&](HudPreset& p) {
			static constexpr WidgetKind kAll[] = {
				WidgetKind::HealthBar, WidgetKind::MagickaBar, WidgetKind::StaminaBar, WidgetKind::ShoutCooldown, WidgetKind::OxygenBar,
				WidgetKind::CompassStrip, WidgetKind::TargetBar, WidgetKind::BossBar, WidgetKind::StealthIndicator, WidgetKind::ActiveEffectsList,
				WidgetKind::EquipSlotWidget, WidgetKind::QuickSlotBar, WidgetKind::PlayerInfoClock, WidgetKind::CompanionBars, WidgetKind::NotificationFeed,
				WidgetKind::SurvivalBar, WidgetKind::WeaponChargeBar, WidgetKind::XpProgressBar, WidgetKind::EventBanner
			};
			int z = 0;
			for (const auto& w : p.widgets) z = std::max(z, w.zOrder);
			for (const auto k : kAll) {
				if (std::ranges::any_of(p.widgets, [k](const HudWidgetConfig& w) { return w.kind == k; })) continue;
				AddPlaced(p, k, ++z, haveSkin ? &skin : nullptr);
				++added;
			}
		}, true);
		a_outMsg = added ? std::format("{}: {}", UI::Tr("Widgets added", "Добавлено виджетов"), added) : std::string(UI::Tr("Nothing is missing.", "Всё уже есть."));
		return added;
	}

	bool HudLayoutEngine::SavePreset(std::string_view a_name, std::string& a_outMsg)
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) {
			a_outMsg = UI::Tr("Type a name first.", "Сначала введите имя.");
			return false;
		}
		if (IsStockPreset(clean)) {
			a_outMsg = std::format("{}: {}", clean, UI::Tr("a ready-made preset has this name, choose another", "так называется готовый пресет, выберите другое имя"));
			return false;
		}
		FlushPresetIfDirty();  // under its old name: what was changed there stays there
		HudPreset copy;
		{
			std::unique_lock lk(mutex_);
			if (preset_.stock) preset_.basedOn = preset_.name;
			preset_.stock = false;
			copyBase_.clear();
			copyName_.clear();
			preset_.name = clean;
			preset_.savedAt = FormUtils::FormatTimestampNow();
			PublishLocked();
			copy = preset_;
		}
		const auto path = UserFiles::Own(UserFiles::Json("Presets", clean));
		if (!FormUtils::WriteTextFileAtomic(path, PresetToJson(copy).dump(2))) {
			a_outMsg = UI::Tr("The preset file could not be written.", "Не удалось записать файл пресета.");
			return false;
		}
		{
			std::scoped_lock lk(listMutex_);
			stockKnown_[FormUtils::ToLower(clean)] = false;
		}
		InvalidatePresetList();
		Core::ConfigManager::GetSingleton()->Update([clean](Core::PluginConfig& c) {
			c.activePreset = clean;
		});
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
		dirty_.store(false, std::memory_order_release);
		a_outMsg = std::format("{}: {}", UI::Tr("Saved", "Сохранено"), clean);
		return true;
	}

	bool HudLayoutEngine::PeekPreset(std::string_view a_name, HudPreset& a_out, std::string& a_outMsg) const
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) {
			a_outMsg = "Empty preset name.";
			return false;
		}
		std::ifstream ifs(UserFiles::Find(UserFiles::Json("Presets", clean)), std::ios::binary);
		if (!ifs.is_open()) {
			a_outMsg = std::format("Preset '{}' not found.", clean);
			return false;
		}
		std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
		const auto root = nlohmann::json::parse(raw, nullptr, false, true);
		if (!root.is_object()) {
			a_outMsg = std::format("Invalid JSON in preset '{}'.", clean);
			return false;
		}
		try {
			a_out = PresetFromJson(root, clean);
		} catch (const nlohmann::json::exception& e) {
			a_outMsg = std::format("Preset '{}' has a value of the wrong type ({}).", clean, e.what());
			return false;
		}
		return !a_out.widgets.empty();
	}

	bool HudLayoutEngine::LoadPreset(std::string_view a_name, std::string& a_outMsg)
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) {
			a_outMsg = "Empty preset name.";
			return false;
		}
		const auto path = UserFiles::Find(UserFiles::Json("Presets", clean));
		std::ifstream ifs(path, std::ios::binary);
		if (!ifs.is_open()) {
			a_outMsg = std::format("Preset '{}' not found.", clean);
			return false;
		}
		std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
		const auto root = nlohmann::json::parse(raw, nullptr, false, true);
		if (!root.is_object()) {
			a_outMsg = std::format("Invalid JSON in preset '{}'.", clean);
			return false;
		}
		if (!FormUtils::IEquals(clean, GetPresetCopy().name)) FlushPresetIfDirty();  // the last changes of the preset being left (they waited to be saved)
		HudPreset loaded;
		try {
			loaded = PresetFromJson(root, clean);
		} catch (const nlohmann::json::exception& e) {
			a_outMsg = std::format("Preset '{}' has a value of the wrong type ({}).", clean, e.what());
			logger::error("[HudLayoutEngine] {}", a_outMsg);
			return false;
		}
		if (loaded.widgets.empty()) {
			a_outMsg = std::format("Preset '{}' has no widgets.", clean);
			return false;
		}
		{
			std::vector<std::string> pics;
			for (const auto& w : loaded.widgets) {
				pics.push_back(w.style.bgTexturePath);
				pics.push_back(w.style.frameTexturePath);
			}
			TextureManager::GetSingleton()->Preload(std::move(pics));
		}
		loaded.name = clean;  // a file copied by hand carries the other one's name: saving would go there
		{
			std::unique_lock lk(mutex_);
			if (FormUtils::IEquals(loaded.name, preset_.name)) {
				PushUndoLocked();  // read again from its file: a step back returns the changes
			} else {
				// another preset: "Undo" is for changes, it does not lead back into the one that was left
				undoStack_.clear();
				redoStack_.clear();
			}
			preset_ = std::move(loaded);
			PutOthersLocked();
			selectedId_.clear();
			copyBase_.clear();
			copyName_.clear();
			PublishLocked();
		}
		Core::ConfigManager::GetSingleton()->Update([clean](Core::PluginConfig& c) {
			c.activePreset = clean;
		});
		dirty_.store(false, std::memory_order_release);
		a_outMsg = std::format("{}: {}", UI::Tr("In use", "Используется"), clean);
		return true;
	}

	bool HudLayoutEngine::DeletePreset(std::string_view a_name)
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty() || IsStockPreset(clean)) return false;
		if (FormUtils::IEquals(clean, GetPresetCopy().name)) return false;  // the one in use would be written again
		const bool removed = UserFiles::Erase(UserFiles::Json("Presets", clean));
		if (removed) InvalidatePresetList();
		return removed;
	}

	std::vector<std::string> HudLayoutEngine::ListPresets() const
	{
		std::scoped_lock lk(listMutex_);
		if (presetListValid_) return cachedPresetList_;

		cachedPresetList_ = UserFiles::Names("Presets");
		presetListValid_ = true;
		return cachedPresetList_;
	}

	bool HudLayoutEngine::IsStockPreset(std::string_view a_name) const
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		const std::string key = FormUtils::ToLower(clean);
		{
			std::scoped_lock lk(listMutex_);
			if (const auto it = stockKnown_.find(key); it != stockKnown_.end()) return it->second;
		}
		std::ifstream ifs(UserFiles::Find(UserFiles::Json("Presets", clean)), std::ios::binary);
		if (!ifs.is_open()) return false;  // no such file (yet): not remembered
		const std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
		const auto        at = raw.find("\"stock\"");
		bool              stock = false;
		if (at != std::string::npos) {
			auto i = raw.find_first_not_of(" \t:", at + 7);
			stock = i != std::string::npos && raw.compare(i, 4, "true") == 0;
		}
		std::scoped_lock lk(listMutex_);
		return stockKnown_.try_emplace(key, stock).first->second;  // saved meanwhile: that is the newer word
	}

	std::string HudLayoutEngine::OwnCopyName(const std::string& a_base) const
	{
		const std::string mine = UI::Tr("mine", "моя");
		std::string       name = std::format("{} ({})", a_base, mine);
		for (int n = 2; n < 999 && UserFiles::Exists(UserFiles::Json("Presets", FormUtils::SanitizeFilename(name))); ++n) {
			name = std::format("{} ({} {})", a_base, mine, n);
		}
		return FormUtils::SanitizeFilename(name);
	}

	bool HudLayoutEngine::RestoreOriginal(std::string& a_outMsg)
	{
		const auto now = GetPresetCopy();
		if (now.stock || now.basedOn.empty()) return false;
		HudPreset origin;
		if (!PeekPreset(now.basedOn, origin, a_outMsg)) return false;
		origin.name = now.name;
		origin.stock = false;
		origin.basedOn = now.basedOn;
		origin.vanillaHud.hiddenExternal = now.vanillaHud.hiddenExternal;  // other mods' elements are the player's choice, not the preset's
		origin.vanillaHud.movedExternal = now.vanillaHud.movedExternal;
		WithPresetWrite([&](HudPreset& p) { p = origin; }, true);
		a_outMsg = std::format("{}: {}", UI::Tr("As it was", "Как было"), now.basedOn);
		return true;
	}

	bool HudLayoutEngine::CanResetWidget() const
	{
		std::string base, id;
		{
			std::shared_lock lk(mutex_);
			base = preset_.basedOn;
			id = selectedId_;
			if (base.empty() || id.empty()) return false;
			if (originName_ == base) return origin_ && std::ranges::any_of(origin_->widgets, [&](const HudWidgetConfig& w) { return w.id == id; });
		}
		HudPreset   p;
		std::string msg;
		auto        read = PeekPreset(base, p, msg) ? std::make_shared<const HudPreset>(std::move(p)) : nullptr;
		std::unique_lock lk(mutex_);
		originName_ = base;
		origin_ = read;
		return origin_ && std::ranges::any_of(origin_->widgets, [&](const HudWidgetConfig& w) { return w.id == id; });
	}

	bool HudLayoutEngine::ResetSelectedWidget()
	{
		if (!CanResetWidget()) return false;
		std::shared_ptr<const HudPreset> origin;
		std::string                      id;
		{
			std::shared_lock lk(mutex_);
			origin = origin_;
			id = selectedId_;
		}
		WithPresetWrite([&](HudPreset& p) {
			const auto src = std::ranges::find(origin->widgets, id, &HudWidgetConfig::id);
			const auto dst = std::ranges::find(p.widgets, id, &HudWidgetConfig::id);
			if (src != origin->widgets.end() && dst != p.widgets.end()) *dst = *src;
		}, true);
		return true;
	}

	void HudLayoutEngine::InvalidatePresetList()
	{
		std::scoped_lock lk(listMutex_);
		presetListValid_ = false;
	}

	PreviewTelemetryState HudLayoutEngine::GetPreviewState() const
	{
		std::shared_lock lk(mutex_);
		return previewState_;
	}

	void HudLayoutEngine::SetPreviewState(const PreviewTelemetryState& a_state)
	{
		std::unique_lock lk(mutex_);
		previewState_ = a_state;
	}

	void HudLayoutEngine::MarkPresetDirty()
	{
		// a ready-made preset is not written over: from its first change on it is the player's own copy
		std::string base, name;
		{
			std::shared_lock lk(mutex_);
			if (preset_.stock) {
				base = preset_.name;
				if (copyBase_ == base) name = copyName_;  // the change that made the copy was undone: the same one again
			}
		}
		if (!base.empty()) {
			if (name.empty()) name = OwnCopyName(base);
			{
				std::unique_lock lk(mutex_);
				preset_.stock = false;
				preset_.basedOn = base;
				preset_.name = name;
				preset_.savedAt = FormUtils::FormatTimestampNow();
				copyBase_ = base;
				copyName_ = name;
				PublishLocked();
			}
			{
				std::scoped_lock lk(listMutex_);
				stockKnown_[FormUtils::ToLower(name)] = false;
				presetListValid_ = false;
			}
			UseAsActive(name);
			Game::ProfileAutoSwitcher::GetSingleton()->RenamePreset(base, name);  // what loaded the original loads the copy
			logger::info("[HudLayoutEngine] ready-made preset '{}' changed: kept as '{}'.", base, name);
			ScheduleSave();
			FlushPresetIfDirty();  // its file at once: the list and a reload find it
			return;
		}
		ScheduleSave();
	}

	void HudLayoutEngine::ScheduleSave()
	{
		{
			std::unique_lock lk(mutex_);
			lastDirtyAt_ = std::chrono::steady_clock::now();
		}
		dirty_.store(true, std::memory_order_release);
	}

	void HudLayoutEngine::MaybeAutoSavePreset()
	{
		if (!dirty_.load(std::memory_order_acquire)) return;
		std::chrono::steady_clock::time_point last;
		{
			std::shared_lock lk(mutex_);
			last = lastDirtyAt_;
		}
		if (std::chrono::steady_clock::now() - last >= std::chrono::milliseconds(600)) {
			FlushPresetIfDirty();
		}
	}

	void HudLayoutEngine::FlushPresetIfDirty()
	{
		if (!dirty_.exchange(false, std::memory_order_acq_rel)) return;
		const auto p = GetPresetCopy();
		if (p.stock) return;
		const std::string clean = FormUtils::SanitizeFilename(p.name.empty() ? "EleriumDefault" : p.name);
		const auto path = UserFiles::Own(UserFiles::Json("Presets", clean));
		FormUtils::WriteTextFileAtomicAsync(path, PresetToJson(p).dump(2));
	}
}
