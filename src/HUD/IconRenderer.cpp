#include "HUD/IconRenderer.h"
#include "Core/Config.h"
#include "HUD/ItemCapture.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"

namespace Elerium::HUD
{
	namespace
	{
		void DrawVectorIcon(ImDrawList* a_dl, IconId a_id, ImVec2 a_min, ImVec2 a_max, ImU32 a_col, float a_alpha)
		{
			const float w = a_max.x - a_min.x;
			const float h = a_max.y - a_min.y;
			const float s = std::min(w, h);
			if (s <= 3.0f || !a_dl) return;

			const float cx = (a_min.x + a_max.x) * 0.5f;
			const float cy = (a_min.y + a_max.y) * 0.5f;
			const float r = s * 0.42f;
			const ImU32 sh = IM_COL32(8, 10, 14, static_cast<int>(180.0f * a_alpha));
			const float st = std::clamp(s * 0.09f, 1.2f, 2.8f);

			auto p = [&](float nx, float ny) -> ImVec2 {
				return ImVec2(cx + nx * r, cy + ny * r);
			};

			switch (a_id) {
			case IconId::Sword:
			case IconId::Greatsword: {
				const float k = (a_id == IconId::Greatsword) ? 1.0f : 0.85f;
				const ImVec2 tip = p(0.82f * k, -0.82f * k);
				const ImVec2 base = p(-0.35f, 0.35f);
				a_dl->AddLine(ImVec2(base.x + 1, base.y + 1), ImVec2(tip.x + 1, tip.y + 1), sh, st * 1.4f);
				a_dl->AddLine(base, tip, a_col, st * 1.3f);
				a_dl->AddLine(p(-0.62f, 0.05f), p(-0.05f, 0.62f), a_col, st * 1.15f);  // crossguard
				a_dl->AddLine(base, p(-0.75f, 0.75f), a_col, st * 1.2f);               // grip
				break;
			}
			case IconId::Dagger:
				a_dl->AddTriangleFilled(p(0.65f, -0.65f), p(-0.10f, -0.05f), p(0.05f, 0.10f), a_col);
				a_dl->AddLine(p(-0.32f, -0.02f), p(0.02f, 0.32f), a_col, st);
				a_dl->AddLine(p(-0.15f, 0.15f), p(-0.55f, 0.55f), a_col, st * 1.1f);
				break;
			case IconId::Axe:
			case IconId::Battleaxe:
				a_dl->AddLine(p(-0.65f, 0.75f), p(0.55f, -0.65f), a_col, st * 1.15f);
				a_dl->AddQuadFilled(p(0.05f, -0.15f), p(0.55f, -0.70f), p(0.85f, -0.10f), p(0.25f, 0.18f), a_col);
				if (a_id == IconId::Battleaxe) {
					a_dl->AddQuadFilled(p(-0.05f, -0.25f), p(0.35f, -0.75f), p(-0.20f, -0.82f), p(-0.28f, -0.35f), a_col);
				}
				break;
			case IconId::Mace:
				a_dl->AddLine(p(-0.70f, 0.70f), p(0.35f, -0.35f), a_col, st * 1.2f);
				a_dl->AddCircleFilled(p(0.45f, -0.45f), r * 0.32f, a_col, 8);
				a_dl->AddCircle(p(0.45f, -0.45f), r * 0.44f, a_col, 6, st * 0.8f);
				break;
			case IconId::Bow:
				a_dl->AddBezierQuadratic(p(-0.45f, -0.78f), p(0.75f, 0.0f), p(-0.45f, 0.78f), a_col, st * 1.15f, 10);
				a_dl->AddLine(p(-0.45f, -0.78f), p(-0.45f, 0.78f), a_col, 1.0f);
				a_dl->AddLine(p(-0.75f, 0.0f), p(0.65f, 0.0f), a_col, st * 0.9f);
				break;
			case IconId::Crossbow:
				a_dl->AddLine(p(-0.70f, 0.70f), p(0.65f, -0.65f), a_col, st * 1.2f);
				a_dl->AddBezierQuadratic(p(-0.50f, -0.40f), p(0.42f, -0.42f), p(0.40f, 0.50f), a_col, st, 8);
				break;
			case IconId::Staff:
				a_dl->AddLine(p(-0.65f, 0.80f), p(0.35f, -0.35f), a_col, st * 1.1f);
				a_dl->AddCircleFilled(p(0.50f, -0.52f), r * 0.25f, a_col, 8);
				a_dl->AddCircle(p(0.50f, -0.52f), r * 0.38f, a_col, 8, 1.0f);
				break;
			case IconId::Fist:
				a_dl->AddRectFilled(p(-0.48f, -0.35f), p(0.48f, 0.45f), a_col, r * 0.2f);
				a_dl->AddRect(p(-0.48f, -0.35f), p(0.48f, 0.45f), sh, r * 0.2f, 0, 1.0f);
				break;
			case IconId::Shield:
			case IconId::Armor: {
				const ImVec2 pts[5] = { p(-0.62f, -0.72f), p(0.62f, -0.72f), p(0.62f, 0.12f), p(0.0f, 0.84f), p(-0.62f, 0.12f) };
				a_dl->AddConvexPolyFilled(pts, 5, a_col);
				a_dl->AddPolyline(pts, 5, sh, ImDrawFlags_Closed, 1.2f);
				break;
			}
			case IconId::Torch:
				a_dl->AddLine(p(0.0f, 0.80f), p(0.0f, -0.05f), a_col, st * 1.4f);
				a_dl->AddTriangleFilled(p(0.0f, -0.90f), p(-0.35f, -0.12f), p(0.35f, -0.12f), a_col);
				break;
			case IconId::Ammo:
				a_dl->AddLine(p(-0.72f, 0.72f), p(0.62f, -0.62f), a_col, st);
				a_dl->AddTriangleFilled(p(0.78f, -0.78f), p(0.34f, -0.62f), p(0.62f, -0.34f), a_col);
				a_dl->AddLine(p(-0.72f, 0.72f), p(-0.72f, 0.40f), a_col, 1.0f);
				a_dl->AddLine(p(-0.72f, 0.72f), p(-0.40f, 0.72f), a_col, 1.0f);
				break;
			case IconId::MagicFire:
			case IconId::Warmth:
				a_dl->AddTriangleFilled(p(0.0f, -0.88f), p(-0.56f, 0.35f), p(0.56f, 0.35f), a_col);
				a_dl->AddCircleFilled(p(0.0f, 0.35f), r * 0.56f, a_col, 10);
				a_dl->AddCircleFilled(p(0.0f, 0.32f), r * 0.25f, sh, 8);
				break;
			case IconId::MagicFrost:
			case IconId::Cold:
				a_dl->AddLine(p(0.0f, -0.82f), p(0.0f, 0.82f), a_col, st);
				a_dl->AddLine(p(-0.72f, -0.41f), p(0.72f, 0.41f), a_col, st);
				a_dl->AddLine(p(-0.72f, 0.41f), p(0.72f, -0.41f), a_col, st);
				break;
			case IconId::MagicShock: {
				const ImVec2 z[4] = { p(0.25f, -0.85f), p(-0.35f, 0.05f), p(0.05f, 0.05f), p(-0.25f, 0.85f) };
				a_dl->AddPolyline(z, 4, a_col, 0, st * 1.25f);
				break;
			}
			case IconId::MagicRestore:
			case IconId::Health:
				if (a_id == IconId::Health) {
					a_dl->AddCircleFilled(p(-0.32f, -0.22f), r * 0.38f, a_col, 10);
					a_dl->AddCircleFilled(p(0.32f, -0.22f), r * 0.38f, a_col, 10);
					a_dl->AddTriangleFilled(p(-0.68f, -0.05f), p(0.68f, -0.05f), p(0.0f, 0.78f), a_col);
				} else {
					a_dl->AddRectFilled(p(-0.22f, -0.72f), p(0.22f, 0.72f), a_col, 1.5f);
					a_dl->AddRectFilled(p(-0.72f, -0.22f), p(0.72f, 0.22f), a_col, 1.5f);
				}
				break;
			case IconId::MagicAlter:
			case IconId::MagicWard:
				a_dl->AddCircle(ImVec2(cx, cy), r * 0.74f, a_col, 14, st);
				a_dl->AddTriangle(p(0.0f, -0.60f), p(-0.52f, 0.40f), p(0.52f, 0.40f), a_col, st * 0.9f);
				break;
			case IconId::MagicConjur:
			case IconId::Magicka:
				a_dl->AddQuadFilled(p(0.0f, -0.82f), p(0.58f, 0.0f), p(0.0f, 0.82f), p(-0.58f, 0.0f), a_col);
				a_dl->AddCircle(ImVec2(cx, cy), r * 0.36f, sh, 10, 1.2f);
				break;
			case IconId::MagicIllus:
			case IconId::StealthEye:
				a_dl->AddBezierQuadratic(p(-0.82f, 0.0f), p(0.0f, -0.78f), p(0.82f, 0.0f), a_col, st);
				a_dl->AddBezierQuadratic(p(-0.82f, 0.0f), p(0.0f, 0.78f), p(0.82f, 0.0f), a_col, st);
				a_dl->AddCircleFilled(ImVec2(cx, cy), r * 0.26f, a_col, 10);
				break;
			case IconId::Shout:
			case IconId::Power:
				a_dl->AddCircleFilled(p(-0.40f, 0.0f), r * 0.26f, a_col, 10);
				a_dl->AddBezierQuadratic(p(0.0f, -0.45f), p(0.45f, 0.0f), p(0.0f, 0.45f), a_col, st);
				a_dl->AddBezierQuadratic(p(0.30f, -0.75f), p(0.88f, 0.0f), p(0.30f, 0.75f), a_col, st);
				break;
			case IconId::Potion:
			case IconId::Poison:
				a_dl->AddRectFilled(p(-0.18f, -0.78f), p(0.18f, -0.35f), a_col, 1.0f);
				a_dl->AddCircleFilled(p(0.0f, 0.22f), r * 0.56f, a_col, 12);
				if (a_id == IconId::Poison) {
					a_dl->AddCircleFilled(p(0.0f, 0.22f), r * 0.22f, sh, 8);
				}
				break;
			case IconId::Food:
			case IconId::Hunger:
				a_dl->AddCircleFilled(p(0.0f, 0.12f), r * 0.62f, a_col, 12);
				a_dl->AddLine(p(-0.25f, -0.75f), p(0.25f, -0.15f), sh, st * 0.9f);
				break;
			case IconId::Gold:
				a_dl->AddCircleFilled(ImVec2(cx, cy), r * 0.74f, a_col, 14);
				a_dl->AddCircle(ImVec2(cx, cy), r * 0.46f, sh, 12, 1.1f);
				break;
			case IconId::CarryWeight:
			case IconId::LootBag:
				a_dl->AddQuadFilled(p(-0.38f, -0.25f), p(0.38f, -0.25f), p(0.66f, 0.72f), p(-0.66f, 0.72f), a_col);
				a_dl->AddCircle(p(0.0f, -0.50f), r * 0.28f, a_col, 10, st);
				break;
			case IconId::Clock:
			case IconId::Fatigue:
				a_dl->AddCircle(ImVec2(cx, cy), r * 0.74f, a_col, 14, st);
				a_dl->AddLine(ImVec2(cx, cy), p(0.0f, -0.48f), a_col, st);
				a_dl->AddLine(ImVec2(cx, cy), p(0.42f, 0.12f), a_col, st);
				break;
			case IconId::BossSkull:
				a_dl->AddCircleFilled(p(0.0f, -0.14f), r * 0.58f, a_col, 12);
				a_dl->AddRectFilled(p(-0.34f, 0.22f), p(0.34f, 0.72f), a_col, 2.0f);
				a_dl->AddCircleFilled(p(-0.22f, -0.12f), r * 0.16f, sh, 8);
				a_dl->AddCircleFilled(p(0.22f, -0.12f), r * 0.16f, sh, 8);
				break;
			case IconId::Oxygen:
			case IconId::Thirst:
				a_dl->AddTriangleFilled(p(0.0f, -0.82f), p(-0.48f, 0.12f), p(0.48f, 0.12f), a_col);
				a_dl->AddCircleFilled(p(0.0f, 0.24f), r * 0.50f, a_col, 12);
				break;
			case IconId::Stamina:
			case IconId::BuffUp:
				a_dl->AddTriangleFilled(p(0.0f, -0.78f), p(-0.66f, 0.22f), p(0.66f, 0.22f), a_col);
				a_dl->AddRectFilled(p(-0.26f, 0.22f), p(0.26f, 0.74f), a_col, 1.0f);
				break;
			case IconId::DebuffDown:
				a_dl->AddTriangleFilled(p(0.0f, 0.78f), p(-0.66f, -0.22f), p(0.66f, -0.22f), a_col);
				a_dl->AddRectFilled(p(-0.26f, -0.74f), p(0.26f, -0.22f), a_col, 1.0f);
				break;
			case IconId::XpStar:
				a_dl->AddQuadFilled(p(0.0f, -0.85f), p(0.26f, -0.20f), p(0.0f, 0.85f), p(-0.26f, -0.20f), a_col);
				a_dl->AddQuadFilled(p(-0.85f, 0.0f), p(-0.20f, -0.26f), p(0.85f, 0.0f), p(-0.20f, 0.26f), a_col);
				break;
			case IconId::Companion:
			case IconId::Summon:
				a_dl->AddCircleFilled(p(0.0f, -0.38f), r * 0.34f, a_col, 10);
				a_dl->AddQuadFilled(p(-0.56f, 0.72f), p(-0.34f, 0.05f), p(0.34f, 0.05f), p(0.56f, 0.72f), a_col);
				break;
			default:
				break;
			}
		}
	}

