#pragma once

namespace Elerium::HUD
{
	enum class AnchorPoint : std::uint8_t
	{
		TopLeft = 0,
		TopCenter,
		TopRight,
		MiddleLeft,
		Center,
		MiddleRight,
		BottomLeft,
		BottomCenter,
		BottomRight
	};

	// Existing 0..11 MUST preserve numeric values for v1 preset JSON compatibility.
	enum class WidgetKind : std::uint8_t
	{
		HealthBar = 0,
		MagickaBar,
		StaminaBar,
		ShoutCooldown,
		TargetBar,
		CompassStrip,
		StealthIndicator,
		ActiveEffectsList,
		EquipmentSummary,
		PlayerInfoClock,
		CustomGlobalBar,
		PerfStats,
		ActorValueBar = 12,
		SurvivalBar,
		WeaponChargeBar,
		OxygenBar,
		XpProgressBar,
		EquipSlotWidget,
		CompanionBars,
		BossBar,
		NotificationFeed,
		ExternalPluginWidget = 21
	};

	enum class FillDirection : std::uint8_t
	{
		LeftToRight = 0,
		RightToLeft,
		CenterOut,
		BottomToTop,
		TopToBottom,
		VerticalCenterOut
	};

	enum class BarShape : std::uint8_t
	{
		Rounded = 0,
		Skewed,
		Sharp,
		Segmented,
		Chevron,
		RadialRing,
		RadialArc
	};

	enum class TextLayout : std::uint8_t
	{
		None = 0,
		InsideCenter,
		InsideSplit,
		Above,
		Below,
		Left,
		Right
	};

	enum class VisibilityMode : std::uint8_t
	{
		Always = 0,
		InCombat,
		WeaponDrawn,
		Sneaking,
		WhenDamaged,
		HasTarget,
		HasActiveEffects,
		InCombatOrDamaged,
		OutOfCombat = 8,
		BelowThreshold,
		AboveThreshold,
		Swimming,
		Underwater,
		OnMount,
		HasBoss,
		HasCompanions
	};

	enum class DisplayMode : std::uint8_t
	{
		TextOnly = 0,
		IconOnly,
		IconAndText,
		IconTopTextBottom,
		DiamondCross
	};

	enum class EquipSlotTarget : std::uint8_t
	{
		AllSummary = 0,
		RightHand,
		LeftHand,
		ShoutOrPower,
		Ammo,
		LoadoutCross
	};

	enum class DataSourceKind : std::uint8_t
	{
		TESGlobal = 0,
		ActorValue,
		ActorValuePctOfMax,
		SurvivalPreset,
		ComputedStat,
		InventoryItemCount
	};

	enum class SurvivalPreset : std::uint8_t
	{
		CC_Hunger = 0,
		CC_Cold,
		CC_Exhaustion,
		SunHelm_Hunger,
		SunHelm_Thirst,
		SunHelm_Fatigue,
		SunHelm_Cold,
		Frostfall_Exposure,
		Frostfall_Wetness,
		WarmthRating
	};

	enum class ComputedStatKind : std::uint8_t
	{
		EncumbrancePct = 0,
		RightChargePct,
		LeftChargePct,
		ArmorRating,
		WarmthRating,
		DragonSouls,
		GoldCount,
		AmmoCount,
		XpPct,
		OxygenPct,
		ActiveBuffCount,
		SpeedMult,
		CritChance,
		MagicResist,
		FireResist,
		FrostResist,
		ShockResist,
		PoisonResist
	};

	enum class ValueFormat : std::uint8_t
	{
		Auto = 0,
		CurrentSlashMax,
		CurrentOnly,
		Percent,
		StageName,
		StageAndPercent,
		StageAndValue
	};

	enum class ConditionKind : std::uint8_t
	{
		InCombat = 0,
		WeaponDrawn,
		Sneaking,
		Swimming,
		Underwater,
		OnMount,
		Sprinting,
		HasTarget,
		HasBoss,
		HasCompanions,
		HasPerk,
		HasSpell,
		HasEquippedForm,
		EquippedWeaponCategory,
		ActorValueCompare,
		GlobalCompare,
		HasKeywordOnPlayer
	};

	enum class CompareOp : std::uint8_t
	{
		Greater = 0,
		GreaterEq,
		Less,
		LessEq,
		Equal,
		NotEqual
	};

	enum class WeaponCategory : std::uint8_t
	{
		AnyMelee = 0,
		OneHanded,
		TwoHanded,
		BowOrCrossbow,
		Spell,
		Staff,
		Shield,
		Unarmed
	};

