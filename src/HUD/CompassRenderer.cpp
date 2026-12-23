#include "HUD/CompassRenderer.h"
#include "HUD/BarPrimitives.h"
#include "HUD/TextureManager.h"

namespace Elerium::HUD::CompassRenderer
{
	namespace
	{
		using BarPrimitives::ColWithAlpha;
		using BarPrimitives::DrawShadowText;

		// Icon packs: Data/SKSE/Plugins/EleriumUI/Icons/compass/<key>.png|.dds replaces the drawn
		// glyph. Locations use marker_<MARKER_TYPE number>, e.g. marker_1 (city); misses are cached
		// by the texture manager, so this is a map lookup per marker.
		bool DrawMarkerTexture(ImDrawList* a_dl, const Game::CompassMarker& a_m, ImVec2 a_c, float a_r, float a_alpha, const CompassOptions& a_co)
		{
			const auto  k = static_cast<std::size_t>(a_m.kind);
			const auto* look = k < a_co.looks.size() ? &a_co.looks[k] : nullptr;
			auto*       tm = TextureManager::GetSingleton();
			auto draw = [&](const CachedTexture& a_tex) {
				const float aspect = a_tex.height > 0 ? static_cast<float>(a_tex.width) / static_cast<float>(a_tex.height) : 1.0f;
				const float hh = a_r * 1.15f;
				const float hw = hh * aspect;
				const bool  dim = a_m.kind == Game::CompassMarkerKind::LocationUndiscovered;
				ImVec4      t(dim ? 0.72f : 1.0f, dim ? 0.74f : 1.0f, dim ? 0.78f : 1.0f, a_alpha * (dim ? 0.7f : 1.0f));
				if (look && look->useTint) t = ImVec4(look->tint[0], look->tint[1], look->tint[2], t.w * look->tint[3]);
				a_dl->AddImage(a_tex.texId, ImVec2(a_c.x - hw, a_c.y - hh), ImVec2(a_c.x + hw, a_c.y + hh), ImVec2(0, 0), ImVec2(1, 1), ImGui::GetColorU32(t));
				return true;
			};
			// a texture picked for this kind in Studio wins over the set
			if (look && !look->icon.empty()) {
				if (const auto tex = tm->GetOrLoad(look->icon); tex.valid) return draw(tex);
			}
			if (a_co.markerSet == "*drawn") return false;
			char key[48];
			switch (a_m.kind) {
			case Game::CompassMarkerKind::QuestMain:            std::snprintf(key, sizeof(key), "compass/quest"); break;
			case Game::CompassMarkerKind::QuestMisc:            std::snprintf(key, sizeof(key), "compass/quest_misc"); break;
			case Game::CompassMarkerKind::QuestDoor:            std::snprintf(key, sizeof(key), "compass/quest_door"); break;
			case Game::CompassMarkerKind::CustomWaypoint:       std::snprintf(key, sizeof(key), "compass/waypoint"); break;
			case Game::CompassMarkerKind::EnemyBoss:            std::snprintf(key, sizeof(key), "compass/enemy_boss"); break;
			case Game::CompassMarkerKind::EnemyHostile:         std::snprintf(key, sizeof(key), "compass/enemy"); break;
			case Game::CompassMarkerKind::LocationDiscovered:
			case Game::CompassMarkerKind::LocationUndiscovered: std::snprintf(key, sizeof(key), "compass/marker_%u", static_cast<unsigned>(a_m.mapMarkerType)); break;
			default:                                            return false;
			}
			// "compass/quest" -> "compass_sets/<set>/quest"
			std::string name(key);
			if (!a_co.markerSet.empty()) name = "compass_sets/" + a_co.markerSet + name.substr(7);
			auto tex = tm->GetOrLoad(name + ".png");
			if (!tex.valid) tex = tm->GetOrLoad(name + ".dds");
			if (!tex.valid) return false;
			return draw(tex);
		}