	const char* IconKey(IconId a_id) noexcept
	{
		switch (a_id) {
		case IconId::Health: return "health";
		case IconId::Magicka: return "magicka";
		case IconId::Stamina: return "stamina";
		case IconId::Sword: return "sword";
		case IconId::Dagger: return "dagger";
		case IconId::Axe: return "axe";
		case IconId::Mace: return "mace";
		case IconId::Greatsword: return "greatsword";
		case IconId::Battleaxe: return "battleaxe";
		case IconId::Bow: return "bow";
		case IconId::Crossbow: return "crossbow";
		case IconId::Staff: return "staff";
		case IconId::Fist: return "fist";
		case IconId::Shield: return "shield";
		case IconId::Torch: return "torch";
		case IconId::Ammo: return "ammo";
		case IconId::MagicFire: return "magic_fire";
		case IconId::MagicFrost: return "magic_frost";
		case IconId::MagicShock: return "magic_shock";
		case IconId::MagicRestore: return "magic_restore";
		case IconId::MagicAlter: return "magic_alteration";
		case IconId::MagicConjur: return "magic_conjuration";
		case IconId::MagicIllus: return "magic_illusion";
		case IconId::MagicWard: return "magic_ward";
		case IconId::Shout: return "shout";
		case IconId::Power: return "power";
		case IconId::Potion: return "potion";
		case IconId::Poison: return "poison";
		case IconId::Food: return "food";
		case IconId::Armor: return "armor";
		case IconId::Gold: return "gold";
		case IconId::CarryWeight: return "carry";
		case IconId::Clock: return "clock";
		case IconId::StealthEye: return "stealth";
		case IconId::BossSkull: return "boss";
		case IconId::Oxygen: return "oxygen";
		case IconId::Hunger: return "hunger";
		case IconId::Cold: return "cold";
		case IconId::Fatigue: return "fatigue";
		case IconId::Thirst: return "thirst";
		case IconId::Warmth: return "warmth";
		case IconId::BuffUp: return "buff";
		case IconId::DebuffDown: return "debuff";
		case IconId::XpStar: return "xp";
		case IconId::LootBag: return "loot";
		case IconId::Companion: return "companion";
		case IconId::Summon: return "summon";
		default: return "";
		}
	}

