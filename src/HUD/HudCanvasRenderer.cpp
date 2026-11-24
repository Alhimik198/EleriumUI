#include "HUD/HudCanvasRenderer.h"
#include "Core/Config.h"
#include "Core/PerfMonitor.h"
#include "Game/GameTelemetry.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/TextureManager.h"
#include "UI/Localization.h"
#include "UI/Theme.h"

namespace Elerium::HUD
{
	namespace
	{
		ImU32 ColWithAlpha(const ImVec4& a_col, float a_alphaMul)
		{
			ImVec4 c = a_col;
			c.w = std::clamp(c.w * a_alphaMul, 0.0f, 1.0f);
			return ImGui::GetColorU32(c);
		}

		void DrawShadowText(
			ImDrawList* a_dl,
			ImFont*     a_font,
			float       a_fontSize,
			ImVec2      a_pos,
			ImU32       a_col,
			bool        a_shadow,
			const char* a_text)
		{
			if (!a_text || a_text[0] == '\0') return;
			if (a_shadow) {
				const ImU32 shCol = IM_COL32(0, 0, 0, (a_col >> 24) * 4 / 5);
				a_dl->AddText(a_font, a_fontSize, ImVec2(a_pos.x + 1.0f, a_pos.y + 1.0f), shCol, a_text);
			}
			a_dl->AddText(a_font, a_fontSize, a_pos, a_col, a_text);
		}

		void DrawSkewedQuad(
			ImDrawList* a_dl,
			ImVec2      a_min,
			ImVec2      a_max,
			float       a_dx,
			ImU32       a_colLeft,
			ImU32       a_colRight)
		{
			const ImVec2 tl(a_min.x + a_dx, a_min.y);
			const ImVec2 tr(a_max.x + a_dx, a_min.y);
			const ImVec2 br(a_max.x - a_dx, a_max.y);
			const ImVec2 bl(a_min.x - a_dx, a_max.y);
			const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
			a_dl->PrimReserve(6, 4);
			const ImDrawIdx v0 = static_cast<ImDrawIdx>(a_dl->_VtxCurrentIdx);
			a_dl->PrimWriteVtx(tl, uv, a_colLeft);
			a_dl->PrimWriteVtx(tr, uv, a_colRight);
			a_dl->PrimWriteVtx(br, uv, a_colRight);
			a_dl->PrimWriteVtx(bl, uv, a_colLeft);
			a_dl->PrimWriteIdx(v0);
			a_dl->PrimWriteIdx(static_cast<ImDrawIdx>(v0 + 1));
			a_dl->PrimWriteIdx(static_cast<ImDrawIdx>(v0 + 2));
			a_dl->PrimWriteIdx(v0);
			a_dl->PrimWriteIdx(static_cast<ImDrawIdx>(v0 + 2));
			a_dl->PrimWriteIdx(static_cast<ImDrawIdx>(v0 + 3));
		}

		void DrawSkewedBorder(
			ImDrawList* a_dl,
			ImVec2      a_min,
			ImVec2      a_max,
			float       a_dx,
			ImU32       a_col,
			float       a_thickness)
		{
			if (a_thickness <= 0.05f || (a_col >> 24) == 0) return;
			const ImVec2 pts[4] = {
				{ a_min.x + a_dx, a_min.y },
				{ a_max.x + a_dx, a_min.y },
				{ a_max.x - a_dx, a_max.y },
				{ a_min.x - a_dx, a_max.y }
			};
			a_dl->AddPolyline(pts, 4, a_col, ImDrawFlags_Closed, a_thickness);
		}

		ImVec2 ComputeFillMinMax(ImVec2 a_min, ImVec2 a_max, FillDirection a_dir, float a_pct, ImVec2& a_outMax)
		{
			const float p = std::clamp(a_pct, 0.0f, 1.0f);
			const float w = a_max.x - a_min.x;
			const float h = a_max.y - a_min.y;
			switch (a_dir) {
			case FillDirection::LeftToRight:
				a_outMax = ImVec2(a_min.x + w * p, a_max.y);
				return a_min;
			case FillDirection::RightToLeft:
				a_outMax = a_max;
				return ImVec2(a_max.x - w * p, a_min.y);
			case FillDirection::CenterOut: {
				const float half = w * 0.5f * p;
				const float cx = a_min.x + w * 0.5f;
				a_outMax = ImVec2(cx + half, a_max.y);
				return ImVec2(cx - half, a_min.y);
			}
			case FillDirection::BottomToTop:
				a_outMax = a_max;
				return ImVec2(a_min.x, a_max.y - h * p);
			case FillDirection::TopToBottom:
				a_outMax = ImVec2(a_max.x, a_min.y + h * p);
				return a_min;
			}
			a_outMax = ImVec2(a_min.x + w * p, a_max.y);
			return a_min;
		}