		void DrawQuestGlyph(ImDrawList* a_dl, ImVec2 a_c, float a_r, ImU32 a_col, ImU32 a_outline, bool a_door, bool a_main)
		{
			if (a_door) {
				// Arched doorway quest marker
				const ImVec2 pts[5] = {
					{ a_c.x - a_r * 0.72f, a_c.y + a_r * 0.85f },
					{ a_c.x - a_r * 0.72f, a_c.y - a_r * 0.20f },
					{ a_c.x,               a_c.y - a_r * 0.90f },
					{ a_c.x + a_r * 0.72f, a_c.y - a_r * 0.20f },
					{ a_c.x + a_r * 0.72f, a_c.y + a_r * 0.85f }
				};
				a_dl->AddConvexPolyFilled(pts, 5, a_col);
				a_dl->AddPolyline(pts, 5, a_outline, ImDrawFlags_Closed, 1.4f);
				a_dl->AddRectFilled(
					ImVec2(a_c.x - a_r * 0.24f, a_c.y + a_r * 0.05f),
					ImVec2(a_c.x + a_r * 0.24f, a_c.y + a_r * 0.85f),
					a_outline);
				return;
			}

			// Classic chevron / shield quest pointer
			const float  k = a_main ? 1.05f : 0.92f;
			const ImVec2 pts[4] = {
				{ a_c.x,                a_c.y - a_r * 0.95f * k },
				{ a_c.x + a_r * 0.78f * k, a_c.y - a_r * 0.10f },
				{ a_c.x,                a_c.y + a_r * 0.95f * k },
				{ a_c.x - a_r * 0.78f * k, a_c.y - a_r * 0.10f }
			};
			a_dl->AddConvexPolyFilled(pts, 4, a_col);
			a_dl->AddPolyline(pts, 4, a_outline, ImDrawFlags_Closed, 1.4f);
			if (a_main) {
				a_dl->AddCircleFilled(a_c, a_r * 0.26f, a_outline, 8);
			}
		}

