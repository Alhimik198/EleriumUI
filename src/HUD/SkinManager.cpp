#include "HUD/SkinManager.h"
#include "Utils/FormUtils.h"

namespace Elerium::HUD
{
	namespace
	{
		nlohmann::json SkinToJson(const SkinPack& s)
		{
			return {
				{ "format", "EleriumUI-Skin" },
				{ "version", 1 },
				{ "name", s.name },
				{ "author", s.author },
				{ "description", s.description },
				{ "barShape", static_cast<int>(s.barShape) },
				{ "rounding", RoundFloatJson(s.rounding) },
				{ "skewDeg", RoundFloatJson(s.skewDeg) },
				{ "borderThickness", RoundFloatJson(s.borderThickness) },
				{ "segments", s.segments },
				{ "showTextShadow", s.showTextShadow },
				{ "sliceMargin", RoundFloatJson(s.sliceMargin) },
				{ "bgTexturePath", s.bgTexturePath },
				{ "frameTexturePath", s.frameTexturePath },
				{ "colors", {
					{ "healthStart", ColorToJson(s.healthStart) },
					{ "healthEnd", ColorToJson(s.healthEnd) },
					{ "magickaStart", ColorToJson(s.magickaStart) },
					{ "magickaEnd", ColorToJson(s.magickaEnd) },
					{ "staminaStart", ColorToJson(s.staminaStart) },
					{ "staminaEnd", ColorToJson(s.staminaEnd) },
					{ "shoutStart", ColorToJson(s.shoutStart) },
					{ "shoutEnd", ColorToJson(s.shoutEnd) },
					{ "targetStart", ColorToJson(s.targetStart) },
					{ "targetEnd", ColorToJson(s.targetEnd) },
					{ "neutralStart", ColorToJson(s.neutralStart) },
					{ "neutralEnd", ColorToJson(s.neutralEnd) },
					{ "phantomColor", ColorToJson(s.phantomColor) },
					{ "bgColor", ColorToJson(s.bgColor) },
					{ "borderColor", ColorToJson(s.borderColor) },
					{ "textColor", ColorToJson(s.textColor) }
				}}
			};
		}

		SkinPack SkinFromJson(const nlohmann::json& j, std::string_view fallback)
		{
			SkinPack s;
			s.name = std::string(fallback);
			if (!j.is_object()) return s;
			s.name = j.value("name", s.name);
			s.author = j.value("author", "User");
			s.description = j.value("description", "");
			s.barShape = static_cast<BarShape>(std::clamp(j.value("barShape", 1), 0, static_cast<int>(BarShape::RadialArc)));
			s.rounding = std::clamp(j.value("rounding", 4.0f), 0.0f, 32.0f);
			s.skewDeg = std::clamp(j.value("skewDeg", -14.0f), -25.0f, 25.0f);
			s.borderThickness = std::clamp(j.value("borderThickness", 1.2f), 0.0f, 8.0f);
			s.segments = std::clamp(j.value("segments", 10), 2, 40);
			s.showTextShadow = j.value("showTextShadow", true);
			s.sliceMargin = std::clamp(j.value("sliceMargin", 0.0f), 0.0f, 64.0f);
			s.bgTexturePath = j.value("bgTexturePath", "");
			s.frameTexturePath = j.value("frameTexturePath", "");
			if (j.contains("colors") && j["colors"].is_object()) {
				const auto& c = j["colors"];
				s.healthStart = ColorFromJson(c.value("healthStart", nlohmann::json{}), s.healthStart);
				s.healthEnd = ColorFromJson(c.value("healthEnd", nlohmann::json{}), s.healthEnd);
				s.magickaStart = ColorFromJson(c.value("magickaStart", nlohmann::json{}), s.magickaStart);
				s.magickaEnd = ColorFromJson(c.value("magickaEnd", nlohmann::json{}), s.magickaEnd);
				s.staminaStart = ColorFromJson(c.value("staminaStart", nlohmann::json{}), s.staminaStart);
				s.staminaEnd = ColorFromJson(c.value("staminaEnd", nlohmann::json{}), s.staminaEnd);
				s.shoutStart = ColorFromJson(c.value("shoutStart", nlohmann::json{}), s.shoutStart);
				s.shoutEnd = ColorFromJson(c.value("shoutEnd", nlohmann::json{}), s.shoutEnd);
				s.targetStart = ColorFromJson(c.value("targetStart", nlohmann::json{}), s.targetStart);
				s.targetEnd = ColorFromJson(c.value("targetEnd", nlohmann::json{}), s.targetEnd);
				s.neutralStart = ColorFromJson(c.value("neutralStart", nlohmann::json{}), s.neutralStart);
				s.neutralEnd = ColorFromJson(c.value("neutralEnd", nlohmann::json{}), s.neutralEnd);
				s.phantomColor = ColorFromJson(c.value("phantomColor", nlohmann::json{}), s.phantomColor);
				s.bgColor = ColorFromJson(c.value("bgColor", nlohmann::json{}), s.bgColor);
				s.borderColor = ColorFromJson(c.value("borderColor", nlohmann::json{}), s.borderColor);
				s.textColor = ColorFromJson(c.value("textColor", nlohmann::json{}), s.textColor);
			}
			return s;
		}
	}

