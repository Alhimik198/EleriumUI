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
				{ "gradient", static_cast<int>(s.gradient) },
				{ "gloss", s.gloss },
				{ "sheen", s.sheen },
				{ "glow", s.glow },
				{ "leadingEdge", s.leadingEdge },
				{ "ticks", s.ticks },
				{ "colors", {
					{ "healthMid", ColorToJson(s.healthMid) },
					{ "magickaMid", ColorToJson(s.magickaMid) },
					{ "staminaMid", ColorToJson(s.staminaMid) },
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
					{ "textColor", ColorToJson(s.textColor) },
					{ "accentStart", ColorToJson(s.accentStart) },
					{ "accentEnd", ColorToJson(s.accentEnd) }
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
			s.barShape = static_cast<BarShape>(std::clamp(j.value("barShape", 1), 0, static_cast<int>(BarShape::COUNT) - 1));
			s.rounding = std::clamp(j.value("rounding", 4.0f), 0.0f, 32.0f);
			s.skewDeg = std::clamp(j.value("skewDeg", -14.0f), -25.0f, 25.0f);
			s.borderThickness = std::clamp(j.value("borderThickness", 1.2f), 0.0f, 8.0f);
			s.segments = std::clamp(j.value("segments", 10), 2, 40);
			s.showTextShadow = j.value("showTextShadow", true);
			s.sliceMargin = std::clamp(j.value("sliceMargin", 0.0f), 0.0f, 64.0f);
			s.bgTexturePath = j.value("bgTexturePath", "");
			s.frameTexturePath = j.value("frameTexturePath", "");
			s.gradient = static_cast<GradientMode>(std::clamp(j.value("gradient", 0), 0, static_cast<int>(GradientMode::COUNT) - 1));
			s.gloss = j.value("gloss", false);
			s.sheen = j.value("sheen", false);
			s.glow = j.value("glow", false);
			s.leadingEdge = j.value("leadingEdge", false);
			s.ticks = j.value("ticks", false);
			if (j.contains("colors") && j["colors"].is_object()) {
				const auto& c = j["colors"];
				s.healthMid = ColorFromJson(c.value("healthMid", nlohmann::json{}), s.healthMid);
				s.magickaMid = ColorFromJson(c.value("magickaMid", nlohmann::json{}), s.magickaMid);
				s.staminaMid = ColorFromJson(c.value("staminaMid", nlohmann::json{}), s.staminaMid);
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
				s.accentStart = ColorFromJson(c.value("accentStart", nlohmann::json{}), s.accentStart);
				s.accentEnd = ColorFromJson(c.value("accentEnd", nlohmann::json{}), s.accentEnd);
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

		// The inventory's own look, the default for the HUD too: near-black warm glass, brass hairline
		// frames, parchment text, deep fills with a soft gloss and a gold leading edge.
		SkinPack hearth;
		hearth.name = "EleriumHearth";
		hearth.description = "The inventory's look: dark warm glass, brass frames, parchment text";
		hearth.barShape = BarShape::Rounded;
		hearth.rounding = 3.0f;
		hearth.skewDeg = 0.0f;
		hearth.borderThickness = 1.0f;
		hearth.gradient = GradientMode::ThreeStop;
		hearth.gloss = true;
		hearth.leadingEdge = true;
		hearth.bgColor = ImVec4(0.063f, 0.059f, 0.055f, 0.86f);
		hearth.borderColor = ImVec4(0.47f, 0.40f, 0.30f, 0.80f);
		hearth.textColor = ImVec4(0.94f, 0.91f, 0.85f, 1.0f);
		hearth.healthStart = ImVec4(0.84f, 0.24f, 0.18f, 1.0f);
		hearth.healthMid = ImVec4(0.62f, 0.12f, 0.09f, 1.0f);
		hearth.healthEnd = ImVec4(0.36f, 0.06f, 0.05f, 1.0f);
		hearth.magickaStart = ImVec4(0.36f, 0.56f, 0.90f, 1.0f);
		hearth.magickaMid = ImVec4(0.18f, 0.32f, 0.66f, 1.0f);
		hearth.magickaEnd = ImVec4(0.08f, 0.14f, 0.36f, 1.0f);
		hearth.staminaStart = ImVec4(0.50f, 0.76f, 0.34f, 1.0f);
		hearth.staminaMid = ImVec4(0.28f, 0.52f, 0.20f, 1.0f);
		hearth.staminaEnd = ImVec4(0.12f, 0.28f, 0.10f, 1.0f);
		hearth.shoutStart = ImVec4(0.93f, 0.76f, 0.42f, 1.0f);
		hearth.shoutEnd = ImVec4(0.62f, 0.44f, 0.20f, 1.0f);
		hearth.targetStart = ImVec4(0.84f, 0.24f, 0.18f, 1.0f);
		hearth.targetEnd = ImVec4(0.40f, 0.07f, 0.06f, 1.0f);
		hearth.neutralStart = ImVec4(0.93f, 0.76f, 0.42f, 1.0f);
		hearth.neutralEnd = ImVec4(0.66f, 0.46f, 0.20f, 1.0f);
		hearth.phantomColor = ImVec4(0.96f, 0.84f, 0.56f, 0.80f);
		out.push_back(hearth);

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

		// ---- 0.5: gradient / effect skins ----
		auto rgb = [](int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); };

		SkinPack infernal;
		infernal.name = "InfernalGold";
		infernal.description = "Molten three-colour fills in gold-framed glass, made for orbs";
		infernal.barShape = BarShape::Ornate;
		infernal.skewDeg = 0.0f;
		infernal.borderThickness = 1.4f;
		infernal.gradient = GradientMode::ThreeStop;
		infernal.gloss = true;
		infernal.glow = true;
		infernal.bgColor = rgb(14, 8, 6, 0.88f);
		infernal.borderColor = rgb(196, 152, 82, 0.95f);
		infernal.textColor = rgb(250, 236, 205);
		infernal.healthStart = rgb(255, 92, 60);
		infernal.healthMid = rgb(196, 24, 22);
		infernal.healthEnd = rgb(84, 6, 10);
		infernal.magickaStart = rgb(120, 170, 255);
		infernal.magickaMid = rgb(40, 84, 214);
		infernal.magickaEnd = rgb(14, 22, 92);
		infernal.staminaStart = rgb(214, 236, 120);
		infernal.staminaMid = rgb(96, 172, 52);
		infernal.staminaEnd = rgb(26, 74, 22);
		infernal.phantomColor = rgb(255, 214, 140, 0.85f);
		out.push_back(infernal);

		SkinPack ashen;
		ashen.name = "AshenSouls";
		ashen.description = "Long thin bars, muted embers and a bright leading edge";
		ashen.barShape = BarShape::Sharp;
		ashen.skewDeg = 0.0f;
		ashen.borderThickness = 1.0f;
		ashen.gradient = GradientMode::Cross;
		ashen.leadingEdge = true;
		ashen.bgColor = rgb(10, 9, 8, 0.80f);
		ashen.borderColor = rgb(150, 132, 104, 0.80f);
		ashen.textColor = rgb(232, 224, 206);
		ashen.healthStart = rgb(196, 52, 40);
		ashen.healthEnd = rgb(110, 22, 18);
		ashen.magickaStart = rgb(76, 108, 196);
		ashen.magickaEnd = rgb(34, 48, 110);
		ashen.staminaStart = rgb(92, 150, 76);
		ashen.staminaEnd = rgb(42, 80, 34);
		ashen.phantomColor = rgb(236, 196, 120, 0.80f);
		out.push_back(ashen);

		SkinPack neon;
		neon.name = "NeonSynth";
		neon.description = "Capsules with a sweeping sheen and a neon halo";
		neon.barShape = BarShape::Pill;
		neon.skewDeg = 0.0f;
		neon.borderThickness = 1.0f;
		neon.gradient = GradientMode::Axis;
		neon.sheen = true;
		neon.glow = true;
		neon.gloss = true;
		neon.bgColor = rgb(10, 6, 22, 0.80f);
		neon.borderColor = rgb(222, 120, 255, 0.70f);
		neon.textColor = rgb(246, 236, 255);
		neon.healthStart = rgb(255, 60, 140);
		neon.healthEnd = rgb(255, 150, 80);
		neon.magickaStart = rgb(60, 140, 255);
		neon.magickaEnd = rgb(180, 90, 255);
		neon.staminaStart = rgb(40, 240, 190);
		neon.staminaEnd = rgb(140, 255, 90);
		neon.shoutStart = rgb(90, 255, 255);
		neon.shoutEnd = rgb(255, 90, 255);
		neon.phantomColor = rgb(255, 255, 255, 0.55f);
		out.push_back(neon);

		SkinPack dwemer;
		dwemer.name = "DwemerBrass";
		dwemer.description = "Bevelled brass gauges with quarter ticks and polished glass";
		dwemer.barShape = BarShape::Beveled;
		dwemer.skewDeg = 0.0f;
		dwemer.borderThickness = 1.6f;
		dwemer.gradient = GradientMode::Cross;
		dwemer.gloss = true;
		dwemer.ticks = true;
		dwemer.bgColor = rgb(22, 16, 10, 0.88f);
		dwemer.borderColor = rgb(200, 150, 80, 0.95f);
		dwemer.textColor = rgb(252, 232, 196);
		dwemer.healthStart = rgb(232, 86, 52);
		dwemer.healthEnd = rgb(132, 34, 18);
		dwemer.magickaStart = rgb(84, 176, 214);
		dwemer.magickaEnd = rgb(28, 86, 120);
		dwemer.staminaStart = rgb(210, 190, 90);
		dwemer.staminaEnd = rgb(120, 96, 30);
		dwemer.neutralStart = rgb(230, 170, 80);
		dwemer.neutralEnd = rgb(140, 90, 30);
		out.push_back(dwemer);

		SkinPack aurora;
		aurora.name = "FrostAurora";
		aurora.description = "Pips shifting through aurora colours";
		aurora.barShape = BarShape::Dots;
		aurora.skewDeg = 0.0f;
		aurora.segments = 14;
		aurora.borderThickness = 0.8f;
		aurora.gradient = GradientMode::ThreeStop;
		aurora.gloss = true;
		aurora.glow = true;
		aurora.bgColor = rgb(8, 14, 22, 0.70f);
		aurora.borderColor = rgb(170, 220, 255, 0.45f);
		aurora.textColor = rgb(230, 246, 255);
		aurora.healthStart = rgb(255, 120, 150);
		aurora.healthMid = rgb(230, 60, 120);
		aurora.healthEnd = rgb(150, 40, 200);
		aurora.magickaStart = rgb(80, 210, 255);
		aurora.magickaMid = rgb(70, 130, 255);
		aurora.magickaEnd = rgb(150, 90, 255);
		aurora.staminaStart = rgb(120, 255, 200);
		aurora.staminaMid = rgb(60, 220, 160);
		aurora.staminaEnd = rgb(40, 160, 220);
		out.push_back(aurora);

		SkinPack ember;
		ember.name = "EmberSunset";
		ember.description = "Warm sunset gradients on skewed blades";
		ember.barShape = BarShape::Skewed;
		ember.skewDeg = -18.0f;
		ember.borderThickness = 1.0f;
		ember.gradient = GradientMode::ThreeStop;
		ember.leadingEdge = true;
		ember.bgColor = rgb(18, 10, 10, 0.80f);
		ember.borderColor = rgb(255, 170, 110, 0.55f);
		ember.healthStart = rgb(255, 210, 90);
		ember.healthMid = rgb(255, 110, 60);
		ember.healthEnd = rgb(190, 30, 70);
		ember.magickaStart = rgb(255, 150, 210);
		ember.magickaMid = rgb(170, 90, 230);
		ember.magickaEnd = rgb(70, 50, 180);
		ember.staminaStart = rgb(255, 230, 140);
		ember.staminaMid = rgb(170, 220, 90);
		ember.staminaEnd = rgb(50, 150, 90);
		out.push_back(ember);

		SkinPack daedric;
		daedric.name = "DaedricBlood";
		daedric.description = "Black chevrons, blood-red fills that darken as you lose health";
		daedric.barShape = BarShape::Chevron;
		daedric.skewDeg = 0.0f;
		daedric.borderThickness = 1.4f;
		daedric.gradient = GradientMode::ByValue;
		daedric.glow = true;
		daedric.bgColor = rgb(6, 4, 4, 0.90f);
		daedric.borderColor = rgb(150, 30, 26, 0.90f);
		daedric.textColor = rgb(255, 226, 216);
		daedric.healthStart = rgb(236, 40, 34);
		daedric.healthEnd = rgb(90, 8, 10);
		daedric.magickaStart = rgb(170, 60, 220);
		daedric.magickaEnd = rgb(60, 12, 90);
		daedric.staminaStart = rgb(220, 120, 40);
		daedric.staminaEnd = rgb(90, 36, 10);
		daedric.targetStart = rgb(236, 40, 34);
		daedric.targetEnd = rgb(90, 8, 10);
		daedric.phantomColor = rgb(255, 120, 80, 0.80f);
		out.push_back(daedric);

		SkinPack royal;
		royal.name = "RoyalGlass";
		royal.description = "Soft capsules of tinted glass; health turns from emerald to ruby";
		royal.barShape = BarShape::Pill;
		royal.skewDeg = 0.0f;
		royal.borderThickness = 1.0f;
		royal.gradient = GradientMode::ByValue;
		royal.gloss = true;
		royal.leadingEdge = true;
		royal.bgColor = rgb(12, 12, 18, 0.72f);
		royal.borderColor = rgb(236, 226, 190, 0.55f);
		royal.textColor = rgb(250, 248, 240);
		royal.healthStart = rgb(70, 220, 120);
		royal.healthEnd = rgb(230, 50, 60);
		royal.magickaStart = rgb(110, 170, 255);
		royal.magickaEnd = rgb(110, 60, 200);
		royal.staminaStart = rgb(240, 220, 110);
		royal.staminaEnd = rgb(220, 110, 40);
		out.push_back(royal);

		// ---- 0.5: genre skins (moods of well-known games, own colours and shapes) ----
		auto skin = [&](const char* a_name, const char* a_desc, BarShape a_shape, GradientMode a_grad, ImVec4 a_bg, ImVec4 a_border, ImVec4 a_text,
		                ImVec4 a_h0, ImVec4 a_h1, ImVec4 a_m0, ImVec4 a_m1, ImVec4 a_s0, ImVec4 a_s1) -> SkinPack& {
			SkinPack s;
			s.name = a_name;
			s.description = a_desc;
			s.barShape = a_shape;
			s.skewDeg = 0.0f;
			s.borderThickness = 1.0f;
			s.gradient = a_grad;
			s.bgColor = a_bg;
			s.borderColor = a_border;
			s.textColor = a_text;
			s.healthStart = a_h0;
			s.healthEnd = a_h1;
			s.magickaStart = a_m0;
			s.magickaEnd = a_m1;
			s.staminaStart = a_s0;
			s.staminaEnd = a_s1;
			s.targetStart = a_h0;
			s.targetEnd = a_h1;
			out.push_back(s);
			return out.back();
		};
		{
			// monster-hunter silver: brushed steel bevels, muted blood and frost
			auto& s = skin("SilverHunter", "Brushed-steel bevels, muted blood and frost - a monster hunter's kit", BarShape::Beveled, GradientMode::Cross,
				rgb(10, 11, 12, 0.86f), rgb(186, 190, 196, 0.85f), rgb(232, 234, 236), rgb(196, 44, 40), rgb(96, 16, 18), rgb(96, 140, 200),
				rgb(36, 60, 110), rgb(196, 186, 120), rgb(110, 100, 56));
			s.gloss = true;
			s.borderThickness = 1.3f;
		}
		{
			// wasteland terminal: one amber phosphor colour, segmented, scanline ticks
			auto& s = skin("PipAmber", "Wasteland terminal: amber phosphor segments with tick marks", BarShape::Segmented, GradientMode::Solid,
				rgb(14, 9, 2, 0.80f), rgb(255, 182, 66, 0.75f), rgb(255, 196, 92), rgb(255, 182, 66), rgb(200, 120, 30), rgb(255, 196, 92),
				rgb(200, 130, 40), rgb(255, 210, 120), rgb(210, 150, 60));
			s.segments = 14;
			s.ticks = true;
			s.glow = true;
			s.phantomColor = rgb(255, 236, 180, 0.70f);
		}
		{
			// space-marine shield: white-cyan energy chevrons over a red health strip
			auto& s = skin("VanguardShield", "Sci-fi armour: cyan energy shield segments, red health strip under it", BarShape::Chevron, GradientMode::Axis,
				rgb(4, 10, 16, 0.70f), rgb(150, 230, 255, 0.70f), rgb(220, 248, 255), rgb(255, 80, 70), rgb(160, 20, 30), rgb(120, 230, 255),
				rgb(40, 140, 220), rgb(240, 250, 255), rgb(130, 200, 240));
			s.sheen = true;
			s.leadingEdge = true;
		}
		{
			// adventure hearts: red pips with a pale outline, green stamina wheel
			auto& s = skin("HeartPips", "Adventure classic: a row of red pips for health, green stamina, blue magic", BarShape::Dots, GradientMode::Cross,
				rgb(20, 8, 8, 0.55f), rgb(255, 236, 220, 0.85f), rgb(255, 246, 236), rgb(255, 70, 80), rgb(190, 20, 40), rgb(90, 160, 255),
				rgb(40, 80, 200), rgb(120, 230, 110), rgb(40, 150, 60));
			s.segments = 10;
			s.gloss = true;
			s.borderThickness = 1.4f;
		}
		{
			// netrunner: acid yellow and cyan skewed slabs, sheen sweep
			auto& s = skin("Netrunner", "Neon city: acid-yellow and cyan skewed slabs with a sweeping sheen", BarShape::Skewed, GradientMode::Axis,
				rgb(8, 6, 14, 0.82f), rgb(250, 236, 60, 0.85f), rgb(250, 246, 200), rgb(255, 60, 90), rgb(150, 10, 60), rgb(60, 240, 255),
				rgb(20, 110, 200), rgb(250, 236, 60), rgb(190, 150, 20));
			s.skewDeg = -18.0f;
			s.sheen = true;
			s.leadingEdge = true;
		}
		{
			// MMO unit frames: classic green health, blue mana, yellow energy, numbers inside
			auto& s = skin("GuildFrames", "MMO unit frames: green health, blue mana, yellow energy, glossy with numbers", BarShape::Rounded, GradientMode::Cross,
				rgb(6, 6, 8, 0.85f), rgb(120, 110, 90, 0.90f), rgb(255, 255, 255), rgb(90, 220, 70), rgb(30, 120, 20), rgb(70, 130, 255),
				rgb(20, 50, 170), rgb(255, 220, 60), rgb(190, 140, 10));
			s.rounding = 2.0f;
			s.gloss = true;
			s.borderThickness = 1.5f;
		}
		{
			// gothic hunt: thin blood bars that darken as you bleed, a pale gold hairline
			auto& s = skin("GothicHunt", "Gothic hunt: thin blood-red bars that darken as you bleed, pale gold hairline", BarShape::Sharp, GradientMode::ByValue,
				rgb(6, 4, 4, 0.80f), rgb(200, 170, 110, 0.60f), rgb(236, 224, 200), rgb(200, 30, 36), rgb(70, 6, 10), rgb(150, 140, 200),
				rgb(60, 50, 110), rgb(210, 200, 150), rgb(90, 80, 50));
			s.phantomColor = rgb(255, 210, 170, 0.85f);
			s.borderThickness = 0.8f;
		}
		{
			// northern runes: carved stone frames, teal rune glow
			auto& s = skin("NorseRune", "Northern myth: carved double frames, teal rune glow, ember health", BarShape::Ornate, GradientMode::ThreeStop,
				rgb(10, 12, 12, 0.86f), rgb(140, 200, 190, 0.85f), rgb(226, 240, 236), rgb(255, 110, 60), rgb(110, 20, 10), rgb(90, 230, 210),
				rgb(20, 80, 100), rgb(230, 210, 140), rgb(110, 90, 40));
			s.healthMid = rgb(200, 40, 24);
			s.magickaMid = rgb(40, 160, 160);
			s.staminaMid = rgb(170, 150, 70);
			s.glow = true;
			s.borderThickness = 1.4f;
		}
		{
			// arcade: flat saturated blocks, no light effects
			auto& s = skin("RetroArcade", "Arcade cabinet: flat saturated blocks, thick black outline, no gloss", BarShape::Segmented, GradientMode::Solid,
				rgb(0, 0, 0, 0.90f), rgb(0, 0, 0, 1.0f), rgb(255, 255, 255), rgb(255, 40, 40), rgb(255, 40, 40), rgb(40, 120, 255),
				rgb(40, 120, 255), rgb(255, 230, 0), rgb(255, 230, 0));
			s.segments = 20;
			s.borderThickness = 2.4f;
		}
		{
			// the zone: olive and rust, worn military labels
			auto& s = skin("ZoneGrunge", "The zone: olive drab, rust and dirty white, small and sharp", BarShape::Sharp, GradientMode::Axis,
				rgb(16, 16, 12, 0.82f), rgb(130, 128, 100, 0.80f), rgb(214, 210, 190), rgb(170, 60, 40), rgb(100, 30, 20), rgb(90, 120, 140),
				rgb(50, 70, 80), rgb(150, 150, 90), rgb(90, 90, 50));
			s.ticks = true;
		}
		{
			// ink and petal: white brush strokes, crimson health
			auto& s = skin("InkAndPetal", "Ink and petal: soft white capsules, crimson health, a gentle gloss", BarShape::Pill, GradientMode::Axis,
				rgb(20, 18, 20, 0.55f), rgb(250, 246, 240, 0.70f), rgb(255, 252, 248), rgb(230, 50, 70), rgb(140, 20, 50), rgb(200, 210, 255),
				rgb(120, 130, 210), rgb(250, 240, 220), rgb(200, 180, 150));
			s.gloss = true;
		}
		{
			// pale soul: white masks and a soul vessel on black
			auto& s = skin("PaleSoul", "Hand-drawn bug kingdom: white masks on black, a milky soul vessel", BarShape::Dots, GradientMode::Solid,
				rgb(0, 0, 0, 0.50f), rgb(240, 240, 240, 0.90f), rgb(250, 250, 250), rgb(246, 246, 250), rgb(246, 246, 250), rgb(236, 236, 240),
				rgb(170, 170, 180), rgb(200, 200, 210), rgb(120, 120, 130));
			s.segments = 8;
			s.borderThickness = 1.6f;
			s.glow = true;
		}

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
		try {
			a_out = SkinFromJson(root, clean);
		} catch (const nlohmann::json::exception& e) {
			logger::error("[SkinManager] skin '{}' has a value of the wrong type: {}", clean, e.what());
			return false;
		}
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
				// the 0.5 look too (it was left out: a skin made from a preset lost its gradient and effects)
				s.gradient = w.style.gradient;
				s.gloss = w.style.gloss;
				s.sheen = w.style.sheen;
				s.glow = w.style.glow;
				s.leadingEdge = w.style.leadingEdge;
				s.ticks = w.style.ticks;
				pickedCommon = true;
			}
			if (w.kind == WidgetKind::HealthBar) { s.healthStart = w.style.fillColorStart; s.healthEnd = w.style.fillColorEnd; s.healthMid = w.style.fillColorMid; }
			else if (w.kind == WidgetKind::MagickaBar) { s.magickaStart = w.style.fillColorStart; s.magickaEnd = w.style.fillColorEnd; s.magickaMid = w.style.fillColorMid; }
			else if (w.kind == WidgetKind::StaminaBar) { s.staminaStart = w.style.fillColorStart; s.staminaEnd = w.style.fillColorEnd; s.staminaMid = w.style.fillColorMid; }
			else if (w.kind == WidgetKind::ShoutCooldown) { s.shoutStart = w.style.fillColorStart; s.shoutEnd = w.style.fillColorEnd; }
			else if (w.kind == WidgetKind::TargetBar || w.kind == WidgetKind::BossBar) {
				s.targetStart = w.style.fillColorStart;
				s.targetEnd = w.style.fillColorEnd;
			} else if (w.kind == WidgetKind::CompassStrip) {
				s.accentStart = w.style.fillColorStart;  // the compass carries the accent
				s.accentEnd = w.style.fillColorEnd;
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

	void SkinManager::ApplySkinToWidget(HudWidgetConfig& w, const SkinPack& a_skin)
	{
		const bool radial = IsRadialShape(w.barShape);
		if (!radial) {
			w.barShape = a_skin.barShape;
			// a straight bar's shape details: a round gauge (orb, ring) keeps its own - a rectangular
			// frame texture, 9-slice and skew drawn round an orb looked broken
			w.style.rounding = a_skin.rounding;
			w.style.skewDeg = a_skin.skewDeg;
			w.style.segments = a_skin.segments;
			w.style.sliceMargin = a_skin.sliceMargin;
			w.style.bgTexturePath = a_skin.bgTexturePath;
			w.style.frameTexturePath = a_skin.frameTexturePath;
		}
		w.style.borderThickness = a_skin.borderThickness;
		w.style.showTextShadow = a_skin.showTextShadow;
		w.style.phantomColor = a_skin.phantomColor;
		w.style.bgColor = a_skin.bgColor;
		w.style.borderColor = a_skin.borderColor;
		w.style.textColor = a_skin.textColor;
		w.style.gradient = a_skin.gradient;
		w.style.gloss = a_skin.gloss;
		w.style.sheen = a_skin.sheen;
		w.style.glow = a_skin.glow;
		w.style.leadingEdge = a_skin.leadingEdge;
		w.style.ticks = a_skin.ticks;
		w.style.fillColorMid = ImVec4(0, 0, 0, 0);

		// the accent: the skin's own, or a warm mix of its frame and text so the compass, the slots
		// and the lists sit with the bars instead of the shout's colour
		auto mix = [](const ImVec4& a, const ImVec4& b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, 1.0f); };
		const ImVec4 accA = a_skin.accentStart.w > 0.0f ? a_skin.accentStart : mix(a_skin.borderColor, a_skin.textColor, 0.45f);
		const ImVec4 accB = a_skin.accentEnd.w > 0.0f ? a_skin.accentEnd : mix(a_skin.borderColor, a_skin.textColor, 0.15f);

		switch (w.kind) {
		case WidgetKind::HealthBar:
		case WidgetKind::CompanionBars:
			w.style.fillColorStart = a_skin.healthStart;
			w.style.fillColorEnd = a_skin.healthEnd;
			w.style.fillColorMid = a_skin.healthMid;
			break;
		case WidgetKind::MagickaBar:
		case WidgetKind::WeaponChargeBar:
		case WidgetKind::OxygenBar:
			w.style.fillColorStart = a_skin.magickaStart;
			w.style.fillColorEnd = a_skin.magickaEnd;
			w.style.fillColorMid = a_skin.magickaMid;
			break;
		case WidgetKind::StaminaBar:
			w.style.fillColorStart = a_skin.staminaStart;
			w.style.fillColorEnd = a_skin.staminaEnd;
			w.style.fillColorMid = a_skin.staminaMid;
			break;
		case WidgetKind::ShoutCooldown:
			w.style.fillColorStart = a_skin.shoutStart;
			w.style.fillColorEnd = a_skin.shoutEnd;
			break;
		case WidgetKind::CompassStrip:
		case WidgetKind::StealthIndicator:
		case WidgetKind::ActiveEffectsList:
		case WidgetKind::EquipmentSummary:
		case WidgetKind::EquipSlotWidget:
		case WidgetKind::QuickSlotBar:
		case WidgetKind::NotificationFeed:
		case WidgetKind::PlayerInfoClock:
			w.style.fillColorStart = accA;
			w.style.fillColorEnd = accB;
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

	void SkinManager::ApplySkinToPreset(HudPreset& a_preset, const SkinPack& a_skin) const
	{
		a_preset.activeSkin = a_skin.name;
		for (auto& w : a_preset.widgets) ApplySkinToWidget(w, a_skin);

		auto& eb = a_preset.worldHud.enemyBars;
		if (!IsRadialShape(a_skin.barShape)) eb.barShape = ToWorldBarShape(a_skin.barShape);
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