	ImVec4 DefaultIconTint(IconId a_id) noexcept
	{
		switch (a_id) {
		case IconId::Health: return { 0.92f, 0.24f, 0.26f, 1.0f };
		case IconId::Magicka:
		case IconId::MagicAlter: return { 0.26f, 0.62f, 0.98f, 1.0f };
		case IconId::Stamina:
		case IconId::BuffUp: return { 0.30f, 0.88f, 0.48f, 1.0f };
		case IconId::MagicFire:
		case IconId::Warmth: return { 1.00f, 0.46f, 0.16f, 1.0f };
		case IconId::MagicFrost:
		case IconId::Cold:
		case IconId::Oxygen:
		case IconId::Thirst: return { 0.34f, 0.86f, 1.00f, 1.0f };
		case IconId::MagicShock: return { 0.62f, 0.68f, 1.00f, 1.0f };
		case IconId::MagicRestore: return { 0.98f, 0.86f, 0.32f, 1.0f };
		case IconId::MagicConjur:
		case IconId::Summon: return { 0.72f, 0.44f, 0.96f, 1.0f };
		case IconId::MagicIllus: return { 0.40f, 0.92f, 0.72f, 1.0f };
		case IconId::Shout:
		case IconId::Power: return { 0.30f, 0.88f, 0.98f, 1.0f };
		case IconId::Poison: return { 0.48f, 0.92f, 0.26f, 1.0f };
		case IconId::DebuffDown:
		case IconId::BossSkull: return { 0.96f, 0.34f, 0.34f, 1.0f };
		case IconId::Gold:
		case IconId::XpStar:
		case IconId::Hunger: return { 0.98f, 0.76f, 0.24f, 1.0f };
		default: return { 0.92f, 0.95f, 0.99f, 1.0f };
		}
	}