	struct ConditionClause
	{
		ConditionKind  kind{ ConditionKind::InCombat };
		bool           negate{ false };
		CompareOp      op{ CompareOp::GreaterEq };
		float          compareValue{ 0.0f };
		std::uint32_t  actorValueId{ 24 };  // RE::ActorValue::kHealth
		WeaponCategory weaponCat{ WeaponCategory::AnyMelee };
		std::string    formSpec;
	};

	struct ConditionGroup
	{
		bool                         enabled{ false };
		bool                         matchAll{ true };  // true = AND, false = OR
		std::vector<ConditionClause> clauses;
	};

	struct CompassOptions
	{
		float fovDeg{ 150.0f };
		bool  showQuestMarkers{ true };
		bool  showCustomWaypoint{ true };
		bool  showLocations{ true };
		bool  showUndiscoveredLocations{ true };
		bool  showEnemies{ true };
		bool  showDistanceMeters{ true };
		bool  showElevationArrows{ true };
		bool  showFocusedObjective{ true };
		float maxLocationDistance{ 12000.0f };
		float maxEnemyDistance{ 3500.0f };
		float iconScale{ 1.0f };
		int   maxMarkers{ 24 };

		bool operator==(const CompassOptions&) const = default;
	};

	struct VisibilityRule
	{
		VisibilityMode mode{ VisibilityMode::Always };
		bool           hideInMenus{ true };
		bool           hideInDialogue{ true };
		float          minOpacity{ 0.0f };
		float          maxOpacity{ 0.95f };
		float          fadeInSpeed{ 8.0f };
		float          fadeOutSpeed{ 3.0f };
		float          thresholdPct{ 0.75f };
		ConditionGroup conditions{};
	};

	struct WidgetStyle
	{
		ImVec4 fillColorStart{ 0.86f, 0.22f, 0.24f, 1.0f };
		ImVec4 fillColorEnd{ 0.65f, 0.12f, 0.16f, 1.0f };
		ImVec4 phantomColor{ 0.98f, 0.72f, 0.30f, 0.85f };
		ImVec4 bgColor{ 0.04f, 0.05f, 0.07f, 0.78f };
		ImVec4 borderColor{ 0.30f, 0.38f, 0.48f, 0.85f };
		ImVec4 textColor{ 0.96f, 0.97f, 0.99f, 1.0f };

		float rounding{ 4.0f };
		float borderThickness{ 1.2f };
		float skewDeg{ 0.0f };            // -25..25
		int   segments{ 10 };
		float fontScale{ 1.0f };
		bool  showTextShadow{ true };
		bool  showValueNumbers{ true };
		bool  showPercent{ false };
		bool  enablePhantom{ true };
		float phantomHoldSec{ 0.40f };
		float phantomSpeed{ 2.2f };
		bool  pulseWhenLow{ false };
		float lowThreshold{ 0.25f };

		float       sliceMargin{ 0.0f };          // > 0 enables 9-slice framing for bg/frame textures
		float       radialThickness{ 8.0f };      // Ring/arc stroke width in px
		float       radialStartAngleDeg{ -90.0f };
		std::string bgTexturePath;
		std::string frameTexturePath;
	};

	struct ItemWidgetOptions
	{
		DisplayMode     displayMode{ DisplayMode::IconAndText };
		EquipSlotTarget slotTarget{ EquipSlotTarget::AllSummary };
		float           iconSize{ 24.0f };
		bool            horizontalLayout{ false };
		bool            showDamage{ true };
		bool            showMagickaCost{ true };
		bool            showChargeBar{ true };
		bool            showPoison{ true };
		bool            showAmmoCount{ true };
		bool            showSchoolTag{ true };
		bool            showWeaponType{ false };
		std::string     customIconPath;
	};

	struct ValueStage
	{
		float       minPct{ 0.0f };
		std::string label;
		ImVec4      color{ 1.0f, 1.0f, 1.0f, 1.0f };
	};

	struct DataSourceBinding
	{
		DataSourceKind   sourceKind{ DataSourceKind::TESGlobal };
		std::string      globalEdid;
		std::uint32_t    actorValueId{ 39 };  // RE::ActorValue::kDamageResist
		SurvivalPreset   survivalPreset{ SurvivalPreset::CC_Hunger };
		ComputedStatKind computedStat{ ComputedStatKind::ArmorRating };
		std::string      itemFormSpec;
		bool             weaponLeftHand{ false };
		float            minVal{ 0.0f };
		float            maxVal{ 100.0f };
		bool             invertFill{ false };
		ValueFormat      valueFormat{ ValueFormat::Auto };
		std::vector<ValueStage> stages;
	};