		bool EvaluateVisibilityCondition(
			const HudWidgetConfig&               a_w,
			const Game::HudTelemetrySnapshot&    a_snap,
			float                                a_pct)
		{
			if (!a_snap.inGame) return false;
			if (a_w.visibility.hideInDialogue && a_snap.isInDialogue) return false;
			if (a_w.visibility.hideInMenus && a_snap.hideForMenu && !a_snap.isInDialogue) return false;

			switch (a_w.visibility.mode) {
			case VisibilityMode::Always: return true;
			case VisibilityMode::InCombat: return a_snap.isInCombat;
			case VisibilityMode::WeaponDrawn: return a_snap.isWeaponDrawn || a_snap.isInCombat;
			case VisibilityMode::Sneaking: return a_snap.isSneaking;
			case VisibilityMode::WhenDamaged:
				if (a_w.kind == WidgetKind::ShoutCooldown) return a_snap.shoutRem > 0.05f;
				return a_pct < 0.995f;
			case VisibilityMode::HasTarget: return a_snap.targetValid;
			case VisibilityMode::HasActiveEffects: return !a_snap.activeEffects.empty();
			case VisibilityMode::InCombatOrDamaged: return a_snap.isInCombat || (a_pct < 0.995f);
			}
			return true;
		}

		void DrawProgressBarWidget(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			float                  a_pct,
			float                  a_phantomPct,
			const ImVec4&          a_fillStart,
			const ImVec4&          a_fillEnd,
			std::string_view       a_leftText,
			std::string_view       a_rightText)
		{
			const float h = a_max.y - a_min.y;
			const float w = a_max.x - a_min.x;
			const bool  isSkewed = (a_w.barShape == BarShape::Skewed && std::abs(a_w.style.skewDeg) > 0.5f);
			const float skewDx = isSkewed
			                         ? std::clamp(std::tan(a_w.style.skewDeg * 0.01745329f) * (h * 0.5f), -w * 0.25f, w * 0.25f)
			                         : 0.0f;
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;

			// Optional custom background texture
			auto* texMgr = TextureManager::GetSingleton();
			if (!a_w.style.bgTexturePath.empty()) {
				const auto tex = texMgr->GetOrLoad(a_w.style.bgTexturePath);
				if (tex.valid) {
					a_dl->AddImage(tex.texId, a_min, a_max, ImVec2(0, 0), ImVec2(1, 1), ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha));
				}
			}

			// Background
			const ImU32 bgCol = ColWithAlpha(a_w.style.bgColor, a_alpha);
			if (isSkewed) {
				DrawSkewedQuad(a_dl, a_min, a_max, skewDx, bgCol, bgCol);
			} else {
				a_dl->AddRectFilled(a_min, a_max, bgCol, round);
			}

			// Phantom lagging trail
			if (a_w.style.enablePhantom && a_phantomPct > a_pct + 0.002f) {
				ImVec2 pMax{};
				const ImVec2 pMin = ComputeFillMinMax(a_min, a_max, a_w.fillDir, a_phantomPct, pMax);
				const ImU32  phCol = ColWithAlpha(a_w.style.phantomColor, a_alpha);
				if (isSkewed) {
					DrawSkewedQuad(a_dl, pMin, pMax, skewDx, phCol, phCol);
				} else {
					a_dl->AddRectFilled(pMin, pMax, phCol, round);
				}
			}

			// Primary gradient fill
			ImVec4 startCol = a_fillStart;
			ImVec4 endCol = a_fillEnd;
			if (a_w.style.pulseWhenLow && a_pct <= a_w.style.lowThreshold && a_pct > 0.001f) {
				const float wave = 0.72f + 0.28f * std::sin(static_cast<float>(ImGui::GetTime()) * 8.0f);
				startCol.x = std::min(1.0f, startCol.x * wave + (1.0f - wave));
				startCol.y *= wave;
				startCol.z *= wave;
			}
			if (a_pct > 0.001f) {
				ImVec2 fMax{};
				const ImVec2 fMin = ComputeFillMinMax(a_min, a_max, a_w.fillDir, a_pct, fMax);
				const ImU32  c0 = ColWithAlpha(startCol, a_alpha);
				const ImU32  c1 = ColWithAlpha(endCol, a_alpha);
				if (isSkewed) {
					DrawSkewedQuad(a_dl, fMin, fMax, skewDx, c0, c1);
				} else if (round > 0.5f && a_pct < 0.99f) {
					a_dl->AddRectFilled(fMin, fMax, c0, round);
				} else if (round > 0.5f) {
					a_dl->AddRectFilled(fMin, fMax, c0, round);
				} else {
					a_dl->AddRectFilledMultiColor(fMin, fMax, c0, c1, c1, c0);
				}
			}

			// Segmented dividers
			if (a_w.barShape == BarShape::Segmented && a_w.style.segments >= 2) {
				const ImU32 divCol = ColWithAlpha(a_w.style.bgColor, a_alpha * 0.95f);
				for (int i = 1; i < a_w.style.segments; ++i) {
					const float t = static_cast<float>(i) / static_cast<float>(a_w.style.segments);
					const float x = a_min.x + w * t;
					a_dl->AddLine(ImVec2(x, a_min.y + 1.0f), ImVec2(x, a_max.y - 1.0f), divCol, 1.5f);
				}
			}