		void DrawLocationGlyph(
			ImDrawList*   a_dl,
			ImVec2        a_c,
			float         a_r,
			std::uint16_t a_mapType,
			bool          a_discovered,
			ImU32         a_col,
			ImU32         a_outline)
		{
			const auto mt = static_cast<RE::MARKER_TYPE>(a_mapType);
			auto fillOrOutline = [&](const ImVec2* a_pts, int a_n) {
				if (a_discovered) {
					a_dl->AddConvexPolyFilled(a_pts, a_n, a_col);
					a_dl->AddPolyline(a_pts, a_n, a_outline, ImDrawFlags_Closed, 1.1f);
				} else {
					a_dl->AddPolyline(a_pts, a_n, a_col, ImDrawFlags_Closed, 1.4f);
				}
			};

			switch (mt) {
			case RE::MARKER_TYPE::kCity:
			case RE::MARKER_TYPE::kTown:
			case RE::MARKER_TYPE::kFort:
			case RE::MARKER_TYPE::kRiftenCapitol:
			case RE::MARKER_TYPE::kWindhelmCapitol:
			case RE::MARKER_TYPE::kWhiterunCapitol:
			case RE::MARKER_TYPE::kSolitudeCapitol:
			case RE::MARKER_TYPE::kMarkarthCapitol:
			case RE::MARKER_TYPE::kWinterholdCapitol:
			case RE::MARKER_TYPE::kMorthalCapitol:
			case RE::MARKER_TYPE::kFalkreathCapitol:
			case RE::MARKER_TYPE::kDawnstarCapitol:
			case RE::MARKER_TYPE::kDLC02RavenRock: {
				// Crenellated tower / shield silhouette
				const ImVec2 box[4] = {
					{ a_c.x - a_r * 0.72f, a_c.y - a_r * 0.60f },
					{ a_c.x + a_r * 0.72f, a_c.y - a_r * 0.60f },
					{ a_c.x + a_r * 0.72f, a_c.y + a_r * 0.75f },
					{ a_c.x - a_r * 0.72f, a_c.y + a_r * 0.75f }
				};
				fillOrOutline(box, 4);
				a_dl->AddRectFilled(
					ImVec2(a_c.x - a_r * 0.25f, a_c.y - a_r * 0.92f),
					ImVec2(a_c.x + a_r * 0.25f, a_c.y - a_r * 0.60f),
					a_col);
				break;
			}
			case RE::MARKER_TYPE::kCave:
			case RE::MARKER_TYPE::kMine:
			case RE::MARKER_TYPE::kPass: {
				// Mountain cave arch
				const ImVec2 arch[3] = {
					{ a_c.x,               a_c.y - a_r * 0.88f },
					{ a_c.x + a_r * 0.86f, a_c.y + a_r * 0.78f },
					{ a_c.x - a_r * 0.86f, a_c.y + a_r * 0.78f }
				};
				fillOrOutline(arch, 3);
				if (a_discovered) {
					a_dl->AddCircleFilled(ImVec2(a_c.x, a_c.y + a_r * 0.42f), a_r * 0.30f, a_outline, 8);
				}
				break;
			}
			case RE::MARKER_TYPE::kNordicRuin:
			case RE::MARKER_TYPE::kDwemerRuin:
			case RE::MARKER_TYPE::kNordicTower:
			case RE::MARKER_TYPE::kNordicDwelling:
			case RE::MARKER_TYPE::kDoomstone:
			case RE::MARKER_TYPE::kDLC02StandingStone: {
				// Ancient obelisk / arch
				const ImVec2 ob[4] = {
					{ a_c.x - a_r * 0.36f, a_c.y - a_r * 0.90f },
					{ a_c.x + a_r * 0.36f, a_c.y - a_r * 0.90f },
					{ a_c.x + a_r * 0.58f, a_c.y + a_r * 0.85f },
					{ a_c.x - a_r * 0.58f, a_c.y + a_r * 0.85f }
				};
				fillOrOutline(ob, 4);
				break;
			}
			case RE::MARKER_TYPE::kDragonLair: {
				// Horned dragon wing chevron
				const ImVec2 wing[4] = {
					{ a_c.x - a_r * 0.92f, a_c.y - a_r * 0.55f },
					{ a_c.x,               a_c.y + a_r * 0.78f },
					{ a_c.x + a_r * 0.92f, a_c.y - a_r * 0.55f },
					{ a_c.x,               a_c.y - a_r * 0.12f }
				};
				fillOrOutline(wing, 4);
				break;
			}
			default: {
				// Diamond house / settlement marker
				const ImVec2 dm[4] = {
					{ a_c.x,               a_c.y - a_r * 0.82f },
					{ a_c.x + a_r * 0.76f, a_c.y },
					{ a_c.x,               a_c.y + a_r * 0.82f },
					{ a_c.x - a_r * 0.76f, a_c.y }
				};
				fillOrOutline(dm, 4);
				break;
			}
			}
		}

		void DrawElevationTriangle(ImDrawList* a_dl, ImVec2 a_center, float a_size, bool a_up, ImU32 a_col)
		{
			if (a_up) {
				a_dl->AddTriangleFilled(
					ImVec2(a_center.x, a_center.y - a_size),
					ImVec2(a_center.x - a_size, a_center.y + a_size * 0.5f),
					ImVec2(a_center.x + a_size, a_center.y + a_size * 0.5f),
					a_col);
			} else {
				a_dl->AddTriangleFilled(
					ImVec2(a_center.x, a_center.y + a_size),
					ImVec2(a_center.x - a_size, a_center.y - a_size * 0.5f),
					ImVec2(a_center.x + a_size, a_center.y - a_size * 0.5f),
					a_col);
			}
		}
	}