	struct EnemyBarsConfig
	{
		bool     enabled{ true };
		bool     showHostiles{ true };
		bool     showAllies{ true };
		bool     showNeutrals{ false };
		bool     onlyInCombatOrDamaged{ true };
		bool     showCrosshairTarget{ true };
		bool     losCheck{ true };
		float    maxDistance{ 2800.0f };
		int      maxBars{ 14 };
		float    barWidth{ 112.0f };
		float    barHeight{ 9.0f };
		float    verticalOffset{ 18.0f };
		bool     scaleWithDistance{ true };
		float    minScale{ 0.65f };
		float    maxScale{ 1.15f };
		bool     showName{ true };
		bool     showLevel{ true };
		bool     showHpNumbers{ false };
		bool     showSubBars{ false };
		bool     showPhantomTrail{ true };
		BarShape barShape{ BarShape::Skewed };

		ImVec4 hostileStart{ 0.90f, 0.20f, 0.22f, 1.0f };
		ImVec4 hostileEnd{ 0.58f, 0.09f, 0.14f, 1.0f };
		ImVec4 allyStart{ 0.28f, 0.80f, 0.46f, 1.0f };
		ImVec4 allyEnd{ 0.14f, 0.48f, 0.26f, 1.0f };
		ImVec4 neutralStart{ 0.92f, 0.72f, 0.24f, 1.0f };
		ImVec4 neutralEnd{ 0.65f, 0.44f, 0.10f, 1.0f };
		ImVec4 bossAccent{ 0.98f, 0.78f, 0.28f, 1.0f };
		ImVec4 bgColor{ 0.04f, 0.05f, 0.07f, 0.78f };
		ImVec4 borderColor{ 0.30f, 0.38f, 0.48f, 0.85f };
	};

	struct FloatingDamageConfig
	{
		bool  enabled{ true };
		bool  showPlayerDealt{ true };
		bool  showPlayerTaken{ true };
		bool  showNpcVsNpc{ false };
		bool  showHealing{ true };
		bool  showBlocked{ true };
		bool  showTypeIcon{ true };
		float aggregateDotSec{ 0.0f };
		float durationSec{ 1.35f };
		float fontScale{ 1.25f };
		float critScaleMul{ 1.45f };
		float initialSpeedY{ -115.0f };
		float arcGravity{ 195.0f };
		float spreadX{ 52.0f };

		ImVec4 colorNormal{ 0.96f, 0.96f, 0.98f, 1.0f };
		ImVec4 colorCrit{ 1.00f, 0.82f, 0.20f, 1.0f };
		ImVec4 colorSneak{ 0.96f, 0.52f, 0.98f, 1.0f };
		ImVec4 colorPowerAttack{ 1.00f, 0.48f, 0.18f, 1.0f };
		ImVec4 colorBlocked{ 0.62f, 0.72f, 0.84f, 1.0f };
		ImVec4 colorFire{ 1.00f, 0.40f, 0.14f, 1.0f };
		ImVec4 colorFrost{ 0.34f, 0.84f, 1.00f, 1.0f };
		ImVec4 colorShock{ 0.56f, 0.62f, 1.00f, 1.0f };
		ImVec4 colorPoison{ 0.46f, 0.92f, 0.28f, 1.0f };
		ImVec4 colorHeal{ 0.32f, 0.94f, 0.52f, 1.0f };
		ImVec4 colorPlayerTaken{ 0.95f, 0.20f, 0.24f, 1.0f };
	};

	struct HitMarkerConfig
	{
		bool   enabled{ true };
		float  size{ 10.0f };
		float  durationSec{ 0.18f };
		float  thickness{ 2.0f };
		ImVec4 colorNormal{ 0.95f, 0.96f, 0.98f, 0.95f };
		ImVec4 colorCrit{ 1.00f, 0.82f, 0.22f, 1.00f };
		ImVec4 colorKill{ 0.98f, 0.24f, 0.26f, 1.00f };
	};

	struct WorldHudConfig
	{
		EnemyBarsConfig      enemyBars{};
		FloatingDamageConfig floatingDamage{};
		HitMarkerConfig      hitMarker{};
	};