	namespace
	{
		IconId IconFromKey(std::string_view a_key)
		{
			for (int i = 1; i < static_cast<int>(IconId::COUNT); ++i) {
				if (FormUtils::IEquals(IconKey(static_cast<IconId>(i)), a_key)) return static_cast<IconId>(i);
			}
			return IconId::None;
		}

		// lower case for Latin and Cyrillic in UTF-8 (effect names are in the game's language)
		std::string LowerUtf8(std::string_view a_s)
		{
			std::string o(a_s);
			for (std::size_t i = 0; i < o.size(); ++i) {
				auto& c = reinterpret_cast<unsigned char&>(o[i]);
				if (c >= 'A' && c <= 'Z') {
					c = static_cast<unsigned char>(c + 32);
				} else if (c == 0xD0 && i + 1 < o.size()) {
					auto& n = reinterpret_cast<unsigned char&>(o[i + 1]);
					if (n >= 0x90 && n <= 0x9F) {
						n = static_cast<unsigned char>(n + 0x20);  // А..П -> а..п
					} else if (n >= 0xA0 && n <= 0xAF) {
						c = 0xD1;
						n = static_cast<unsigned char>(n - 0x20);  // Р..Я -> р..я
					} else if (n == 0x81) {
						c = 0xD1;
						n = 0x91;  // Ё -> ё
					}
					++i;
				}
			}
			return o;
		}

		// Data/SKSE/Plugins/EleriumUI/effect_icons.json - icons for other mods' effects:
		//   { "forms":    { "Plugin.esp|0x00ABCD": "hunger" },     an effect (or the spell it comes from)
		//     "keywords": { "MagicSurvivalCold": "cold" },          a keyword on the effect
		//     "names":    { "vampir": "debuff" } }                 a part of the effect's name, any case
		// The value is an icon key (hunger, cold, fatigue, thirst, warmth, buff, debuff, poison, food,
		// magic_fire, ...). A picture of its own: Icons/form_<plugin>_<local id>.png.
		struct EffectIconRules
		{
			std::unordered_map<std::string, IconId> forms, keywords;
			std::vector<std::pair<std::string, IconId>> names;
		};

