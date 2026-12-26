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
		ExternalPluginWidget = 21,
		QuickSlotBar = 22,  // the player's quick slots (Game::QuickSlots)
		EventBanner = 23    // quests, skills, places: what the game announces (Game::GameEvents)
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
		RadialArc,
		// 0.5: appended (JSON stores the number)
		Pill,      // capsule, fully rounded ends
		Beveled,   // cut corners
		Dots,      // a row of pips (segments = count)
		Line,      // thin glowing line, text above it
		Ornate,    // sharp bar, double frame, diamond end caps
		Orb,       // globe that fills from the bottom with a liquid surface
		COUNT
	};

	enum class GradientMode : std::uint8_t
	{
		Axis = 0,    // start -> end along the fill direction
		Solid,       // start colour only
		Cross,       // start on top -> end at the bottom (glossy tube)
		ThreeStop,   // start -> mid -> end
		ByValue,     // the whole fill shifts from end (empty) to start (full)
		COUNT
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
		DiamondCross,
		SlotSquares  // a row of square slots with captions (as the quick slot bar)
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

	// How one kind of compass marker looks (quest, waypoint, enemy, location...).
	struct MarkerLook
	{
		std::string          icon;                 // a texture for it (Data-relative, Icons-relative or absolute); empty = the set's / drawn
		std::array<float, 4> tint{ 1, 1, 1, 1 };
		bool                 useTint{ false };     // recolour the icon / glyph
		float                scale{ 1.0f };
		bool                 hidden{ false };

		bool operator==(const MarkerLook&) const = default;
	};
	inline constexpr int kMarkerKinds = 8;  // Game::CompassMarkerKind

	struct CompassOptions
	{
		// Icons for the markers: "" = Icons/compass, "*drawn" = Elerium's own glyphs,
		// any other name = Icons/compass_sets/<name> (a set from a mod or the player's own).
		std::string                            markerSet;
		std::array<MarkerLook, kMarkerKinds>   looks{};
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
		// the text's distance from the bar: outside (above / below / left / right) and inside from the
		// bar's ends; -1 = the built-in spacing (3 px above / below, 6 px beside, inside by the shape)
		float textGap{ -1.0f };
		float textInset{ -1.0f };
		bool  showTextShadow{ true };
		bool  showValueNumbers{ true };
		bool  showPercent{ false };
		bool  enablePhantom{ true };
		float phantomHoldSec{ 0.40f };
		float phantomSpeed{ 2.2f };
		bool  pulseWhenLow{ false };
		float lowThreshold{ 0.25f };

		// gradients and light effects (0.5)
		GradientMode gradient{ GradientMode::Axis };
		ImVec4       fillColorMid{ 0.0f, 0.0f, 0.0f, 0.0f };  // alpha 0 = automatic (bright blend of start/end)
		bool         gloss{ false };        // glassy highlight on the upper half
		bool         sheen{ false };        // light sweeping along the fill
		bool         glow{ false };         // soft halo around the fill
		bool         leadingEdge{ false };  // bright cap where the fill ends
		bool         ticks{ false };        // 25 / 50 / 75 % marks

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
		// slot squares / quick slot bar
		bool            vertical{ false };
		float           slotSpacing{ 4.0f };
		bool            showKeys{ true };
		bool            showCounts{ true };
		bool            showEmpty{ true };
		bool            showNames{ false };
		bool            use3DIcons{ true };
		int             quickFirst{ 0 };   // first quick slot shown (0-based)
		int             quickCount{ 10 };  // how many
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

	// another mod's HUD element moved / scaled in Studio: an offset in screen fractions and a scale,
	// over where the mod itself puts it ("skyui:<swf>" or "menu:<menu name>")
	struct ExternalTransform
	{
		std::string key;
		float       x{ 0.0f };
		float       y{ 0.0f };
		float       scale{ 1.0f };
		bool        operator==(const ExternalTransform&) const = default;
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
		// 0.5: the rest of the vanilla HUD
		bool hideActivatePrompt{ false };  // "E  Take  Iron Sword" by the crosshair
		bool hideSubtitles{ false };
		bool hideNotifications{ false };   // the messages top left
		bool hideQuestUpdates{ false };    // quest started / completed / objective lines
		bool hideLevelMeter{ false };      // the skill / level progress bar
		bool hideLocationName{ false };    // "Discovered: ..." / the location's name
		bool hideArrowCount{ false };
		bool hideQuestMarker{ false };     // the floating quest marker over a target
		bool hideTutorials{ false };
		// other mods' HUD elements: "skyui:<widget .swf>" or "menu:<menu name>"
		std::vector<std::string> hiddenExternal;
		std::vector<ExternalTransform> movedExternal;

		bool operator==(const VanillaHudFlags&) const = default;
	};

	// What a widget of one kind shows (target, boss, shout, level, stealth, info, feed, companions,
	// performance). Each kind reads the fields that mean something to it.
	struct KindOptions
	{
		bool  showName{ true };        // target / boss / companions: the name; shout: its name
		bool  showLevel{ true };       // target / boss: "Lv."; level progress: the level; info: the level
		bool  recolorFriendly{ true }; // target: green when not hostile
		bool  showCooldown{ true };    // shout: seconds left / "ready"
		bool  showStateText{ true };   // stealth: hidden / caution / detected
		bool  showTime{ true };        // info
		bool  showGold{ true };
		bool  showWeight{ true };
		bool  showDate{ true };
		int   maxRows{ 0 };            // feed / companions / performance: 0 = as many as fit
		bool  newestFirst{ true };     // feed
		bool  showIcons{ true };       // feed / companions
		bool  showSummons{ true };     // companions: summoned creatures too
		float rowSpacing{ -1.0f };     // feed / companions: px between rows (-1 = built-in)
		bool  evQuests{ true };        // events: which are shown
		bool  evSkills{ true };
		bool  evWords{ true };
		bool  evPlaces{ true };
		float evSeconds{ 0.0f };       // events: how long each stays; 0 = as long as it takes to read
		bool  operator==(const KindOptions&) const = default;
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
		KindOptions       kindOpts{};
		std::string       externalPlugin;
		std::string       externalKey;
	};

	// The Tab menu (tween menu) of the preset: how it is laid out and what it lists. Its colours and
	// shapes are the window skin's (MenuSkin, group "tween").
	struct TweenEntryConfig
	{
		std::string id;          // "skills", "inventory"... or "json:<file>" for a TweenMenu option file
		int         category{ 0 };  // 0 top, 1 left, 2 right, 3 bottom
		int         order{ 0 };
		bool        hidden{ false };
	};
	struct TweenLayout
	{
		int                           style{ 0 };  // 0 a cross (four plates round the centre), 1 a column
		float                         scale{ 1.0f };
		float                         offsetX{ 0.0f };  // of the screen width
		float                         offsetY{ 0.0f };  // of the screen height
		float                         spread{ 1.0f };   // how far the plates stand from the centre
		std::array<std::string, 4>    names{};          // the four sides; empty = the default name
		std::vector<TweenEntryConfig> entries;          // empty = the default arrangement
	};
	nlohmann::json TweenLayoutToJson(const TweenLayout& a_t);
	TweenLayout    TweenLayoutFromJson(const nlohmann::json& a_j);

	// The sleep / wait panel of the preset ("sleepWait"). Colours: the Tab menu's skin (group "tween").
	struct SleepWaitLayout
	{
		int   style{ 0 };        // 0 a band, 1 a 24-hour dial, 2 a 12-hour dial, 3 a compact box
		float scale{ 1.0f };
		float offsetX{ 0.0f };   // of the screen width
		float offsetY{ 0.0f };   // of the screen height
		bool  showDate{ true };  // the date and time on top
		bool  showQuick{ true }; // the quick choices (1, 4, 8, 24, till morning, till evening)
		bool  showEnd{ true };   // the hour it ends
		bool  dayNight{ true };  // dials: day and night shaded on the face
		bool  allNumbers{ false };  // dials: every hour numbered (else every third)
		int   timeFormat{ 0 };      // 0 auto (AM / PM when the UI is English), 1 24-hour, 2 12-hour AM / PM
	};
	nlohmann::json  SleepWaitLayoutToJson(const SleepWaitLayout& a_s);
	SleepWaitLayout SleepWaitLayoutFromJson(const nlohmann::json& a_j);

	struct HudPreset
	{
		std::string                  name{ "EleriumDefault" };
		std::string                  author{ "Elerium UI" };
		std::string                  savedAt;
		std::string                  activeSkin{ "EleriumObsidian" };
		// a ready-made preset (shipped with the mod or a bundle): never written over. The first change turns
		// it into the player's own copy, which remembers what it was made from ("put it back as it was").
		bool                         stock{ false };
		std::string                  basedOn;
		float                        safeZoneMarginX{ 0.0f };  // 0..0.35 normalized width
		float                        safeZoneMarginY{ 0.0f };  // 0..0.35 normalized height
		VanillaHudFlags              vanillaHud{};
		WorldHudConfig               worldHud{};
		TweenLayout                  tween{};
		SleepWaitLayout              sleepWait{};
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

	// Shapes the 3D enemy bars can draw (they predate the 0.5 shapes).
	inline BarShape ToWorldBarShape(BarShape a_shape) noexcept
	{
		switch (a_shape) {
		case BarShape::Rounded:
		case BarShape::Skewed:
		case BarShape::Sharp:
		case BarShape::Segmented:
		case BarShape::Chevron:
			return a_shape;
		case BarShape::Pill:
		case BarShape::Orb:
			return BarShape::Rounded;
		case BarShape::Dots:
			return BarShape::Segmented;
		default:
			return BarShape::Sharp;
		}
	}

	const char* GradientModeName(GradientMode a_mode);

	const char* WidgetKindName(WidgetKind a_kind);   // English: ids
	const char* WidgetKindTitle(WidgetKind a_kind);  // the UI language
	// a widget's name as shown: the plain names of the ready-made presets ("Health") in the UI language,
	// a preset's own ("Vitality") and the player's as written
	const char* WidgetLabel(const std::string& a_label);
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

	// Widgets drawn as a row of square slots (the quick slot bar, equipment in "Slot Squares"): their
	// box follows the slots, so the frame in Studio is exactly the squares.
	bool IsSlotSquares(const HudWidgetConfig& a_w) noexcept;
	void FitSlotSquares(HudWidgetConfig& a_w);  // width / height from the slot size, spacing, count, names
	// a box dragged in Studio (widget units) -> the slot size; a_useW / a_useH: which sides were dragged
	void SlotSquaresFromBox(HudWidgetConfig& a_w, float a_width, float a_height, bool a_useW, bool a_useH);

	nlohmann::json  WidgetToJson(const HudWidgetConfig& a_w);
	HudWidgetConfig WidgetFromJson(const nlohmann::json& a_j);
	nlohmann::json  PresetToJson(const HudPreset& a_p);
	HudPreset       PresetFromJson(const nlohmann::json& a_j, std::string_view a_fallbackName = "Unnamed");
}