	struct VanillaHudFlags
	{
		bool hideHealth{ false };
		bool hideMagicka{ false };
		bool hideStamina{ false };
		bool hideCompass{ false };
		bool hideShout{ false };
		bool hideStealth{ false };
		bool hideCrosshair{ false };
		bool hideEnemyHealth{ false };
		bool hideChargeMeters{ false };

		bool operator==(const VanillaHudFlags&) const = default;
	};

	struct HudWidgetConfig
	{
		std::string    id;
		std::string    label;
		WidgetKind     kind{ WidgetKind::HealthBar };
		bool           enabled{ true };
		bool           locked{ false };
		int            zOrder{ 0 };

		AnchorPoint    anchor{ AnchorPoint::BottomLeft };
		float          offsetX{ 40.0f };
		float          offsetY{ 40.0f };
		float          width{ 260.0f };
		float          height{ 18.0f };
		float          scale{ 1.0f };

		FillDirection  fillDir{ FillDirection::LeftToRight };
		BarShape       barShape{ BarShape::Rounded };
		TextLayout     textLayout{ TextLayout::InsideSplit };
		VisibilityRule visibility{};
		WidgetStyle    style{};

		// Legacy fields kept synchronized with dataBinding for v1 compatibility
		std::string       customGlobalEdid;
		float             customMin{ 0.0f };
		float             customMax{ 100.0f };

		DataSourceBinding dataBinding{};
		ItemWidgetOptions itemOpts{};
		CompassOptions    compassOpts{};
		std::string       externalPlugin;
		std::string       externalKey;
	};

	struct HudPreset
	{
		std::string                  name{ "EleriumDefault" };
		std::string                  author{ "Elerium UI" };
		std::string                  savedAt;
		std::string                  activeSkin{ "EleriumObsidian" };
		float                        safeZoneMarginX{ 0.0f };  // 0..0.35 normalized width
		float                        safeZoneMarginY{ 0.0f };  // 0..0.35 normalized height
		VanillaHudFlags              vanillaHud{};
		WorldHudConfig               worldHud{};
		std::vector<HudWidgetConfig> widgets;
	};

	struct WidgetRect
	{
		ImVec2 min{};
		ImVec2 max{};
		ImVec2 anchorPx{};
	};

	inline bool IsVerticalDirection(FillDirection a_dir) noexcept
	{
		return a_dir == FillDirection::BottomToTop ||
		       a_dir == FillDirection::TopToBottom ||
		       a_dir == FillDirection::VerticalCenterOut;
	}

	inline bool IsRadialShape(BarShape a_shape) noexcept
	{
		return a_shape == BarShape::RadialRing || a_shape == BarShape::RadialArc;
	}

	const char* WidgetKindName(WidgetKind a_kind);
	const char* AnchorPointName(AnchorPoint a_anchor);
	const char* FillDirectionName(FillDirection a_dir);
	const char* BarShapeName(BarShape a_shape);
	const char* TextLayoutName(TextLayout a_layout);
	const char* VisibilityModeName(VisibilityMode a_mode);
	const char* DisplayModeName(DisplayMode a_mode);
	const char* EquipSlotTargetName(EquipSlotTarget a_target);
	const char* DataSourceKindName(DataSourceKind a_kind);
	const char* SurvivalPresetName(SurvivalPreset a_preset);
	const char* ComputedStatName(ComputedStatKind a_stat);
	const char* ValueFormatName(ValueFormat a_fmt);
	const char* ConditionKindName(ConditionKind a_kind);
	const char* CompareOpName(CompareOp a_op);
	const char* WeaponCategoryName(WeaponCategory a_cat);

	double         RoundFloatJson(float a_v);
	nlohmann::json ColorToJson(const ImVec4& a_c);
	ImVec4         ColorFromJson(const nlohmann::json& a_j, const ImVec4& a_fallback);

	WidgetRect ComputeWidgetRect(
		const HudWidgetConfig& a_w,
		ImVec2                 a_displaySize,
		float                  a_safeMarginX,
		float                  a_safeMarginY);

	ImVec2 ComputeOffsetForTopLeft(
		const HudWidgetConfig& a_w,
		ImVec2                 a_topLeft,
		ImVec2                 a_displaySize,
		float                  a_safeMarginX,
		float                  a_safeMarginY);

	nlohmann::json  WidgetToJson(const HudWidgetConfig& a_w);
	HudWidgetConfig WidgetFromJson(const nlohmann::json& a_j);
	nlohmann::json  PresetToJson(const HudPreset& a_p);
	HudPreset       PresetFromJson(const nlohmann::json& a_j, std::string_view a_fallbackName = "Unnamed");
}