		const EffectIconRules& Rules()
		{
			static EffectIconRules rules = [] {
				EffectIconRules r;
				const auto path = UserFiles::Find("effect_icons.json");
				std::error_code ec;
				if (!std::filesystem::exists(path, ec)) return r;
				try {
					std::ifstream in(path, std::ios::binary);
					const auto    j = nlohmann::json::parse(in, nullptr, true, true);
					auto read = [&](const char* a_sec, auto&& a_put) {
						if (!j.contains(a_sec) || !j[a_sec].is_object()) return;
						for (auto& [k, v] : j[a_sec].items()) {
							if (!v.is_string()) continue;
							const auto icon = IconFromKey(v.get<std::string>());
							if (icon != IconId::None) a_put(FormUtils::ToLower(k), icon);
						}
					};
					read("forms", [&](std::string k, IconId i) { r.forms[std::move(k)] = i; });
					read("keywords", [&](std::string k, IconId i) { r.keywords[std::move(k)] = i; });
					read("names", [&](std::string k, IconId i) { r.names.emplace_back(LowerUtf8(k), i); });
					logger::info("[Icons] effect_icons.json: {} form(s), {} keyword(s), {} name rule(s).", r.forms.size(), r.keywords.size(), r.names.size());
				} catch (const std::exception& e) {
					logger::warn("[Icons] effect_icons.json not read: {}", e.what());
				}
				return r;
			}();
			return rules;
		}

		std::string FormKey(const RE::TESForm* a_f)
		{
			const auto* file = a_f ? a_f->GetFile(0) : nullptr;
			if (!file) return {};
			return FormUtils::ToLower(std::format("{}|0x{:06X}", file->GetFilename(), a_f->GetLocalFormID()));
		}

		// the needs of survival mods, by the effect's name (English and Russian)
		IconId FromName(std::string_view a_lowerName)
		{
			struct Rule { std::string_view part; IconId icon; };
			static constexpr Rule kRules[] = {
				{ "hunger", IconId::Hunger }, { "hungry", IconId::Hunger }, { "starv", IconId::Hunger }, { "well fed", IconId::Food }, { "голод", IconId::Hunger },
				{ "сыт", IconId::Food },
				{ "thirst", IconId::Thirst }, { "dehydrat", IconId::Thirst }, { "жажд", IconId::Thirst }, { "обезвож", IconId::Thirst },
				{ "fatigue", IconId::Fatigue }, { "tired", IconId::Fatigue }, { "exhaust", IconId::Fatigue }, { "drowsy", IconId::Fatigue }, { "rested", IconId::Fatigue },
				{ "устал", IconId::Fatigue }, { "утомл", IconId::Fatigue }, { "истощ", IconId::Fatigue }, { "отдохн", IconId::Fatigue }, { "выспа", IconId::Fatigue },
				{ "freez", IconId::Cold }, { "cold", IconId::Cold }, { "chill", IconId::Cold }, { "frostbit", IconId::Cold }, { "hypotherm", IconId::Cold },
				{ "холод", IconId::Cold }, { "замерз", IconId::Cold }, { "озноб", IconId::Cold }, { "обморож", IconId::Cold },
				{ "warm", IconId::Warmth }, { "тепл", IconId::Warmth }, { "согре", IconId::Warmth },
				{ "disease", IconId::Poison }, { "болезн", IconId::Poison }, { "заражен", IconId::Poison },
			};
			for (const auto& r : kRules) {
				if (a_lowerName.find(r.part) != std::string_view::npos) return r.icon;
			}
			return IconId::None;
		}
	}

	namespace
	{
		std::shared_mutex                          g_runtimeMtx;
		std::unordered_map<RE::FormID, IconId>     g_runtimeIcons;
		std::atomic<bool>                          g_hasRuntime{ false };
	}

	void SetRuntimeEffectIcon(RE::FormID a_effect, IconId a_icon)
	{
		std::unique_lock lk(g_runtimeMtx);
		g_runtimeIcons[a_effect] = a_icon;
		g_hasRuntime.store(true, std::memory_order_release);
	}

	IconId IconFromKeyName(std::string_view a_key) { return IconFromKey(a_key); }