			// Border
			const ImU32 brdCol = ColWithAlpha(a_w.style.borderColor, a_alpha);
			if (isSkewed) {
				DrawSkewedBorder(a_dl, a_min, a_max, skewDx, brdCol, a_w.style.borderThickness);
			} else if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, brdCol, round, 0, a_w.style.borderThickness);
			}

			// Optional custom frame overlay texture
			if (!a_w.style.frameTexturePath.empty()) {
				const auto tex = texMgr->GetOrLoad(a_w.style.frameTexturePath);
				if (tex.valid) {
					a_dl->AddImage(tex.texId, a_min, a_max, ImVec2(0, 0), ImVec2(1, 1), ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha));
				}
			}

			// Typography
			if (a_w.textLayout == TextLayout::None) return;
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale, 0.55f, 2.5f);
			const ImU32 txtCol = ColWithAlpha(a_w.style.textColor, a_alpha);
			const std::string lStr(a_leftText);
			const std::string rStr(a_rightText);

			if (a_w.textLayout == TextLayout::InsideCenter) {
				const std::string combined = rStr.empty() ? lStr : (lStr.empty() ? rStr : std::format("{}  {}", lStr, rStr));
				const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, combined.c_str());
				const ImVec2 pos(a_min.x + (w - sz.x) * 0.5f, a_min.y + (h - sz.y) * 0.5f);
				DrawShadowText(a_dl, font, fontSize, pos, txtCol, a_w.style.showTextShadow, combined.c_str());
			} else if (a_w.textLayout == TextLayout::InsideSplit) {
				const float pad = 8.0f + std::abs(skewDx);
				if (!lStr.empty()) {
					const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, lStr.c_str());
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + pad, a_min.y + (h - lsz.y) * 0.5f),
						txtCol, a_w.style.showTextShadow, lStr.c_str());
				}
				if (!rStr.empty()) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, rStr.c_str());
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_max.x - pad - rsz.x, a_min.y + (h - rsz.y) * 0.5f),
						txtCol, a_w.style.showTextShadow, rStr.c_str());
				}
			} else {
				const float yOff = (a_w.textLayout == TextLayout::Above) ? (-fontSize - 3.0f) : (h + 3.0f);
				if (!lStr.empty()) {
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 2.0f, a_min.y + yOff),
						txtCol, a_w.style.showTextShadow, lStr.c_str());
				}
				if (!rStr.empty()) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, rStr.c_str());
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_max.x - 2.0f - rsz.x, a_min.y + yOff),
						txtCol, a_w.style.showTextShadow, rStr.c_str());
				}
			}
		}

		void DrawCompassStripWidget(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			float                  a_headingDeg,
			std::string_view       a_location)
		{
			const float w = a_max.x - a_min.x;
			const float h = a_max.y - a_min.y;
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;

			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}

			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y), ImVec2(a_max.x - 4.0f, a_max.y), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.92f, 0.55f, 2.0f);
			const float cx = (a_min.x + a_max.x) * 0.5f;
			const float pxPerDeg = w / 150.0f;

			struct Cardinal { float deg; const char* lbl; bool major; };
			static constexpr Cardinal kDirs[] = {
				{ 0.0f, "N", true }, { 45.0f, "NE", false }, { 90.0f, "E", true }, { 135.0f, "SE", false },
				{ 180.0f, "S", true }, { 225.0f, "SW", false }, { 270.0f, "W", true }, { 315.0f, "NW", false }
			};

			const ImU32 tickCol = ColWithAlpha(a_w.style.borderColor, a_alpha);
			const ImU32 majorCol = ColWithAlpha(a_w.style.fillColorStart, a_alpha);
			const ImU32 minorCol = ColWithAlpha(a_w.style.textColor, a_alpha * 0.85f);

			for (int d = 0; d < 360; d += 15) {
				float delta = static_cast<float>(d) - a_headingDeg;
				while (delta > 180.0f) delta -= 360.0f;
				while (delta < -180.0f) delta += 360.0f;
				if (std::abs(delta) > 85.0f) continue;
				const float x = cx + delta * pxPerDeg;
				a_dl->AddLine(ImVec2(x, a_min.y + 3.0f), ImVec2(x, a_min.y + 9.0f), tickCol, 1.0f);
			}

			for (const auto& dir : kDirs) {
				float delta = dir.deg - a_headingDeg;
				while (delta > 180.0f) delta -= 360.0f;
				while (delta < -180.0f) delta += 360.0f;
				if (std::abs(delta) > 82.0f) continue;
				const float x = cx + delta * pxPerDeg;
				const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, dir.lbl);
				DrawShadowText(a_dl, font, fontSize, ImVec2(x - sz.x * 0.5f, a_min.y + 9.0f),
					dir.major ? majorCol : minorCol, a_w.style.showTextShadow, dir.lbl);
			}
			a_dl->PopClipRect();

			// Center diamond indicator
			const ImU32 ptrCol = ColWithAlpha(a_w.style.fillColorEnd, a_alpha);
			const ImVec2 tri[3] = {
				{ cx, a_min.y + 8.0f },
				{ cx - 5.0f, a_min.y + 1.0f },
				{ cx + 5.0f, a_min.y + 1.0f }
			};
			a_dl->AddTriangleFilled(tri[0], tri[1], tri[2], ptrCol);

			// Bottom caption: degrees + location
			const std::string caption = a_location.empty()
			                              ? std::format("{:.0f}°", a_headingDeg)
			                              : std::format("{:.0f}°  •  {}", a_headingDeg, a_location);
			const float smallSz = fontSize * 0.85f;
			const ImVec2 csz = font->CalcTextSizeA(smallSz, FLT_MAX, 0.0f, caption.c_str());
			DrawShadowText(a_dl, font, smallSz, ImVec2(cx - csz.x * 0.5f, a_max.y - csz.y - 3.0f),
				ColWithAlpha(a_w.style.textColor, a_alpha * 0.9f), a_w.style.showTextShadow, caption.c_str());
		}

		void DrawStealthWidget(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			float                  a_sneakLevel,
			bool                   a_isSneaking)
		{
			const float t = std::clamp(a_sneakLevel / 100.0f, 0.0f, 1.0f);
			const ImVec4 c(
				a_w.style.fillColorStart.x + (a_w.style.fillColorEnd.x - a_w.style.fillColorStart.x) * t,
				a_w.style.fillColorStart.y + (a_w.style.fillColorEnd.y - a_w.style.fillColorStart.y) * t,
				a_w.style.fillColorStart.z + (a_w.style.fillColorEnd.z - a_w.style.fillColorStart.z) * t,
				1.0f);
			const char* label = !a_isSneaking ? "STANDING" : (t >= 0.70f ? "DETECTED" : (t >= 0.30f ? "CAUTION" : "HIDDEN"));
			DrawProgressBarWidget(a_dl, a_w, a_min, a_max, a_alpha, t, 0.0f, c, c, label, std::format("{:.0f}%", a_sneakLevel));
		}

		void DrawActiveEffectsWidget(
			ImDrawList*                             a_dl,
			const HudWidgetConfig&                  a_w,
			ImVec2                                  a_min,
			ImVec2                                  a_max,
			float                                   a_alpha,
			const std::vector<Game::ActiveEffectInfo>& a_effects)
		{
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha * 0.85f), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}

			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 4.0f), ImVec2(a_max.x - 4.0f, a_max.y - 4.0f), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 2.0f);
			const float rowH = fontSize + 8.0f;
			float       y = a_min.y + 6.0f;

			if (a_effects.empty()) {
				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 8.0f, y),
					ColWithAlpha(a_w.style.textColor, a_alpha * 0.6f), a_w.style.showTextShadow, "No timed effects");
			} else {
				for (const auto& ef : a_effects) {
					if (y + rowH > a_max.y - 2.0f) break;
					const float ratio = ef.totalSec > 0.05f ? std::clamp(ef.remainingSec / ef.totalSec, 0.0f, 1.0f) : 1.0f;
					const ImVec4 barCol = ef.isDetrimental ? a_w.style.fillColorEnd : a_w.style.fillColorStart;
					const float rowW = (a_max.x - a_min.x) - 12.0f;
					a_dl->AddRectFilled(ImVec2(a_min.x + 6.0f, y + rowH - 4.0f),
						ImVec2(a_min.x + 6.0f + rowW * ratio, y + rowH - 1.5f), ColWithAlpha(barCol, a_alpha), 1.0f);

					const std::string timeTxt = ef.remainingSec >= 60.0f
					                              ? std::format("{:.0f}m", ef.remainingSec / 60.0f)
					                              : std::format("{:.0f}s", ef.remainingSec);
					const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, timeTxt.c_str());
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 7.0f, y + 1.0f),
						ColWithAlpha(a_w.style.textColor, a_alpha), a_w.style.showTextShadow, ef.name.c_str());
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_max.x - 8.0f - tsz.x, y + 1.0f),
						ColWithAlpha(barCol, a_alpha), a_w.style.showTextShadow, timeTxt.c_str());
					y += rowH;
				}
			}
			a_dl->PopClipRect();
		}

		void DrawInfoPanelWidget(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			std::initializer_list<std::pair<std::string, ImU32>> a_lines)
		{
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}
			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 3.0f), ImVec2(a_max.x - 4.0f, a_max.y - 3.0f), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.90f, 0.55f, 2.0f);
			float       y = a_min.y + 6.0f;
			for (const auto& [txt, col] : a_lines) {
				if (txt.empty() || y + fontSize > a_max.y - 2.0f) continue;
				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 9.0f, y), col, a_w.style.showTextShadow, txt.c_str());
				y += fontSize + 4.0f;
			}
			a_dl->PopClipRect();
		}
	}

	HudCanvasRenderer* HudCanvasRenderer::GetSingleton()
	{
		static HudCanvasRenderer instance;
		return &instance;
	}

	void HudCanvasRenderer::Render(
		const Game::HudTelemetrySnapshot& a_snap,
		ImVec2                            a_displaySize,
		float                             a_dt,
		bool                              a_editorOpen,
		bool                              a_canDragCanvas)
	{
		if (a_displaySize.x <= 1.0f || a_displaySize.y <= 1.0f) return;

		auto*       engine = HudLayoutEngine::GetSingleton();
		const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		HudPreset   preset = engine->GetPresetCopy();
		const bool  preview = a_editorOpen && engine->IsPreviewMode();
		const auto  prevVals = engine->GetPreviewState();
		const auto  selectedId = engine->GetSelectedWidgetId();
		ImDrawList* bg = ImGui::GetBackgroundDrawList();

		// Draw editor grid + ultrawide safe-zone rectangle
		if (a_editorOpen) {
			if (cfg.snapToGrid && cfg.gridSize >= 4.0f) {
				const float step = cfg.gridSize * 4.0f;  // subtle major grid lines
				const ImU32 gCol = IM_COL32(120, 180, 220, 24);
				for (float x = step; x < a_displaySize.x; x += step) {
					bg->AddLine(ImVec2(x, 0.0f), ImVec2(x, a_displaySize.y), gCol, 1.0f);
				}
				for (float y = step; y < a_displaySize.y; y += step) {
					bg->AddLine(ImVec2(0.0f, y), ImVec2(a_displaySize.x, y), gCol, 1.0f);
				}
			}
			if (preset.safeZoneMarginX > 0.001f || preset.safeZoneMarginY > 0.001f) {
				const float sl = a_displaySize.x * preset.safeZoneMarginX;
				const float sr = a_displaySize.x * (1.0f - preset.safeZoneMarginX);
				const float st = a_displaySize.y * preset.safeZoneMarginY;
				const float sb = a_displaySize.y * (1.0f - preset.safeZoneMarginY);
				bg->AddRect(ImVec2(sl, st), ImVec2(sr, sb), IM_COL32(60, 205, 245, 70), 0.0f, 0, 1.5f);
			}
			if (cfg.showGuides) {
				bg->AddLine(ImVec2(a_displaySize.x * 0.5f, 0.0f), ImVec2(a_displaySize.x * 0.5f, a_displaySize.y), IM_COL32(60, 205, 245, 35), 1.0f);
				bg->AddLine(ImVec2(0.0f, a_displaySize.y * 0.5f), ImVec2(a_displaySize.x, a_displaySize.y * 0.5f), IM_COL32(60, 205, 245, 35), 1.0f);
			}
		}

		// Sort indices by zOrder ascending
		std::vector<std::size_t> order(preset.widgets.size());
		for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
		std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
			return preset.widgets[a].zOrder < preset.widgets[b].zOrder;
		});

		struct RenderedBounds { std::string id; WidgetRect rect; bool locked{ false }; };
		std::vector<RenderedBounds> hitList;
		hitList.reserve(order.size());

		for (const std::size_t idx : order) {
			const auto& w = preset.widgets[idx];
			if (!w.enabled) continue;

			const WidgetRect wr = ComputeWidgetRect(w, a_displaySize, preset.safeZoneMarginX, preset.safeZoneMarginY);
			hitList.push_back({ w.id, wr, w.locked });

			// Evaluate live or preview value fraction
			float curV = 0.0f, maxV = 100.0f;
			float pct = 1.0f;
			std::string lTxt = w.label;
			std::string rTxt;

			if (w.kind == WidgetKind::HealthBar) {
				maxV = preview ? 320.0f : a_snap.hpMax;
				curV = preview ? (maxV * prevVals.hpPct) : a_snap.hpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
			} else if (w.kind == WidgetKind::MagickaBar) {
				maxV = preview ? 250.0f : a_snap.mpMax;
				curV = preview ? (maxV * prevVals.mpPct) : a_snap.mpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
			} else if (w.kind == WidgetKind::StaminaBar) {
				maxV = preview ? 280.0f : a_snap.spMax;
				curV = preview ? (maxV * prevVals.spPct) : a_snap.spCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
			} else if (w.kind == WidgetKind::ShoutCooldown) {
				maxV = preview ? 30.0f : std::max(1.0f, a_snap.shoutMax);
				curV = preview ? prevVals.shoutSec : a_snap.shoutRem;
				pct = std::clamp(curV / std::max(0.1f, maxV), 0.0f, 1.0f);
				lTxt = preview ? "Unrelenting Force" : (a_snap.shoutName.empty() ? w.label : a_snap.shoutName);
				rTxt = (curV > 0.05f) ? std::format("{:.1f}s", curV) : "Ready";
			} else if (w.kind == WidgetKind::TargetBar) {
				maxV = preview ? 850.0f : a_snap.targetHpMax;
				curV = preview ? (maxV * prevVals.targetPct) : a_snap.targetHpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
				const auto lvl = preview ? 42 : a_snap.targetLevel;
				const std::string tname = preview ? "Ancient Dragon" : a_snap.targetName;
				const bool boss = preview ? prevVals.targetBoss : a_snap.targetIsBoss;
				lTxt = boss ? std::format("[Boss Lv.{}] {}", lvl, tname) : std::format("[Lv.{}] {}", lvl, tname);
			} else if (w.kind == WidgetKind::CustomGlobalBar) {
				const float range = std::max(0.001f, w.customMax - w.customMin);
				curV = w.customMin;
				if (const auto it = a_snap.customGlobals.find(w.customGlobalEdid); it != a_snap.customGlobals.end()) {
					curV = it->second;
				} else if (preview) {
					curV = w.customMin + range * 0.65f;
				}
				maxV = w.customMax;
				pct = std::clamp((curV - w.customMin) / range, 0.0f, 1.0f);
			}

			if (w.kind != WidgetKind::ShoutCooldown && w.kind != WidgetKind::CustomGlobalBar) {
				if (w.style.showValueNumbers && w.style.showPercent) {
					rTxt = std::format("{:.0f}/{:.0f} ({:.0f}%)", curV, maxV, pct * 100.0f);
				} else if (w.style.showValueNumbers) {
					rTxt = std::format("{:.0f}/{:.0f}", curV, maxV);
				} else if (w.style.showPercent) {
					rTxt = std::format("{:.0f}%", pct * 100.0f);
				}
			} else if (w.kind == WidgetKind::CustomGlobalBar && w.style.showValueNumbers) {
				rTxt = std::format("{:.1f}", curV);
			}

			// Animate fade & phantom bar
			auto& anim = animStates_[w.id];
			bool  wantShow = preview || EvaluateVisibilityCondition(w, a_snap, pct);
			if (!preview && a_editorOpen && w.id == selectedId) {
				wantShow = true;
			}
			const float targetAlpha = wantShow ? w.visibility.maxOpacity : w.visibility.minOpacity;
			const float fadeRate = (targetAlpha > anim.currentAlpha) ? w.visibility.fadeInSpeed : w.visibility.fadeOutSpeed;
			anim.currentAlpha += (targetAlpha - anim.currentAlpha) * std::min(1.0f, a_dt * fadeRate);
			if (std::abs(targetAlpha - anim.currentAlpha) < 0.005f) anim.currentAlpha = targetAlpha;

			anim.smoothPct += (pct - anim.smoothPct) * std::min(1.0f, a_dt * 18.0f);
			if (anim.smoothPct >= anim.phantomPct) {
				anim.phantomPct = anim.smoothPct;
				anim.phantomHold = w.style.phantomHoldSec;
			} else if (anim.phantomHold > 0.0f) {
				anim.phantomHold = std::max(0.0f, anim.phantomHold - a_dt);
			} else {
				anim.phantomPct = std::max(anim.smoothPct, anim.phantomPct - a_dt * w.style.phantomSpeed * 0.45f);
			}

			const float drawAlpha = std::clamp(a_editorOpen ? std::max(anim.currentAlpha, preview ? w.visibility.maxOpacity : 0.30f) : anim.currentAlpha, 0.0f, 1.0f);
			if (drawAlpha <= 0.01f && !a_editorOpen) continue;

			switch (w.kind) {
			case WidgetKind::HealthBar:
			case WidgetKind::MagickaBar:
			case WidgetKind::StaminaBar:
			case WidgetKind::ShoutCooldown:
			case WidgetKind::CustomGlobalBar:
				DrawProgressBarWidget(bg, w, wr.min, wr.max, drawAlpha, anim.smoothPct, anim.phantomPct,
					w.style.fillColorStart, w.style.fillColorEnd, lTxt, rTxt);
				break;
			case WidgetKind::TargetBar: {
				const bool hostile = preview ? prevVals.targetHostile : a_snap.targetHostile;
				const ImVec4 c0 = hostile ? w.style.fillColorStart : ImVec4(0.30f, 0.78f, 0.46f, 1.0f);
				const ImVec4 c1 = hostile ? w.style.fillColorEnd : ImVec4(0.16f, 0.50f, 0.28f, 1.0f);
				DrawProgressBarWidget(bg, w, wr.min, wr.max, drawAlpha, anim.smoothPct, anim.phantomPct,
					c0, c1, lTxt, rTxt);
				break;
			}
			case WidgetKind::CompassStrip:
				DrawCompassStripWidget(bg, w, wr.min, wr.max, drawAlpha, a_snap.headingDeg,
					preview ? "Whiterun" : a_snap.locationName);
				break;
			case WidgetKind::StealthIndicator:
				DrawStealthWidget(bg, w, wr.min, wr.max, drawAlpha,
					preview ? prevVals.sneakLevel : a_snap.stealthLevel,
					preview || a_snap.isSneaking);
				break;
			case WidgetKind::ActiveEffectsList: {
				std::vector<Game::ActiveEffectInfo> effs = a_snap.activeEffects;
				if (preview && effs.empty()) {
					effs = {
						{ "Oakflesh (+60 Armor)", 42.0f, 60.0f, false },
						{ "Blessing of Talos", 185.0f, 300.0f, false },
						{ "Weakness to Frost", 11.0f, 20.0f, true }
					};
				}
				DrawActiveEffectsWidget(bg, w, wr.min, wr.max, drawAlpha, effs);
				break;
			}
			case WidgetKind::EquipmentSummary:
				DrawInfoPanelWidget(bg, w, wr.min, wr.max, drawAlpha, {
					{ std::format("R: {}", a_snap.rightHandName.empty() ? (preview ? "Steel Sword" : "Unarmed") : a_snap.rightHandName),
					  ColWithAlpha(w.style.textColor, drawAlpha) },
					{ std::format("L: {}", a_snap.leftHandName.empty() ? (preview ? "Healing" : "-") : a_snap.leftHandName),
					  ColWithAlpha(w.style.fillColorStart, drawAlpha) },
					{ std::format("Z: {}", a_snap.shoutName.empty() ? (preview ? "Unrelenting Force" : "-") : a_snap.shoutName),
					  ColWithAlpha(w.style.fillColorEnd, drawAlpha) }
				});
				break;
			case WidgetKind::PlayerInfoClock: {
				const bool enc = a_snap.carryCur > a_snap.carryMax;
				DrawInfoPanelWidget(bg, w, wr.min, wr.max, drawAlpha, {
					{ std::format("{}  |  Lv.{}", a_snap.gameTimeStr.empty() ? "14:25" : a_snap.gameTimeStr, a_snap.playerLevel),
					  ColWithAlpha(w.style.fillColorStart, drawAlpha) },
					{ std::format("Gold: {}  |  Weight: {:.0f}/{:.0f}", a_snap.goldAmount, a_snap.carryCur, a_snap.carryMax),
					  enc ? ColWithAlpha(UI::Theme::kBad, drawAlpha) : ColWithAlpha(w.style.textColor, drawAlpha) },
					{ a_snap.gameDateStr, ColWithAlpha(UI::Theme::kMuted, drawAlpha) }
				});
				break;
			}
			case WidgetKind::PerfStats: {
				const auto ps = Core::PerfMonitor::GetSingleton()->GetSnapshot();
				DrawInfoPanelWidget(bg, w, wr.min, wr.max, drawAlpha, {
					{ std::format("FPS: {:.1f} ({:.2f} ms)", ps.fps, ps.frameTimeMs),
					  ColWithAlpha(w.style.fillColorStart, drawAlpha) },
					{ std::format("Elerium DX11: {} us | Vtx: {}", ps.dx11DrawUs, ps.lastVtxCount),
					  ColWithAlpha(w.style.textColor, drawAlpha) }
				});
				break;
			}
			}

			// Visual editor wireframe + handles
			if (a_editorOpen) {
				const bool isSel = (w.id == selectedId);
				const ImU32 boxCol = isSel ? IM_COL32(60, 225, 255, 245) : IM_COL32(160, 185, 210, 95);
				bg->AddRect(wr.min, wr.max, boxCol, 0.0f, 0, isSel ? 2.0f : 1.0f);
				if (isSel) {
					bg->AddLine(wr.anchorPx, ImVec2((wr.min.x + wr.max.x) * 0.5f, (wr.min.y + wr.max.y) * 0.5f),
						IM_COL32(255, 195, 70, 175), 1.2f);
					bg->AddCircleFilled(wr.anchorPx, 4.5f, IM_COL32(255, 195, 70, 235));

					const float cx = (wr.min.x + wr.max.x) * 0.5f;
					const float cy = (wr.min.y + wr.max.y) * 0.5f;
					const ImVec2 hPts[8] = {
						wr.min, { cx, wr.min.y }, { wr.max.x, wr.min.y }, { wr.max.x, cy },
						wr.max, { cx, wr.max.y }, { wr.min.x, wr.max.y }, { wr.min.x, cy }
					};
					for (const auto& hp : hPts) {
						bg->AddRectFilled(ImVec2(hp.x - 4.0f, hp.y - 4.0f), ImVec2(hp.x + 4.0f, hp.y + 4.0f), IM_COL32(60, 225, 255, 255));
						bg->AddRect(ImVec2(hp.x - 4.0f, hp.y - 4.0f), ImVec2(hp.x + 4.0f, hp.y + 4.0f), IM_COL32(10, 14, 18, 255));
					}
				}
			}
		}

		// Handle interactive drag / 8-handle resize in Studio Editor mode
		if (!a_editorOpen) {
			activeDrag_ = DragHandle::None;
			return;
		}

		const ImVec2 mouse = ImGui::GetIO().MousePos;
		auto hitRect = [](ImVec2 p, ImVec2 mn, ImVec2 mx, float pad) {
			return p.x >= mn.x - pad && p.x <= mx.x + pad && p.y >= mn.y - pad && p.y <= mx.y + pad;
		};

		if (a_canDragCanvas && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
			activeDrag_ = DragHandle::None;
			draggingId_.clear();
			undoPushedForDrag_ = false;

			// 1. Check selected widget resize handles first
			for (const auto& rb : hitList) {
				if (rb.id != selectedId || rb.locked) continue;
				const float cx = (rb.rect.min.x + rb.rect.max.x) * 0.5f;
				const float cy = (rb.rect.min.y + rb.rect.max.y) * 0.5f;
				const std::pair<DragHandle, ImVec2> handles[8] = {
					{ DragHandle::NW, rb.rect.min },
					{ DragHandle::N, { cx, rb.rect.min.y } },
					{ DragHandle::NE, { rb.rect.max.x, rb.rect.min.y } },
					{ DragHandle::E, { rb.rect.max.x, cy } },
					{ DragHandle::SE, rb.rect.max },
					{ DragHandle::S, { cx, rb.rect.max.y } },
					{ DragHandle::SW, { rb.rect.min.x, rb.rect.max.y } },
					{ DragHandle::W, { rb.rect.min.x, cy } }
				};
				for (const auto& [dh, pt] : handles) {
					if (hitRect(mouse, pt, pt, 7.0f)) {
						activeDrag_ = dh;
						draggingId_ = rb.id;
						dragStartMouse_ = mouse;
						dragStartMin_ = rb.rect.min;
						dragStartMax_ = rb.rect.max;
						break;
					}
				}
				break;
			}

			// 2. Otherwise hit-test widget bodies top-down
			if (activeDrag_ == DragHandle::None) {
				for (auto it = hitList.rbegin(); it != hitList.rend(); ++it) {
					if (hitRect(mouse, it->rect.min, it->rect.max, 3.0f)) {
						engine->SetSelectedWidgetId(it->id);
						if (!it->locked) {
							activeDrag_ = DragHandle::Move;
							draggingId_ = it->id;
							dragStartMouse_ = mouse;
							dragStartMin_ = it->rect.min;
							dragStartMax_ = it->rect.max;
						}
						break;
					}
				}
			}
		}

		if (activeDrag_ != DragHandle::None) {
			if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				const ImVec2 delta(mouse.x - dragStartMouse_.x, mouse.y - dragStartMouse_.y);
				if (!undoPushedForDrag_ && (std::abs(delta.x) >= 1.5f || std::abs(delta.y) >= 1.5f)) {
					engine->PushUndoSnapshot();
					undoPushedForDrag_ = true;
				}
				if (undoPushedForDrag_) {
					ImVec2 newMin = dragStartMin_;
					ImVec2 newMax = dragStartMax_;
					const float origW = dragStartMax_.x - dragStartMin_.x;
					const float origH = dragStartMax_.y - dragStartMin_.y;

					auto snapVal = [&](float v) {
						return (cfg.snapToGrid && cfg.gridSize >= 2.0f) ? (std::round(v / cfg.gridSize) * cfg.gridSize) : v;
					};

					std::vector<std::pair<ImVec2, ImVec2>> guideLines;
					if (activeDrag_ == DragHandle::Move) {
						newMin.x = snapVal(dragStartMin_.x + delta.x);
						newMin.y = snapVal(dragStartMin_.y + delta.y);
						newMax = ImVec2(newMin.x + origW, newMin.y + origH);

						if (cfg.showGuides) {
							constexpr float kMagnet = 6.0f;
							const float candCx = newMin.x + origW * 0.5f;
							const float candCy = newMin.y + origH * 0.5f;
							if (std::abs(candCx - a_displaySize.x * 0.5f) < kMagnet) {
								newMin.x = a_displaySize.x * 0.5f - origW * 0.5f;
								newMax.x = newMin.x + origW;
								guideLines.push_back({ { a_displaySize.x * 0.5f, 0.0f }, { a_displaySize.x * 0.5f, a_displaySize.y } });
							}
							if (std::abs(candCy - a_displaySize.y * 0.5f) < kMagnet) {
								newMin.y = a_displaySize.y * 0.5f - origH * 0.5f;
								newMax.y = newMin.y + origH;
								guideLines.push_back({ { 0.0f, a_displaySize.y * 0.5f }, { a_displaySize.x, a_displaySize.y * 0.5f } });
							}
							for (const auto& ob : hitList) {
								if (ob.id == draggingId_) continue;
								if (std::abs(newMin.x - ob.rect.min.x) < kMagnet) {
									newMin.x = ob.rect.min.x;
									newMax.x = newMin.x + origW;
									guideLines.push_back({ { ob.rect.min.x, 0.0f }, { ob.rect.min.x, a_displaySize.y } });
								}
								if (std::abs(newMin.y - ob.rect.min.y) < kMagnet) {
									newMin.y = ob.rect.min.y;
									newMax.y = newMin.y + origH;
									guideLines.push_back({ { 0.0f, ob.rect.min.y }, { a_displaySize.x, ob.rect.min.y } });
								}
							}
						}
					} else {
						if (activeDrag_ == DragHandle::W || activeDrag_ == DragHandle::NW || activeDrag_ == DragHandle::SW) {
							newMin.x = std::min(dragStartMax_.x - 32.0f, snapVal(dragStartMin_.x + delta.x));
						}
						if (activeDrag_ == DragHandle::E || activeDrag_ == DragHandle::NE || activeDrag_ == DragHandle::SE) {
							newMax.x = std::max(dragStartMin_.x + 32.0f, snapVal(dragStartMax_.x + delta.x));
						}
						if (activeDrag_ == DragHandle::N || activeDrag_ == DragHandle::NW || activeDrag_ == DragHandle::NE) {
							newMin.y = std::min(dragStartMax_.y - 8.0f, snapVal(dragStartMin_.y + delta.y));
						}
						if (activeDrag_ == DragHandle::S || activeDrag_ == DragHandle::SW || activeDrag_ == DragHandle::SE) {
							newMax.y = std::max(dragStartMin_.y + 8.0f, snapVal(dragStartMax_.y + delta.y));
						}
					}

					for (const auto& [g0, g1] : guideLines) {
						ImGui::GetForegroundDrawList()->AddLine(g0, g1, IM_COL32(65, 240, 255, 210), 1.5f);
					}

					engine->WithPresetWrite([&](HudPreset& p) {
						for (auto& w : p.widgets) {
							if (w.id == draggingId_) {
								const float s = std::clamp(w.scale, 0.4f, 3.0f);
								w.width = std::clamp((newMax.x - newMin.x) / s, 16.0f, 3840.0f);
								w.height = std::clamp((newMax.y - newMin.y) / s, 6.0f, 2160.0f);
								const ImVec2 off = ComputeOffsetForTopLeft(
									w, newMin, a_displaySize, p.safeZoneMarginX, p.safeZoneMarginY);
								w.offsetX = off.x;
								w.offsetY = off.y;
								break;
							}
						}
					}, false);
				}
			} else {
				activeDrag_ = DragHandle::None;
				draggingId_.clear();
				undoPushedForDrag_ = false;
			}
		}

		// Subtle bottom editor canvas hint
		const char* hint = UI::Tr(
			"Elerium Studio | Drag widgets to move | Drag handles to resize | Arrows nudge | Esc closes",
			"Elerium Studio | Перетаскивайте виджеты | Углы меняют размер | Стрелки сдвигают | Esc закрывает");
		const ImVec2 hsz = ImGui::CalcTextSize(hint);
		const ImVec2 hpos(a_displaySize.x * 0.5f - hsz.x * 0.5f, a_displaySize.y - hsz.y - 10.0f);
		bg->AddRectFilled(ImVec2(hpos.x - 10.0f, hpos.y - 4.0f), ImVec2(hpos.x + hsz.x + 10.0f, hpos.y + hsz.y + 4.0f),
			IM_COL32(10, 14, 20, 200), 6.0f);
		bg->AddText(hpos, IM_COL32(140, 225, 250, 235), hint);
	}
}