	void DrawCompassStrip(
		ImDrawList*                  a_dl,
		const HudWidgetConfig&       a_w,
		ImVec2                       a_min,
		ImVec2                       a_max,
		float                        a_alpha,
		float                        a_headingDeg,
		std::string_view             a_location,
		const Game::CompassSnapshot& a_compass)
	{
		const auto& co = a_w.compassOpts;
		const float w = a_max.x - a_min.x;
		const float h = a_max.y - a_min.y;
		const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;

		a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
		if (a_w.style.borderThickness > 0.05f) {
			a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
		}

		const float fov = std::clamp(co.fovDeg, 60.0f, 240.0f);
		const float halfFov = fov * 0.5f;
		const float cx = (a_min.x + a_max.x) * 0.5f;
		const float pxPerDeg = w / fov;
		const float markerBandY = a_min.y + std::clamp(h * 0.56f, 16.0f, h - 10.0f);

		a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 1.0f), ImVec2(a_max.x - 4.0f, a_max.y - 1.0f), true);

		ImFont*     font = ImGui::GetFont();
		const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 1.9f);

		struct Cardinal { float deg; const char* lbl; bool major; };
		static constexpr Cardinal kDirs[] = {
			{ 0.0f, "N", true }, { 45.0f, "NE", false }, { 90.0f, "E", true }, { 135.0f, "SE", false },
			{ 180.0f, "S", true }, { 225.0f, "SW", false }, { 270.0f, "W", true }, { 315.0f, "NW", false }
		};

		const ImU32 tickCol = ColWithAlpha(a_w.style.borderColor, a_alpha * 0.85f);
		const ImU32 majorCol = ColWithAlpha(a_w.style.fillColorStart, a_alpha);
		const ImU32 minorCol = ColWithAlpha(a_w.style.textColor, a_alpha * 0.72f);

		for (int d = 0; d < 360; d += 15) {
			float delta = static_cast<float>(d) - a_headingDeg;
			while (delta > 180.0f) delta -= 360.0f;
			while (delta < -180.0f) delta += 360.0f;
			if (std::abs(delta) > halfFov) continue;
			const float x = cx + delta * pxPerDeg;
			a_dl->AddLine(ImVec2(x, a_min.y + 2.0f), ImVec2(x, a_min.y + ((d % 45 == 0) ? 8.0f : 5.0f)), tickCol, 1.0f);
		}

		for (const auto& dir : kDirs) {
			float delta = dir.deg - a_headingDeg;
			while (delta > 180.0f) delta -= 360.0f;
			while (delta < -180.0f) delta += 360.0f;
			if (std::abs(delta) > halfFov) continue;
			const float x = cx + delta * pxPerDeg;
			const ImVec2 sz = font->CalcTextSizeA(fontSize * (dir.major ? 0.96f : 0.82f), FLT_MAX, 0.0f, dir.lbl);
			DrawShadowText(a_dl, font, fontSize * (dir.major ? 0.96f : 0.82f),
				ImVec2(x - sz.x * 0.5f, a_min.y + 6.0f),
				dir.major ? majorCol : minorCol, a_w.style.showTextShadow, dir.lbl);
		}

		// Render projected quest, waypoint, location, and enemy markers along the strip
		const ImU32 outlineCol = IM_COL32(10, 12, 16, static_cast<int>(230.0f * a_alpha));
		const float baseRadiusAll = std::clamp(co.iconScale * a_w.scale * 6.2f, 4.0f, 14.0f);
		const float usableHalfW = (w * 0.5f) - 10.0f;

		for (const auto& m : a_compass.markers) {
			const float clampedX = std::clamp(m.relAngleDeg * pxPerDeg, -usableHalfW, usableHalfW);
			const float mx = cx + clampedX;
			const bool  atEdge = std::abs(m.relAngleDeg * pxPerDeg) > usableHalfW;
			const float edgeFade = atEdge ? 0.65f : 1.0f;
			const float mAlpha = a_alpha * edgeFade;

			const auto   kindIdx = static_cast<std::size_t>(m.kind);
			const MarkerLook look = kindIdx < co.looks.size() ? co.looks[kindIdx] : MarkerLook{};
			if (look.hidden) continue;
			const float  baseRadius = baseRadiusAll * std::clamp(look.scale, 0.3f, 3.0f);
			auto tinted = [&](ImVec4 a_c) { return look.useTint ? ImVec4(look.tint[0], look.tint[1], look.tint[2], a_c.w * look.tint[3]) : a_c; };
			const ImVec2 center(mx, markerBandY);
			if (m.apiIcon != 0) {
				// a plugin's marker with an icon of its own
				const ImVec4 c = m.apiColor.w > 0.01f ? m.apiColor : ImVec4(0.24f, 0.92f, 0.98f, 1.0f);
				const float  r = baseRadius * 1.15f;
				IconRenderer::GetSingleton()->DrawIcon(a_dl, static_cast<IconId>(m.apiIcon), ImVec2(center.x - r, center.y - r), ImVec2(center.x + r, center.y + r),
					ColWithAlpha(c, mAlpha), mAlpha);
			} else if (m.apiColor.w > 0.01f && m.kind == Game::CompassMarkerKind::CustomWaypoint) {
				const ImU32 wpCol = ColWithAlpha(m.apiColor, mAlpha);
				const float r = baseRadius * 1.02f;
				const ImVec2 dm[4] = { { center.x, center.y - r }, { center.x + r * 0.72f, center.y }, { center.x, center.y + r }, { center.x - r * 0.72f, center.y } };
				a_dl->AddConvexPolyFilled(dm, 4, wpCol);
				a_dl->AddPolyline(dm, 4, outlineCol, ImDrawFlags_Closed, 1.2f);
			} else if (DrawMarkerTexture(a_dl, m, center, baseRadius, mAlpha, co)) {
				// icon pack texture drawn instead of the glyph
			} else switch (m.kind) {
			case Game::CompassMarkerKind::QuestMain:
			case Game::CompassMarkerKind::QuestMisc:
			case Game::CompassMarkerKind::QuestDoor: {
				const ImVec4 qc = (m.kind == Game::CompassMarkerKind::QuestMisc)
				                      ? ImVec4(0.84f, 0.88f, 0.96f, 1.0f)
				                      : ImVec4(1.00f, 0.82f, 0.24f, 1.0f);
				DrawQuestGlyph(a_dl, center, baseRadius * 1.12f, ColWithAlpha(tinted(qc), mAlpha), outlineCol,
					m.kind == Game::CompassMarkerKind::QuestDoor, m.kind == Game::CompassMarkerKind::QuestMain);
				break;
			}
			case Game::CompassMarkerKind::CustomWaypoint: {
				const ImU32 wpCol = ColWithAlpha(tinted(ImVec4(0.24f, 0.92f, 0.98f, 1.0f)), mAlpha);
				const float r = baseRadius * 1.02f;
				const ImVec2 dm[4] = {
					{ center.x, center.y - r }, { center.x + r * 0.72f, center.y },
					{ center.x, center.y + r }, { center.x - r * 0.72f, center.y }
				};
				a_dl->AddConvexPolyFilled(dm, 4, wpCol);
				a_dl->AddPolyline(dm, 4, outlineCol, ImDrawFlags_Closed, 1.2f);
				break;
			}
			case Game::CompassMarkerKind::EnemyBoss:
			case Game::CompassMarkerKind::EnemyHostile: {
				const ImU32 ec = ColWithAlpha(
					tinted(m.kind == Game::CompassMarkerKind::EnemyBoss ? ImVec4(1.0f, 0.45f, 0.16f, 1.0f)
					                                                    : ImVec4(0.96f, 0.22f, 0.24f, 1.0f)),
					mAlpha);
				const float r = baseRadius * (m.kind == Game::CompassMarkerKind::EnemyBoss ? 0.92f : 0.72f);
				a_dl->AddCircleFilled(center, r, ec, 10);
				a_dl->AddCircle(center, r, outlineCol, 10, 1.2f);
				break;
			}
			case Game::CompassMarkerKind::LocationDiscovered:
			case Game::CompassMarkerKind::LocationUndiscovered: {
				const ImVec4 lc = m.discovered ? a_w.style.textColor : ImVec4(0.68f, 0.72f, 0.78f, 0.78f);
				DrawLocationGlyph(a_dl, center, baseRadius * 0.92f, m.mapMarkerType, m.discovered,
					ColWithAlpha(tinted(lc), mAlpha), outlineCol);
				break;
			}
			}

			if (co.showElevationArrows && std::abs(m.deltaZ) > 180.0f) {
				const bool up = (m.deltaZ > 0.0f);
				DrawElevationTriangle(
					a_dl,
					ImVec2(mx, center.y + (up ? -(baseRadius + 3.5f) : (baseRadius + 3.5f))),
					3.2f * a_w.scale,
					up,
					ColWithAlpha(a_w.style.textColor, mAlpha * 0.92f));
			}

			if (co.showDistanceMeters && std::abs(m.relAngleDeg) <= 14.0f &&
				(m.kind == Game::CompassMarkerKind::QuestMain ||
				 m.kind == Game::CompassMarkerKind::QuestDoor ||
				 m.kind == Game::CompassMarkerKind::CustomWaypoint)) {
				char distBuf[16];
				std::snprintf(distBuf, sizeof(distBuf), "%.0fm", m.distanceMeters);
				const float  dsz = fontSize * 0.72f;
				const ImVec2 tsz = font->CalcTextSizeA(dsz, FLT_MAX, 0.0f, distBuf);
				DrawShadowText(a_dl, font, dsz,
					ImVec2(mx - tsz.x * 0.5f, center.y + baseRadius + 2.0f),
					ColWithAlpha(a_w.style.textColor, mAlpha), a_w.style.showTextShadow, distBuf);
			}
		}

		a_dl->PopClipRect();

		// Center reticle pointer
		const ImU32  ptrCol = ColWithAlpha(a_w.style.fillColorEnd, a_alpha);
		const ImVec2 tri[3] = {
			{ cx, a_min.y + 8.0f },
			{ cx - 5.0f, a_min.y + 1.0f },
			{ cx + 5.0f, a_min.y + 1.0f }
		};
		a_dl->AddTriangleFilled(tri[0], tri[1], tri[2], ptrCol);

		// Focused objective / location subtitle centered cleanly below compass strip
		char capBuf[224];
		capBuf[0] = '\0';
		if (co.showFocusedObjective && a_compass.hasFocus && !a_compass.focusedTitle.empty()) {
			if (!a_compass.focusedSubtitle.empty()) {
				std::snprintf(capBuf, sizeof(capBuf), "%s — %s (%.0fm)",
					a_compass.focusedTitle.c_str(), a_compass.focusedSubtitle.c_str(), a_compass.focusedDistMeters);
			} else {
				std::snprintf(capBuf, sizeof(capBuf), "%s (%.0fm)",
					a_compass.focusedTitle.c_str(), a_compass.focusedDistMeters);
			}
		} else if (!a_location.empty()) {
			// the place only: the heading in degrees read as a debug line
			const std::string loc(a_location);
			std::snprintf(capBuf, sizeof(capBuf), "%s", loc.c_str());
		}

		if (capBuf[0] != '\0') {
			const float  smallSz = fontSize * 0.84f;
			const ImVec2 csz = font->CalcTextSizeA(smallSz, FLT_MAX, 0.0f, capBuf);
			DrawShadowText(a_dl, font, smallSz, ImVec2(cx - csz.x * 0.5f, a_max.y + 3.0f),
				ColWithAlpha(a_w.style.textColor, a_alpha * 0.94f), a_w.style.showTextShadow, capBuf);
		}
	}
}