	IconId ClassifyEffectIcon(const RE::EffectSetting* a_eff)
	{
		if (!a_eff) return IconId::BuffUp;
		if (g_hasRuntime.load(std::memory_order_acquire)) {
			std::shared_lock lk(g_runtimeMtx);
			if (const auto it = g_runtimeIcons.find(a_eff->GetFormID()); it != g_runtimeIcons.end()) return it->second;
		}
		// the player's / a mod pack's own rules first, then the needs of survival mods by name
		{
			const auto& rules = Rules();
			if (!rules.forms.empty()) {
				if (const auto it = rules.forms.find(FormKey(a_eff)); it != rules.forms.end()) return it->second;
			}
			if (!rules.keywords.empty()) {
				for (std::uint32_t i = 0; i < a_eff->numKeywords; ++i) {
					const auto* kw = a_eff->keywords ? a_eff->keywords[i] : nullptr;
					if (!kw) continue;
					if (const auto it = rules.keywords.find(FormUtils::ToLower(kw->GetFormEditorID())); it != rules.keywords.end()) return it->second;
				}
			}
			const std::string name = LowerUtf8(a_eff->GetFullName() ? a_eff->GetFullName() : "");
			for (const auto& [part, icon] : rules.names) {
				if (name.find(part) != std::string::npos) return icon;
			}
			if (const auto byName = FromName(name); byName != IconId::None) return byName;
		}
		const auto resist = a_eff->data.resistVariable;
		if (resist == RE::ActorValue::kResistFire) return IconId::MagicFire;
		if (resist == RE::ActorValue::kResistFrost) return IconId::MagicFrost;
		if (resist == RE::ActorValue::kResistShock) return IconId::MagicShock;
		if (resist == RE::ActorValue::kPoisonResist) return IconId::Poison;

		const auto arch = a_eff->GetArchetype();
		if (arch == RE::EffectArchetypes::ArchetypeID::kAccumulateMagnitude ||
			arch == RE::EffectArchetypes::ArchetypeID::kValueModifier) {
			if (a_eff->data.primaryAV == RE::ActorValue::kWardPower) return IconId::MagicWard;
		}
		if (arch == RE::EffectArchetypes::ArchetypeID::kInvisibility) return IconId::MagicIllus;
		if (arch == RE::EffectArchetypes::ArchetypeID::kSummonCreature ||
			arch == RE::EffectArchetypes::ArchetypeID::kBoundWeapon ||
			arch == RE::EffectArchetypes::ArchetypeID::kReanimate) {
			return IconId::MagicConjur;
		}
		if (a_eff->IsDetrimental()) return IconId::DebuffDown;

		switch (a_eff->GetMagickSkill()) {
		case RE::ActorValue::kDestruction: return IconId::MagicFire;
		case RE::ActorValue::kRestoration: return IconId::MagicRestore;
		case RE::ActorValue::kAlteration: return IconId::MagicAlter;
		case RE::ActorValue::kConjuration: return IconId::MagicConjur;
		case RE::ActorValue::kIllusion: return IconId::MagicIllus;
		default: return IconId::BuffUp;
		}
	}

	IconId ClassifyFormIcon(const RE::TESForm* a_form)
	{
		if (!a_form) return IconId::None;

		if (const auto* weap = a_form->As<RE::TESObjectWEAP>(); weap) {
			switch (weap->GetWeaponType()) {
			case RE::WEAPON_TYPE::kHandToHandMelee: return IconId::Fist;
			case RE::WEAPON_TYPE::kOneHandSword: return IconId::Sword;
			case RE::WEAPON_TYPE::kOneHandDagger: return IconId::Dagger;
			case RE::WEAPON_TYPE::kOneHandAxe: return IconId::Axe;
			case RE::WEAPON_TYPE::kOneHandMace: return IconId::Mace;
			case RE::WEAPON_TYPE::kTwoHandSword: return IconId::Greatsword;
			case RE::WEAPON_TYPE::kTwoHandAxe: return IconId::Battleaxe;
			case RE::WEAPON_TYPE::kBow: return IconId::Bow;
			case RE::WEAPON_TYPE::kStaff: return IconId::Staff;
			case RE::WEAPON_TYPE::kCrossbow: return IconId::Crossbow;
			default: return IconId::Sword;
			}
		}
		if (const auto* arm = a_form->As<RE::TESObjectARMO>(); arm) {
			return arm->IsShield() ? IconId::Shield : IconId::Armor;
		}
		if (a_form->As<RE::TESObjectLIGH>()) return IconId::Torch;
		if (a_form->As<RE::TESAmmo>()) return IconId::Ammo;
		if (a_form->As<RE::TESShout>()) return IconId::Shout;
		if (const auto* alch = a_form->As<RE::AlchemyItem>(); alch) {
			if (alch->IsPoison()) return IconId::Poison;
			if (alch->IsFood()) return IconId::Food;
			return IconId::Potion;
		}
		if (const auto* spell = a_form->As<RE::SpellItem>(); spell) {
			const auto st = spell->GetSpellType();
			if (st == RE::MagicSystem::SpellType::kPower ||
				st == RE::MagicSystem::SpellType::kLesserPower ||
				st == RE::MagicSystem::SpellType::kVoicePower) {
				return IconId::Power;
			}
			if (const auto* eff = spell->GetCostliestEffectItem(); eff && eff->baseEffect) {
				return ClassifyEffectIcon(eff->baseEffect);
			}
			switch (spell->GetAssociatedSkill()) {
			case RE::ActorValue::kDestruction: return IconId::MagicFire;
			case RE::ActorValue::kRestoration: return IconId::MagicRestore;
			case RE::ActorValue::kAlteration: return IconId::MagicAlter;
			case RE::ActorValue::kConjuration: return IconId::MagicConjur;
			case RE::ActorValue::kIllusion: return IconId::MagicIllus;
			default: return IconId::Magicka;
			}
		}
		if (a_form->GetFormType() == RE::FormType::Misc) {
			if (a_form->GetFormID() == 0x0000000F) return IconId::Gold;
			return IconId::LootBag;
		}
		return IconId::LootBag;
	}

