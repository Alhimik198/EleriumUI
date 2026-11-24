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
		PerfStats
	};

	enum class FillDirection : std::uint8_t
	{
		LeftToRight = 0,
		RightToLeft,
		CenterOut,
		BottomToTop,
		TopToBottom
	};

	enum class BarShape : std::uint8_t
	{
		Rounded = 0,
		Skewed,
		Sharp,
		Segmented
	};

	enum class TextLayout : std::uint8_t
	{
		None = 0,
		InsideCenter,
		InsideSplit,
		Above,
		Below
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
		InCombatOrDamaged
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
		float skewDeg{ 0.0f };  // -25..25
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

		std::string bgTexturePath;
		std::string frameTexturePath;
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

		// CustomGlobalBar data binding
		std::string    customGlobalEdid;
		float          customMin{ 0.0f };
		float          customMax{ 100.0f };
	};

	struct HudPreset
	{
		std::string                  name{ "EleriumDefault" };
		std::string                  author{ "Elerium UI" };
		std::string                  savedAt;
		float                        safeZoneMarginX{ 0.0f };  // 0..0.35 normalized width
		float                        safeZoneMarginY{ 0.0f };  // 0..0.35 normalized height
		VanillaHudFlags              vanillaHud{};
		std::vector<HudWidgetConfig> widgets;
	};

	struct WidgetRect
	{
		ImVec2 min{};
		ImVec2 max{};
		ImVec2 anchorPx{};
	};

	const char* WidgetKindName(WidgetKind a_kind);
	const char* AnchorPointName(AnchorPoint a_anchor);
	const char* FillDirectionName(FillDirection a_dir);
	const char* BarShapeName(BarShape a_shape);
	const char* TextLayoutName(TextLayout a_layout);
	const char* VisibilityModeName(VisibilityMode a_mode);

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

	nlohmann::json WidgetToJson(const HudWidgetConfig& a_w);
	HudWidgetConfig WidgetFromJson(const nlohmann::json& a_j);
	nlohmann::json PresetToJson(const HudPreset& a_p);
	HudPreset      PresetFromJson(const nlohmann::json& a_j, std::string_view a_fallbackName = "Unnamed");
}
