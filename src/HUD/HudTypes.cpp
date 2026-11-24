#include "HUD/HudTypes.h"
#include "Utils/FormUtils.h"

namespace Elerium::HUD
{
	namespace
	{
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
	}

	const char* WidgetKindName(WidgetKind a_kind)
	{
		switch (a_kind) {
		case WidgetKind::HealthBar: return "Health Bar";
		case WidgetKind::MagickaBar: return "Magicka Bar";
		case WidgetKind::StaminaBar: return "Stamina Bar";
		case WidgetKind::ShoutCooldown: return "Shout Cooldown";
		case WidgetKind::TargetBar: return "Target / Boss Bar";
		case WidgetKind::CompassStrip: return "Compass Strip";
		case WidgetKind::StealthIndicator: return "Stealth Eye";
		case WidgetKind::ActiveEffectsList: return "Active Effects";
		case WidgetKind::EquipmentSummary: return "Equipped Gear";
		case WidgetKind::PlayerInfoClock: return "Clock / Gold / Carry";
		case WidgetKind::CustomGlobalBar: return "Custom Global Bar";
		case WidgetKind::PerfStats: return "FPS & Perf Stats";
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
		case FillDirection::CenterOut: return "Center Out";
		case FillDirection::BottomToTop: return "Bottom -> Top";
		case FillDirection::TopToBottom: return "Top -> Bottom";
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
		}
		return "Always Visible";
	}

	WidgetRect ComputeWidgetRect(
		const HudWidgetConfig& a_w,
		ImVec2                 a_displaySize,
		float                  a_safeMarginX,
		float                  a_safeMarginY)
	{
		const float effW = std::max(16.0f, a_w.width * std::clamp(a_w.scale, 0.4f, 3.0f));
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
		const float effW = std::max(16.0f, a_w.width * std::clamp(a_w.scale, 0.4f, 3.0f));
		const float effH = std::max(6.0f, a_w.height * std::clamp(a_w.scale, 0.4f, 3.0f));
		const ImVec2 anc = AnchorScreenPoint(a_w.anchor, a_displaySize, a_safeMarginX, a_safeMarginY);
		float fx = 0.0f, fy = 0.0f;
		AnchorPivotFactors(a_w.anchor, fx, fy);
		return ImVec2(a_topLeft.x + fx * effW - anc.x, a_topLeft.y + fy * effH - anc.y);
	}

	nlohmann::json WidgetToJson(const HudWidgetConfig& a_w)
	{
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
			{ "customGlobalEdid", a_w.customGlobalEdid },
			{ "customMin", RoundFloatJson(a_w.customMin) },
			{ "customMax", RoundFloatJson(a_w.customMax) },
			{ "visibility", {
				{ "mode", static_cast<int>(a_w.visibility.mode) },
				{ "hideInMenus", a_w.visibility.hideInMenus },
				{ "hideInDialogue", a_w.visibility.hideInDialogue },
				{ "minOpacity", RoundFloatJson(a_w.visibility.minOpacity) },
				{ "maxOpacity", RoundFloatJson(a_w.visibility.maxOpacity) },
				{ "fadeInSpeed", RoundFloatJson(a_w.visibility.fadeInSpeed) },
				{ "fadeOutSpeed", RoundFloatJson(a_w.visibility.fadeOutSpeed) }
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
				{ "bgTexturePath", a_w.style.bgTexturePath },
				{ "frameTexturePath", a_w.style.frameTexturePath }
			}}
		};
	}

	HudWidgetConfig WidgetFromJson(const nlohmann::json& a_j)
	{
		HudWidgetConfig w;
		if (!a_j.is_object()) return w;
		w.id = a_j.value("id", "");
		w.label = a_j.value("label", "Widget");
		w.kind = static_cast<WidgetKind>(std::clamp(a_j.value("kind", 0), 0, static_cast<int>(WidgetKind::PerfStats)));
		w.enabled = a_j.value("enabled", true);
		w.locked = a_j.value("locked", false);
		w.zOrder = a_j.value("zOrder", 0);
		w.anchor = static_cast<AnchorPoint>(std::clamp(a_j.value("anchor", 0), 0, static_cast<int>(AnchorPoint::BottomRight)));
		w.offsetX = a_j.value("offsetX", 40.0f);
		w.offsetY = a_j.value("offsetY", 40.0f);
		w.width = std::clamp(a_j.value("width", 260.0f), 16.0f, 3840.0f);
		w.height = std::clamp(a_j.value("height", 18.0f), 6.0f, 2160.0f);
		w.scale = std::clamp(a_j.value("scale", 1.0f), 0.4f, 3.0f);
		w.fillDir = static_cast<FillDirection>(std::clamp(a_j.value("fillDir", 0), 0, static_cast<int>(FillDirection::TopToBottom)));
		w.barShape = static_cast<BarShape>(std::clamp(a_j.value("barShape", 0), 0, static_cast<int>(BarShape::Segmented)));
		w.textLayout = static_cast<TextLayout>(std::clamp(a_j.value("textLayout", 2), 0, static_cast<int>(TextLayout::Below)));
		w.customGlobalEdid = a_j.value("customGlobalEdid", "");
		w.customMin = a_j.value("customMin", 0.0f);
		w.customMax = a_j.value("customMax", 100.0f);

		if (a_j.contains("visibility") && a_j["visibility"].is_object()) {
			const auto& v = a_j["visibility"];
			w.visibility.mode = static_cast<VisibilityMode>(std::clamp(v.value("mode", 0), 0, static_cast<int>(VisibilityMode::InCombatOrDamaged)));
			w.visibility.hideInMenus = v.value("hideInMenus", true);
			w.visibility.hideInDialogue = v.value("hideInDialogue", true);
			w.visibility.minOpacity = std::clamp(v.value("minOpacity", 0.0f), 0.0f, 1.0f);
			w.visibility.maxOpacity = std::clamp(v.value("maxOpacity", 0.95f), 0.0f, 1.0f);
			w.visibility.fadeInSpeed = std::clamp(v.value("fadeInSpeed", 8.0f), 0.5f, 30.0f);
			w.visibility.fadeOutSpeed = std::clamp(v.value("fadeOutSpeed", 3.0f), 0.2f, 30.0f);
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
			w.style.bgTexturePath = s.value("bgTexturePath", "");
			w.style.frameTexturePath = s.value("frameTexturePath", "");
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
			{ "version", 1 },
			{ "name", a_p.name },
			{ "author", a_p.author },
			{ "savedAt", a_p.savedAt },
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