	IconRenderer* IconRenderer::GetSingleton()
	{
		static IconRenderer instance;
		return &instance;
	}

	void IconRenderer::ResetCache()
	{
		std::scoped_lock lk(mutex_);
		categoryCache_.fill({});
		formCache_.clear();
	}

	CachedTexture IconRenderer::ResolveCategoryTexture(IconId a_id, std::uint64_t a_rev)
	{
		const auto idx = static_cast<std::size_t>(a_id);
		if (idx == 0 || idx >= categoryCache_.size()) return {};

		{
			std::scoped_lock lk(mutex_);
			auto& slot = categoryCache_[idx];
			if (slot.checked && slot.revision == a_rev) {
				return slot.tex;
			}
		}

		const char* key = IconKey(a_id);
		if (!key || key[0] == '\0') return {};

		auto* texMgr = TextureManager::GetSingleton();
		char  pathBuf[96];
		std::snprintf(pathBuf, sizeof(pathBuf), "%s.png", key);
		CachedTexture found = texMgr->GetOrLoad(pathBuf);
		if (!found.valid) {
			std::snprintf(pathBuf, sizeof(pathBuf), "%s.dds", key);
			found = texMgr->GetOrLoad(pathBuf);
		}

		std::scoped_lock lk(mutex_);
		auto& slot = categoryCache_[idx];
		slot.tex = found;
		slot.revision = a_rev;
		slot.checked = true;
		return found;
	}

	CachedTexture IconRenderer::ResolveFormTexture(RE::FormID a_formId, std::string_view a_pluginName, std::uint64_t a_rev)
	{
		if (a_formId == 0 || a_pluginName.empty()) return {};

		const std::string cacheKey = std::format("{}|{:X}", a_pluginName, a_formId);
		{
			std::scoped_lock lk(mutex_);
			if (const auto it = formCache_.find(cacheKey); it != formCache_.end() && it->second.revision == a_rev) {
				return it->second.tex;
			}
		}

		auto* texMgr = TextureManager::GetSingleton();
		const std::string pngPath = std::format("form_{}_{:08X}.png", a_pluginName, a_formId);
		CachedTexture     found = texMgr->GetOrLoad(pngPath);
		if (!found.valid) {
			const std::string ddsPath = std::format("form_{}_{:08X}.dds", a_pluginName, a_formId);
			found = texMgr->GetOrLoad(ddsPath);
		}

		std::scoped_lock lk(mutex_);
		if (formCache_.size() > 512) formCache_.clear();
		formCache_[cacheKey] = { found, a_rev, true };
		return found;
	}