	SkinManager* SkinManager::GetSingleton()
	{
		static SkinManager instance;
		return &instance;
	}

	std::filesystem::path SkinManager::GetSkinsDirectory()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "Skins";
	}

	std::vector<SkinPack> SkinManager::BuildInSkins()
	{
		std::vector<SkinPack> out;

		SkinPack obsidian;
		obsidian.name = "EleriumObsidian";
		obsidian.description = "Signature cyan/obsidian sci-fantasy skewed bars";
		out.push_back(obsidian);

		SkinPack nordic;
		nordic.name = "NordicSlate";
		nordic.description = "Sharp steel borders with muted Nordic parchment contrast";
		nordic.barShape = BarShape::Sharp;
		nordic.skewDeg = 0.0f;
		nordic.borderThickness = 1.6f;
		nordic.bgColor = ImVec4(0.07f, 0.07f, 0.08f, 0.85f);
		nordic.borderColor = ImVec4(0.66f, 0.62f, 0.52f, 0.90f);
		nordic.textColor = ImVec4(0.95f, 0.92f, 0.85f, 1.0f);
		nordic.healthStart = ImVec4(0.76f, 0.18f, 0.18f, 1.0f);
		nordic.healthEnd = ImVec4(0.46f, 0.10f, 0.12f, 1.0f);
		nordic.magickaStart = ImVec4(0.24f, 0.48f, 0.78f, 1.0f);
		nordic.magickaEnd = ImVec4(0.14f, 0.28f, 0.50f, 1.0f);
		nordic.staminaStart = ImVec4(0.26f, 0.64f, 0.36f, 1.0f);
		nordic.staminaEnd = ImVec4(0.14f, 0.38f, 0.20f, 1.0f);
		out.push_back(nordic);

		SkinPack untarnished;
		untarnished.name = "UntarnishedMinimal";
		untarnished.description = "Ultra-clean dark glass bars with crisp thin hairline borders";
		untarnished.barShape = BarShape::Sharp;
		untarnished.skewDeg = 0.0f;
		untarnished.borderThickness = 1.0f;
		untarnished.bgColor = ImVec4(0.03f, 0.03f, 0.04f, 0.68f);
		untarnished.borderColor = ImVec4(0.82f, 0.85f, 0.90f, 0.45f);
		untarnished.healthStart = ImVec4(0.84f, 0.24f, 0.26f, 0.96f);
		untarnished.healthEnd = ImVec4(0.68f, 0.16f, 0.20f, 0.96f);
		untarnished.phantomColor = ImVec4(0.95f, 0.92f, 0.82f, 0.78f);
		out.push_back(untarnished);

		SkinPack truehud;
		truehud.name = "TrueHudClassic";
		truehud.description = "Tapered chevron silhouettes inspired by TrueHUD";
		truehud.barShape = BarShape::Chevron;
		truehud.skewDeg = 0.0f;
		truehud.borderThickness = 1.4f;
		truehud.bgColor = ImVec4(0.05f, 0.05f, 0.06f, 0.82f);
		truehud.borderColor = ImVec4(0.55f, 0.58f, 0.64f, 0.85f);
		out.push_back(truehud);

		SkinPack arcane;
		arcane.name = "ArcaneSegmented";
		arcane.description = "Rounded segmented tactical bars with luminous teal accents";
		arcane.barShape = BarShape::Segmented;
		arcane.rounding = 5.0f;
		arcane.skewDeg = 0.0f;
		arcane.segments = 10;
		arcane.borderColor = ImVec4(0.24f, 0.78f, 0.92f, 0.85f);
		arcane.shoutStart = ImVec4(0.32f, 0.96f, 0.88f, 1.0f);
		arcane.shoutEnd = ImVec4(0.14f, 0.58f, 0.82f, 1.0f);
		out.push_back(arcane);

		return out;
	}

	void SkinManager::EnsureBuiltInSkinsExist()
	{
		const auto dir = GetSkinsDirectory();
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);
		for (const auto& s : BuildInSkins()) {
			const auto path = dir / FormUtils::Utf8ToPath(s.name + ".json");
			if (!std::filesystem::exists(path, ec)) {
				FormUtils::WriteTextFileAtomic(path, SkinToJson(s).dump(2));
			}
		}
		InvalidateSkinList();
	}

	bool SkinManager::LoadSkin(std::string_view a_name, SkinPack& a_out) const
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) return false;
		const auto path = GetSkinsDirectory() / FormUtils::Utf8ToPath(clean + ".json");
		std::ifstream ifs(path, std::ios::binary);
		if (!ifs.is_open()) return false;
		std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
		const auto root = nlohmann::json::parse(raw, nullptr, false, true);
		if (!root.is_object()) return false;
		a_out = SkinFromJson(root, clean);
		return true;
	}

	bool SkinManager::SaveSkinFromPreset(std::string_view a_name, const HudPreset& a_preset, std::string& a_outMsg)
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) {
			a_outMsg = "Empty skin name.";
			return false;
		}
		SkinPack s;
		s.name = clean;
		s.author = a_preset.author.empty() ? "User" : a_preset.author;
		s.description = std::format("Extracted from preset '{}'", a_preset.name);

		bool pickedCommon = false;
		for (const auto& w : a_preset.widgets) {
			if (!pickedCommon && (w.kind == WidgetKind::HealthBar || w.kind == WidgetKind::MagickaBar || w.kind == WidgetKind::StaminaBar)) {
				s.barShape = IsRadialShape(w.barShape) ? BarShape::Rounded : w.barShape;
				s.rounding = w.style.rounding;
				s.skewDeg = w.style.skewDeg;
				s.borderThickness = w.style.borderThickness;
				s.segments = w.style.segments;
				s.showTextShadow = w.style.showTextShadow;
				s.sliceMargin = w.style.sliceMargin;
				s.bgTexturePath = w.style.bgTexturePath;
				s.frameTexturePath = w.style.frameTexturePath;
				s.phantomColor = w.style.phantomColor;
				s.bgColor = w.style.bgColor;
				s.borderColor = w.style.borderColor;
				s.textColor = w.style.textColor;
				pickedCommon = true;
			}
			if (w.kind == WidgetKind::HealthBar) { s.healthStart = w.style.fillColorStart; s.healthEnd = w.style.fillColorEnd; }
			else if (w.kind == WidgetKind::MagickaBar) { s.magickaStart = w.style.fillColorStart; s.magickaEnd = w.style.fillColorEnd; }
			else if (w.kind == WidgetKind::StaminaBar) { s.staminaStart = w.style.fillColorStart; s.staminaEnd = w.style.fillColorEnd; }
			else if (w.kind == WidgetKind::ShoutCooldown) { s.shoutStart = w.style.fillColorStart; s.shoutEnd = w.style.fillColorEnd; }
			else if (w.kind == WidgetKind::TargetBar || w.kind == WidgetKind::BossBar) {
				s.targetStart = w.style.fillColorStart;
				s.targetEnd = w.style.fillColorEnd;
			} else if (w.kind == WidgetKind::CustomGlobalBar || w.kind == WidgetKind::SurvivalBar) {
				s.neutralStart = w.style.fillColorStart;
				s.neutralEnd = w.style.fillColorEnd;
			}
		}

		const auto dir = GetSkinsDirectory();
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);
		if (!FormUtils::WriteTextFileAtomic(dir / FormUtils::Utf8ToPath(clean + ".json"), SkinToJson(s).dump(2))) {
			a_outMsg = "Failed to write skin pack file.";
			return false;
		}
		InvalidateSkinList();
		a_outMsg = std::format("Saved skin '{}'.", clean);
		return true;
	}

	void SkinManager::ApplySkinToPreset(HudPreset& a_preset, const SkinPack& a_skin) const
	{
		a_preset.activeSkin = a_skin.name;
		for (auto& w : a_preset.widgets) {
			if (!IsRadialShape(w.barShape)) {
				w.barShape = a_skin.barShape;
			}
			w.style.rounding = a_skin.rounding;
			w.style.skewDeg = a_skin.skewDeg;
			w.style.borderThickness = a_skin.borderThickness;
			w.style.segments = a_skin.segments;
			w.style.showTextShadow = a_skin.showTextShadow;
			w.style.sliceMargin = a_skin.sliceMargin;
			w.style.bgTexturePath = a_skin.bgTexturePath;
			w.style.frameTexturePath = a_skin.frameTexturePath;
			w.style.phantomColor = a_skin.phantomColor;
			w.style.bgColor = a_skin.bgColor;
			w.style.borderColor = a_skin.borderColor;
			w.style.textColor = a_skin.textColor;

			switch (w.kind) {
			case WidgetKind::HealthBar:
			case WidgetKind::CompanionBars:
				w.style.fillColorStart = a_skin.healthStart;
				w.style.fillColorEnd = a_skin.healthEnd;
				break;
			case WidgetKind::MagickaBar:
			case WidgetKind::WeaponChargeBar:
			case WidgetKind::OxygenBar:
				w.style.fillColorStart = a_skin.magickaStart;
				w.style.fillColorEnd = a_skin.magickaEnd;
				break;
			case WidgetKind::StaminaBar:
				w.style.fillColorStart = a_skin.staminaStart;
				w.style.fillColorEnd = a_skin.staminaEnd;
				break;
			case WidgetKind::ShoutCooldown:
			case WidgetKind::CompassStrip:
			case WidgetKind::StealthIndicator:
			case WidgetKind::ActiveEffectsList:
			case WidgetKind::EquipmentSummary:
			case WidgetKind::EquipSlotWidget:
				w.style.fillColorStart = a_skin.shoutStart;
				w.style.fillColorEnd = a_skin.shoutEnd;
				break;
			case WidgetKind::TargetBar:
			case WidgetKind::BossBar:
				w.style.fillColorStart = a_skin.targetStart;
				w.style.fillColorEnd = a_skin.targetEnd;
				break;
			default:
				w.style.fillColorStart = a_skin.neutralStart;
				w.style.fillColorEnd = a_skin.neutralEnd;
				break;
			}
		}

		auto& eb = a_preset.worldHud.enemyBars;
		if (!IsRadialShape(a_skin.barShape)) eb.barShape = a_skin.barShape;
		eb.hostileStart = a_skin.targetStart;
		eb.hostileEnd = a_skin.targetEnd;
		eb.allyStart = a_skin.staminaStart;
		eb.allyEnd = a_skin.staminaEnd;
		eb.neutralStart = a_skin.neutralStart;
		eb.neutralEnd = a_skin.neutralEnd;
		eb.bgColor = a_skin.bgColor;
		eb.borderColor = a_skin.borderColor;
	}

	std::vector<std::string> SkinManager::ListSkins() const
	{
		std::scoped_lock lk(mutex_);
		if (listValid_) return cachedList_;

		cachedList_.clear();
		const auto dir = GetSkinsDirectory();
		std::error_code ec;
		if (std::filesystem::exists(dir, ec)) {
			for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
				if (ec || !e.is_regular_file(ec)) continue;
				if (FormUtils::EndsWithIgnoreCase(FormUtils::PathToUtf8(e.path().extension()), ".json")) {
					cachedList_.push_back(FormUtils::PathToUtf8(e.path().stem()));
				}
			}
			std::ranges::sort(cachedList_, [](const std::string& a, const std::string& b) {
				return FormUtils::ToLower(a) < FormUtils::ToLower(b);
			});
		}
		listValid_ = true;
		return cachedList_;
	}

	void SkinManager::InvalidateSkinList()
	{
		std::scoped_lock lk(mutex_);
		listValid_ = false;
	}
}