	bool IconRenderer::DrawSprite(ImDrawList* a_dl, const std::string& a_key, ImVec2 a_min, ImVec2 a_max, float a_alpha, bool a_lightPlate)
	{
		if (a_key.empty()) return false;
		struct Wait
		{
			std::uint64_t since{ 0 }, came{ 0 };
		};
		static std::unordered_map<std::string, Wait> s_wait;  // the drawing thread's
		bool                coming = false;
		const auto*         spr = ItemCapture::GetSingleton()->Find(a_key, coming);
		const std::uint64_t now = ::GetTickCount64();
		if (!spr || !spr->srv || spr->width <= 0 || spr->height <= 0) {
			if (!coming) return false;
			if (s_wait.size() > 256) s_wait.clear();
			auto& w = s_wait.try_emplace(a_key, Wait{ now, 0 }).first->second;
			w.came = 0;
			return now - w.since < 4000;
		}
		if (const auto it = s_wait.find(a_key); it != s_wait.end()) {
			if (!it->second.came) it->second.came = now;
			const float t = static_cast<float>(now - it->second.came) / 250.0f;
			if (t >= 1.0f) s_wait.erase(it);
			else a_alpha *= t;
		}
		const ImVec2 c((a_min.x + a_max.x) * 0.5f, (a_min.y + a_max.y) * 0.5f);
		const float  bw = a_max.x - a_min.x, bh = a_max.y - a_min.y;
		const float  sw = static_cast<float>(spr->width), sh = static_cast<float>(spr->height);
		const float  thin = std::min(sw, sh) / std::max(sw, sh);
		if (!a_lightPlate) {
			constexpr int kSides = 24;
			const float   r = std::min(bw, bh) * 0.5f;
			const ImVec2  uv = ImGui::GetFontTexUvWhitePixel();
			const ImU32   mid = IM_COL32(214, 222, 232, static_cast<int>((thin < 0.25f ? 96 : 58) * a_alpha))  /* a bow is a few pixels wide */, none = IM_COL32(214, 222, 232, 0);
			a_dl->PrimReserve(kSides * 3, kSides + 1);
			const auto first = static_cast<ImDrawIdx>(a_dl->_VtxCurrentIdx);
			a_dl->PrimWriteVtx(c, uv, mid);
			for (int i = 0; i < kSides; ++i) {
				const float ang = static_cast<float>(i) * 6.2831853f / kSides;
				a_dl->PrimWriteVtx(ImVec2(c.x + std::cos(ang) * r, c.y + std::sin(ang) * r), uv, none);
			}
			for (int i = 0; i < kSides; ++i) {
				a_dl->PrimWriteIdx(first);
				a_dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + 1 + i));
				a_dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + 1 + (i + 1) % kSides));
			}
		}
		const ImU32 col = IM_COL32(255, 255, 255, static_cast<int>(255 * a_alpha));
		if (thin < 0.40f) {
			// corner to corner it is longer by up to 1.4; the upper (right) end goes to the upper right
			const float side = std::min(bw, bh), length = side * 1.41421f / (1.0f + thin);
			const float s = length / std::max(sw, sh), hx = sw * s * 0.5f, hy = sh * s * 0.5f;
			const float r = 0.70711f, sn = sh > sw ? r : -r;
			const auto  at = [&](float x, float y) { return ImVec2(c.x + x * r - y * sn, c.y + x * sn + y * r); };
			a_dl->AddImageQuad(spr->texId, at(-hx, -hy), at(hx, -hy), at(hx, hy), at(-hx, hy), spr->uv0, ImVec2(spr->uv1.x, spr->uv0.y), spr->uv1, ImVec2(spr->uv0.x, spr->uv1.y), col);
			return true;
		}
		const float s = std::min(bw / sw, bh / sh), hx = sw * s * 0.5f, hy = sh * s * 0.5f;
		a_dl->AddImage(spr->texId, ImVec2(c.x - hx, c.y - hy), ImVec2(c.x + hx, c.y + hy), spr->uv0, spr->uv1, col);
		return true;
	}

	void IconRenderer::DrawIcon(
		ImDrawList*      a_dl,
		IconId           a_id,
		ImVec2           a_min,
		ImVec2           a_max,
		ImU32            a_tint,
		float            a_alpha,
		std::string_view a_customPath,
		RE::FormID       a_formId,
		std::string_view a_pluginName)
	{
		if (!a_dl || a_alpha <= 0.01f) return;

		auto* texMgr = TextureManager::GetSingleton();
		if (!a_customPath.empty()) {
			const auto tex = texMgr->GetOrLoad(a_customPath);
			if (tex.valid) {
				a_dl->AddImage(tex.texId, a_min, a_max, ImVec2(0, 0), ImVec2(1, 1), a_tint);
				return;
			}
		}

		const std::uint64_t rev = texMgr->GetRevision();
		if (a_formId != 0 && !a_pluginName.empty() && Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast()) {
			if (const auto* spr = ItemCapture::GetSingleton()->GetSpriteByKey(a_pluginName, a_formId); spr && spr->srv && spr->width > 0 && spr->height > 0) {
				const float bw = a_max.x - a_min.x, bh = a_max.y - a_min.y;
				const float s = std::min(bw / static_cast<float>(spr->width), bh / static_cast<float>(spr->height));
				const float w = spr->width * s, h = spr->height * s;
				const ImVec2 p0(a_min.x + (bw - w) * 0.5f, a_min.y + (bh - h) * 0.5f);
				// 3D renders keep their own colours; only the alpha of the tint applies
				const ImU32 col = IM_COL32(255, 255, 255, (a_tint >> IM_COL32_A_SHIFT) & 0xFF);
				a_dl->AddImage(spr->texId, p0, ImVec2(p0.x + w, p0.y + h), spr->uv0, spr->uv1, col);
				return;
			}
		}
		if (a_formId != 0 && !a_pluginName.empty()) {
			const auto ftex = ResolveFormTexture(a_formId, a_pluginName, rev);
			if (ftex.valid) {
				a_dl->AddImage(ftex.texId, a_min, a_max, ImVec2(0, 0), ImVec2(1, 1), a_tint);
				return;
			}
		}

		if (a_id != IconId::None) {
			const auto ctex = ResolveCategoryTexture(a_id, rev);
			if (ctex.valid) {
				a_dl->AddImage(ctex.texId, a_min, a_max, ImVec2(0, 0), ImVec2(1, 1), a_tint);
				return;
			}
			DrawVectorIcon(a_dl, a_id, a_min, a_max, a_tint, a_alpha);
		}
	}
}
