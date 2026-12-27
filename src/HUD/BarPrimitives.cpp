#include "HUD/BarPrimitives.h"
#include "Core/Config.h"
#include "HUD/HudScale.h"
#include "HUD/TextureManager.h"

#include <numbers>

namespace Elerium::HUD::BarPrimitives
{
	namespace
	{
		ImU32 LerpCol32(ImU32 a_c0, ImU32 a_c1, float a_t) noexcept
		{
			const float t = std::clamp(a_t, 0.0f, 1.0f);
			const int   r0 = static_cast<int>(a_c0 & 0xFFu);
			const int   g0 = static_cast<int>((a_c0 >> 8) & 0xFFu);
			const int   b0 = static_cast<int>((a_c0 >> 16) & 0xFFu);
			const int   a0 = static_cast<int>((a_c0 >> 24) & 0xFFu);

			const int r1 = static_cast<int>(a_c1 & 0xFFu);
			const int g1 = static_cast<int>((a_c1 >> 8) & 0xFFu);
			const int b1 = static_cast<int>((a_c1 >> 16) & 0xFFu);
			const int a1 = static_cast<int>((a_c1 >> 24) & 0xFFu);

			const auto r = static_cast<ImU32>(r0 + static_cast<int>(std::lround((r1 - r0) * t)));
			const auto g = static_cast<ImU32>(g0 + static_cast<int>(std::lround((g1 - g0) * t)));
			const auto b = static_cast<ImU32>(b0 + static_cast<int>(std::lround((b1 - b0) * t)));
			const auto a = static_cast<ImU32>(a0 + static_cast<int>(std::lround((a1 - a0) * t)));
			return IM_COL32(r, g, b, a);
		}

		void BuildSkewedPts(ImVec2 a_min, ImVec2 a_max, float a_skewVal, bool a_vertical, ImVec2 a_outPts[4]) noexcept
		{
			if (!a_vertical) {
				a_outPts[0] = { a_min.x + a_skewVal, a_min.y };
				a_outPts[1] = { a_max.x + a_skewVal, a_min.y };
				a_outPts[2] = { a_max.x - a_skewVal, a_max.y };
				a_outPts[3] = { a_min.x - a_skewVal, a_max.y };
			} else {
				a_outPts[0] = { a_min.x, a_min.y + a_skewVal };
				a_outPts[1] = { a_max.x, a_min.y - a_skewVal };
				a_outPts[2] = { a_max.x, a_max.y - a_skewVal };
				a_outPts[3] = { a_min.x, a_max.y + a_skewVal };
			}
		}

		int BuildChevronPts(ImVec2 a_min, ImVec2 a_max, bool a_vertical, ImVec2 a_outPts[6]) noexcept
		{
			const float w = a_max.x - a_min.x;
			const float h = a_max.y - a_min.y;
			if (!a_vertical) {
				const float tip = std::min(h * 0.45f, w * 0.22f);
				const float my = (a_min.y + a_max.y) * 0.5f;
				a_outPts[0] = { a_min.x + tip, a_min.y };
				a_outPts[1] = { a_max.x - tip, a_min.y };
				a_outPts[2] = { a_max.x, my };
				a_outPts[3] = { a_max.x - tip, a_max.y };
				a_outPts[4] = { a_min.x + tip, a_max.y };
				a_outPts[5] = { a_min.x, my };
			} else {
				const float tip = std::min(w * 0.45f, h * 0.22f);
				const float mx = (a_min.x + a_max.x) * 0.5f;
				a_outPts[0] = { mx, a_min.y };
				a_outPts[1] = { a_max.x, a_min.y + tip };
				a_outPts[2] = { a_max.x, a_max.y - tip };
				a_outPts[3] = { mx, a_max.y };
				a_outPts[4] = { a_min.x, a_max.y - tip };
				a_outPts[5] = { a_min.x, a_min.y + tip };
			}
			return 6;
		}

		void DrawGradientPoly(
			ImDrawList*   a_dl,
			const ImVec2* a_pts,
			int           a_count,
			ImU32         a_col0,
			ImU32         a_col1,
			float         a_axisMin,
			float         a_axisMax,
			bool          a_vertical)
		{
			const int vtxStart = a_dl->VtxBuffer.Size;
			a_dl->AddConvexPolyFilled(a_pts, a_count, a_col0);
			if (a_col0 != a_col1) {
				ShadeVerticesGradient(a_dl, vtxStart, a_axisMin, a_axisMax, a_col0, a_col1, a_vertical);
			}
		}

		void DrawRadialBar(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			float                  a_pct,
			float                  a_phantomPct,
			const ImVec4&          a_fillStart,
			const ImVec4&          a_fillEnd,
			const char*            a_leftText,
			const char*            a_rightText,
			IconId                 a_icon,
			std::string_view       a_customIconPath)
		{
			const float w = a_max.x - a_min.x;
			const float h = a_max.y - a_min.y;
			const ImVec2 center((a_min.x + a_max.x) * 0.5f, (a_min.y + a_max.y) * 0.5f);
			const float  thick = std::clamp(a_w.style.radialThickness, 2.0f, std::min(w, h) * 0.35f);
			const float  radius = std::max(6.0f, std::min(w, h) * 0.5f - thick * 0.5f - 2.0f);
			const bool   isArc = (a_w.barShape == BarShape::RadialArc);

			constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
			const float spanRad = isArc ? (240.0f * kDegToRad) : (2.0f * std::numbers::pi_v<float>);
			const float startRad = (isArc ? 150.0f : a_w.style.radialStartAngleDeg) * kDegToRad;
			const float endRad = startRad + spanRad;
			constexpr int kSegs = 48;

			// Center disc + ring background
			const ImU32 bgCol = ColWithAlpha(a_w.style.bgColor, a_alpha);
			a_dl->AddCircleFilled(center, radius, ColWithAlpha(a_w.style.bgColor, a_alpha * 0.55f), kSegs);
			a_dl->PathClear();
			a_dl->PathArcTo(center, radius, startRad, endRad, kSegs);
			a_dl->PathStroke(bgCol, 0, thick);

			// Phantom trail arc
			if (a_w.style.enablePhantom && a_phantomPct > a_pct + 0.002f) {
				const float pEnd = startRad + spanRad * std::clamp(a_phantomPct, 0.0f, 1.0f);
				a_dl->PathClear();
				a_dl->PathArcTo(center, radius, startRad, pEnd, kSegs);
				a_dl->PathStroke(ColWithAlpha(a_w.style.phantomColor, a_alpha), 0, thick);
			}

			// Primary gradient arc
			const float p = std::clamp(a_pct, 0.0f, 1.0f);
			if (p > 0.001f) {
				const float fEnd = startRad + spanRad * p;
				const ImU32 c0 = ColWithAlpha(a_fillStart, a_alpha);
				const ImU32 c1 = ColWithAlpha(a_fillEnd, a_alpha);
				const int   vtxStart = a_dl->VtxBuffer.Size;
				a_dl->PathClear();
				a_dl->PathArcTo(center, radius, startRad, fEnd, std::max(8, static_cast<int>(kSegs * p)));
				a_dl->PathStroke(c0, 0, thick);
				if (c0 != c1) {
					ShadeVerticesGradient(a_dl, vtxStart, center.y - radius, center.y + radius, c0, c1, true);
				}
			}

			// Border halo
			if (a_w.style.borderThickness > 0.05f) {
				const ImU32 brd = ColWithAlpha(a_w.style.borderColor, a_alpha);
				a_dl->PathClear();
				a_dl->PathArcTo(center, radius + thick * 0.5f, startRad, endRad, kSegs);
				a_dl->PathStroke(brd, 0, a_w.style.borderThickness);
			}

			// Center icon
			if (a_icon != IconId::None || !a_customIconPath.empty()) {
				const float icoHalf = std::clamp(radius * 0.36f, 6.0f, 22.0f);
				const float icoOffsetY = (a_w.textLayout != TextLayout::None && a_rightText && a_rightText[0] != '\0') ? -icoHalf * 0.45f : 0.0f;
				IconRenderer::GetSingleton()->DrawIcon(
					a_dl, a_icon,
					ImVec2(center.x - icoHalf, center.y + icoOffsetY - icoHalf),
					ImVec2(center.x + icoHalf, center.y + icoOffsetY + icoHalf),
					ColWithAlpha(a_fillStart, a_alpha), a_alpha, a_customIconPath);
			}

			if (a_w.textLayout == TextLayout::None) return;
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale, 0.55f, 2.5f);
			const ImU32 txtCol = ColWithAlpha(a_w.style.textColor, a_alpha);

			const char* primTxt = (a_rightText && a_rightText[0] != '\0') ? a_rightText : a_leftText;
			if (primTxt && primTxt[0] != '\0') {
				const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, primTxt);
				const float  ty = (a_icon != IconId::None) ? (center.y + radius * 0.16f) : (center.y - sz.y * 0.5f);
				DrawShadowText(a_dl, font, fontSize, ImVec2(center.x - sz.x * 0.5f, ty), txtCol, a_w.style.showTextShadow, primTxt);
			}
			if (a_leftText && a_leftText[0] != '\0' && a_rightText && a_rightText[0] != '\0' &&
				(a_w.textLayout == TextLayout::Below || a_w.textLayout == TextLayout::Above)) {
				const float  lSz = fontSize * 0.85f;
				const ImVec2 sz = font->CalcTextSizeA(lSz, FLT_MAX, 0.0f, a_leftText);
				const float  gap = a_w.style.textGap >= 0.0f ? a_w.style.textGap * a_w.scale : 2.0f;
				const float  yPos = (a_w.textLayout == TextLayout::Above) ? (a_min.y - lSz - gap) : (a_max.y + gap);
				DrawShadowText(a_dl, font, lSz, ImVec2(center.x - sz.x * 0.5f, yPos), txtCol, a_w.style.showTextShadow, a_leftText);
			}
		}
	}

	ImU32 ColWithAlpha(const ImVec4& a_col, float a_alphaMul) noexcept
	{
		ImVec4 c = a_col;
		c.w = std::clamp(c.w * a_alphaMul, 0.0f, 1.0f);
		return ImGui::GetColorU32(c);
	}

	namespace
	{
		float g_edgeLeft = 1.0f;  // of the edge around words, on the panel being drawn (render thread)
	}

	TextOnPanel::TextOnPanel(const ImVec4& a_bg, float a_drawn) : before_(g_edgeLeft)
	{
		const float dark = 1.0f - (0.30f * a_bg.x + 0.59f * a_bg.y + 0.11f * a_bg.z);
		const float cover = a_bg.w * std::clamp(a_drawn, 0.0f, 1.0f);
		g_edgeLeft = dark < 0.6f ? 1.0f : 1.0f - std::clamp((cover - 0.35f) / 0.30f, 0.0f, 1.0f);
	}

	TextOnPanel::~TextOnPanel() { g_edgeLeft = before_; }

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
		// an edge all around: grey words without a backing were lost on snow and sky. Dark words get a light one
		if (const float edge = Core::ConfigManager::GetSingleton()->GetHudTextOutlineFast() * g_edgeLeft; edge > 0.01f) {
			const float r = static_cast<float>(a_col & 0xFF), g = static_cast<float>((a_col >> 8) & 0xFF), b = static_cast<float>((a_col >> 16) & 0xFF);
			const bool  dark = 0.30f * r + 0.59f * g + 0.11f * b < 70.0f;
			// whole pixels: a part of one blurs small letters. The words themselves stand on one too, else the edge
			// is thicker on one side
			const float px = HudScale::Pixel();
			const float d = std::max(1.0f, std::round(a_fontSize * 0.055f / px)) * px;
			a_pos = HudScale::Snap(a_pos);
			const float whole = static_cast<float>(a_col >> 24) * edge;
			const ImU32 base = dark ? IM_COL32(245, 240, 228, 0) : IM_COL32(4, 5, 8, 0);
			const auto  at = [&](float a_x, float a_y, float a_part) {
				a_dl->AddText(a_font, a_fontSize, ImVec2(a_pos.x + a_x, a_pos.y + a_y), base | (static_cast<ImU32>(whole * a_part) << IM_COL32_A_SHIFT), a_text);
			};
			for (const float x : { -d, d }) {
				for (const float y : { -d, d }) at(x, y, 0.55f);
				at(x, 0.0f, 0.90f);
			}
			at(0.0f, -d, 0.90f);
			at(0.0f, d, 0.90f);
		} else if (HudScale::Pixel() != 1.0f) {
			a_pos = HudScale::Snap(a_pos);
			if (a_shadow) a_dl->AddText(a_font, a_fontSize, ImVec2(a_pos.x + 1.0f, a_pos.y + 1.0f), IM_COL32(0, 0, 0, (a_col >> 24) * 4 / 5), a_text);
		} else if (a_shadow) {
			const ImU32 shCol = IM_COL32(0, 0, 0, (a_col >> 24) * 4 / 5);
			a_dl->AddText(a_font, a_fontSize, ImVec2(a_pos.x + 1.0f, a_pos.y + 1.0f), shCol, a_text);
		}
		a_dl->AddText(a_font, a_fontSize, a_pos, a_col, a_text);
	}

	void ShadeVerticesGradient(
		ImDrawList* a_dl,
		int         a_vtxStart,
		float       a_axisMin,
		float       a_axisMax,
		ImU32       a_col0,
		ImU32       a_col1,
		bool        a_vertical) noexcept
	{
		const float span = a_axisMax - a_axisMin;
		if (span <= 0.5f || a_vtxStart >= a_dl->VtxBuffer.Size) return;
		const float invSpan = 1.0f / span;
		ImDrawVert* verts = a_dl->VtxBuffer.Data;
		for (int i = a_vtxStart; i < a_dl->VtxBuffer.Size; ++i) {
			const float coord = a_vertical ? verts[i].pos.y : verts[i].pos.x;
			const float t = (coord - a_axisMin) * invSpan;
			verts[i].col = LerpCol32(a_col0, a_col1, a_vertical ? (1.0f - t) : t);
		}
	}

	void DrawNineSliceImage(
		ImDrawList* a_dl,
		ImTextureID a_texId,
		ImVec2      a_texSize,
		ImVec2      a_min,
		ImVec2      a_max,
		float       a_marginPx,
		ImU32       a_tint)
	{
		if (!a_dl || a_texSize.x <= 1.0f || a_texSize.y <= 1.0f || a_marginPx <= 0.5f) {
			a_dl->AddImage(a_texId, a_min, a_max, ImVec2(0, 0), ImVec2(1, 1), a_tint);
			return;
		}
		const float dstW = a_max.x - a_min.x;
		const float dstH = a_max.y - a_min.y;
		const float mX = std::min({ a_marginPx, dstW * 0.45f, a_texSize.x * 0.45f });
		const float mY = std::min({ a_marginPx, dstH * 0.45f, a_texSize.y * 0.45f });
		const float uM = mX / a_texSize.x;
		const float vM = mY / a_texSize.y;

		const float xs[4] = { a_min.x, a_min.x + mX, a_max.x - mX, a_max.x };
		const float ys[4] = { a_min.y, a_min.y + mY, a_max.y - mY, a_max.y };
		const float us[4] = { 0.0f, uM, 1.0f - uM, 1.0f };
		const float vs[4] = { 0.0f, vM, 1.0f - vM, 1.0f };

		for (int row = 0; row < 3; ++row) {
			for (int col = 0; col < 3; ++col) {
				if (xs[col + 1] <= xs[col] + 0.1f || ys[row + 1] <= ys[row] + 0.1f) continue;
				a_dl->AddImage(
					a_texId,
					ImVec2(xs[col], ys[row]),
					ImVec2(xs[col + 1], ys[row + 1]),
					ImVec2(us[col], vs[row]),
					ImVec2(us[col + 1], vs[row + 1]),
					a_tint);
			}
		}
	}

	ImVec2 ComputeFillMinMax(
		ImVec2        a_min,
		ImVec2        a_max,
		FillDirection a_dir,
		float         a_pct,
		ImVec2&       a_outMax) noexcept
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
		case FillDirection::VerticalCenterOut: {
			const float half = h * 0.5f * p;
			const float cy = a_min.y + h * 0.5f;
			a_outMax = ImVec2(a_max.x, cy + half);
			return ImVec2(a_min.x, cy - half);
		}
		}
		a_outMax = ImVec2(a_min.x + w * p, a_max.y);
		return a_min;
	}

	namespace
	{
		ImVec4 Lerp4(const ImVec4& a, const ImVec4& b, float t) noexcept
		{
			t = std::clamp(t, 0.0f, 1.0f);
			return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
		}

		ImVec4 Brighten(const ImVec4& a, float k) noexcept
		{
			return ImVec4(std::min(1.0f, a.x * k + 0.04f), std::min(1.0f, a.y * k + 0.04f), std::min(1.0f, a.z * k + 0.04f), a.w);
		}

		int BuildBevelPts(ImVec2 a_min, ImVec2 a_max, float a_cut, ImVec2 a_out[8]) noexcept
		{
			const float c = std::max(0.0f, std::min({ a_cut, (a_max.x - a_min.x) * 0.5f, (a_max.y - a_min.y) * 0.5f }));
			a_out[0] = { a_min.x + c, a_min.y };
			a_out[1] = { a_max.x - c, a_min.y };
			a_out[2] = { a_max.x, a_min.y + c };
			a_out[3] = { a_max.x, a_max.y - c };
			a_out[4] = { a_max.x - c, a_max.y };
			a_out[5] = { a_min.x + c, a_max.y };
			a_out[6] = { a_min.x, a_max.y - c };
			a_out[7] = { a_min.x, a_min.y + c };
			return 8;
		}

		// Colours of the fill for a gradient mode (start / end may be swapped or merged).
		void GradientColors(const WidgetStyle& a_s, float a_pct, ImVec4& a_start, ImVec4& a_mid, ImVec4& a_end) noexcept
		{
			switch (a_s.gradient) {
			case GradientMode::Solid:
				a_end = a_start;
				break;
			case GradientMode::ByValue:
				a_start = a_end = Lerp4(a_end, a_start, a_pct);
				break;
			default:
				break;
			}
			a_mid = a_s.fillColorMid.w > 0.001f ? a_s.fillColorMid : Brighten(Lerp4(a_start, a_end, 0.5f), 1.25f);
		}

		// Dots / pips: segments = count.
		void DrawDots(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_min, ImVec2 a_max, float a_alpha, float a_pct, float a_phantom,
			ImVec4 a_start, ImVec4 a_end)
		{
			const bool  vertical = IsVerticalDirection(a_w.fillDir);
			const bool  reverse = a_w.fillDir == FillDirection::RightToLeft || a_w.fillDir == FillDirection::BottomToTop;
			const int   n = std::clamp(a_w.style.segments, 2, 40);
			const float len = vertical ? (a_max.y - a_min.y) : (a_max.x - a_min.x);
			const float thick = vertical ? (a_max.x - a_min.x) : (a_max.y - a_min.y);
			const float step = len / static_cast<float>(n);
			const float r = std::max(1.5f, std::min(step * 0.40f, thick * 0.5f));
			ImVec4      mid;
			GradientColors(a_w.style, a_pct, a_start, mid, a_end);
			for (int i = 0; i < n; ++i) {
				const int   slot = reverse ? (n - 1 - i) : i;
				const float along = (static_cast<float>(slot) + 0.5f) * step;
				const ImVec2 c = vertical ? ImVec2((a_min.x + a_max.x) * 0.5f, a_min.y + along) : ImVec2(a_min.x + along, (a_min.y + a_max.y) * 0.5f);
				const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
				a_dl->AddCircleFilled(c, r, ColWithAlpha(a_w.style.bgColor, a_alpha), 16);
				const float f = std::clamp(a_pct * n - static_cast<float>(i), 0.0f, 1.0f);
				const float ph = std::clamp(a_phantom * n - static_cast<float>(i), 0.0f, 1.0f);
				if (a_w.style.enablePhantom && ph > f + 0.01f) {
					a_dl->AddCircleFilled(c, r * 0.82f, ColWithAlpha(a_w.style.phantomColor, a_alpha * ph), 16);
				}
				if (f > 0.01f) {
					ImVec4 col = a_w.style.gradient == GradientMode::ThreeStop
					                 ? (t < 0.5f ? Lerp4(a_start, mid, t * 2.0f) : Lerp4(mid, a_end, (t - 0.5f) * 2.0f))
					                 : Lerp4(a_start, a_end, t);
					if (a_w.style.glow && f > 0.99f) a_dl->AddCircleFilled(c, r * 1.55f, ColWithAlpha(col, a_alpha * 0.16f), 16);
					a_dl->AddCircleFilled(c, r * (0.45f + 0.37f * f), ColWithAlpha(col, a_alpha * (0.35f + 0.65f * f)), 16);
					if (a_w.style.gloss) {
						a_dl->AddCircleFilled(ImVec2(c.x - r * 0.25f, c.y - r * 0.30f), r * 0.32f, ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha * 0.35f * f), 12);
					}
				}
				if (a_w.style.borderThickness > 0.05f) {
					a_dl->AddCircle(c, r, ColWithAlpha(a_w.style.borderColor, a_alpha), 16, std::min(a_w.style.borderThickness, 2.0f));
				}
			}
		}

		// Thin glowing line along the bottom (or the side) of the widget rect.
		void DrawLine(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_min, ImVec2 a_max, float a_alpha, float a_pct, float a_phantom,
			ImVec4 a_start, ImVec4 a_end)
		{
			const bool vertical = IsVerticalDirection(a_w.fillDir);
			ImVec2     l0 = a_min, l1 = a_max;
			if (vertical) {
				const float lw = std::clamp((a_max.x - a_min.x) * 0.3f, 2.0f, 5.0f);
				l0.x = a_max.x - lw;
			} else {
				const float lh = std::clamp((a_max.y - a_min.y) * 0.3f, 2.0f, 5.0f);
				l0.y = a_max.y - lh;
			}
			a_dl->AddRectFilled(l0, l1, ColWithAlpha(a_w.style.bgColor, a_alpha), 1.0f);
			if (a_w.style.enablePhantom && a_phantom > a_pct + 0.002f) {
				ImVec2       pMax{};
				const ImVec2 pMin = ComputeFillMinMax(l0, l1, a_w.fillDir, a_phantom, pMax);
				a_dl->AddRectFilled(pMin, pMax, ColWithAlpha(a_w.style.phantomColor, a_alpha), 1.0f);
			}
			if (a_pct <= 0.001f) return;
			ImVec4 mid;
			GradientColors(a_w.style, a_pct, a_start, mid, a_end);
			ImVec2       fMax{};
			const ImVec2 fMin = ComputeFillMinMax(l0, l1, a_w.fillDir, a_pct, fMax);
			// halo (always on for this shape - it is the whole point of it)
			for (int i = 3; i >= 1; --i) {
				const float g = static_cast<float>(i) * 1.8f;
				a_dl->AddRectFilled(ImVec2(fMin.x - g, fMin.y - g), ImVec2(fMax.x + g, fMax.y + g), ColWithAlpha(a_start, a_alpha * 0.07f), g + 1.0f);
			}
			const ImU32 c0 = ColWithAlpha(a_start, a_alpha), c1 = ColWithAlpha(a_end, a_alpha);
			if (vertical) a_dl->AddRectFilledMultiColor(fMin, fMax, c1, c1, c0, c0);
			else a_dl->AddRectFilledMultiColor(fMin, fMax, c0, c1, c1, c0);
			// bright tip
			const ImVec2 tip = vertical ? ImVec2((fMin.x + fMax.x) * 0.5f, a_w.fillDir == FillDirection::TopToBottom ? fMax.y : fMin.y)
			                            : ImVec2(a_w.fillDir == FillDirection::RightToLeft ? fMin.x : fMax.x, (fMin.y + fMax.y) * 0.5f);
			const float r = vertical ? (fMax.x - fMin.x) : (fMax.y - fMin.y);
			a_dl->AddCircleFilled(tip, r * 1.6f, ColWithAlpha(Brighten(a_start, 1.4f), a_alpha * 0.35f), 12);
			a_dl->AddCircleFilled(tip, r * 0.8f, ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha * 0.85f), 12);
		}

		// Globe: fills from the bottom, liquid surface wobbles, glass highlight on top.
		void DrawOrb(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_min, ImVec2 a_max, float a_alpha, float a_pct, float a_phantom,
			ImVec4 a_start, ImVec4 a_end)
		{
			const ImVec2 c((a_min.x + a_max.x) * 0.5f, (a_min.y + a_max.y) * 0.5f);
			const float  r = std::max(4.0f, std::min(a_max.x - a_min.x, a_max.y - a_min.y) * 0.5f - 2.0f);
			constexpr int kSegs = 48;
			ImVec4 mid;
			GradientColors(a_w.style, a_pct, a_start, mid, a_end);

			if (a_w.style.glow) {
				for (int i = 3; i >= 1; --i) {
					a_dl->AddCircle(c, r + static_cast<float>(i) * 2.2f, ColWithAlpha(a_start, a_alpha * 0.10f), kSegs, 3.0f);
				}
			}
			a_dl->AddCircleFilled(c, r, ColWithAlpha(a_w.style.bgColor, a_alpha), kSegs);

			auto liquid = [&](float a_level, ImU32 a_top, ImU32 a_bot, bool a_wave) {
				const float lvl = std::clamp(a_level, 0.0f, 1.0f);
				if (lvl <= 0.001f) return;
				const float surface = c.y + r - 2.0f * r * lvl;
				a_dl->PushClipRect(ImVec2(c.x - r - 1, surface - (a_wave ? 3.0f : 0.0f)), ImVec2(c.x + r + 1, c.y + r + 1), true);
				const int vtx = a_dl->VtxBuffer.Size;
				a_dl->AddCircleFilled(c, r - 1.0f, a_top, kSegs);
				ShadeVerticesGradient(a_dl, vtx, c.y - r, c.y + r, a_bot, a_top, true);
				a_dl->PopClipRect();
				if (a_wave && lvl < 0.995f) {
					// surface line with a slow wobble, clipped to the globe's chord
					const float half = std::sqrt(std::max(0.0f, r * r - (surface - c.y) * (surface - c.y)));
					const float tm = static_cast<float>(ImGui::GetTime());
					ImVec2      pts[17];
					for (int i = 0; i <= 16; ++i) {
						const float u = static_cast<float>(i) / 16.0f;
						const float x = c.x - half + 2.0f * half * u;
						pts[i] = ImVec2(x, surface + std::sin(u * 9.0f + tm * 2.4f) * std::min(2.0f, r * 0.04f));
					}
					a_dl->AddPolyline(pts, 17, ColWithAlpha(Brighten(a_start, 1.5f), a_alpha * 0.8f), 0, 1.5f);
				}
			};
			if (a_w.style.enablePhantom && a_phantom > a_pct + 0.002f) {
				liquid(a_phantom, ColWithAlpha(a_w.style.phantomColor, a_alpha * 0.8f), ColWithAlpha(a_w.style.phantomColor, a_alpha * 0.5f), false);
			}
			const ImVec4 top = a_w.style.gradient == GradientMode::ThreeStop ? mid : a_start;
			liquid(a_pct, ColWithAlpha(top, a_alpha), ColWithAlpha(a_end, a_alpha), true);

			// glass: big soft highlight + small sharp one
			{
				const int vtx = a_dl->VtxBuffer.Size;
				a_dl->AddCircleFilled(ImVec2(c.x - r * 0.18f, c.y - r * 0.38f), r * 0.55f, IM_COL32(255, 255, 255, 40), kSegs);
				ShadeVerticesGradient(a_dl, vtx, c.y - r * 0.93f, c.y + r * 0.17f, IM_COL32(255, 255, 255, 0),
					IM_COL32(255, 255, 255, static_cast<int>((a_w.style.gloss ? 90.0f : 45.0f) * a_alpha)), true);
				a_dl->AddCircleFilled(ImVec2(c.x - r * 0.42f, c.y - r * 0.48f), r * 0.10f, IM_COL32(255, 255, 255, static_cast<int>(120 * a_alpha)), 12);
			}
			// rim
			const float bt = std::max(1.0f, a_w.style.borderThickness);
			a_dl->AddCircle(c, r, ColWithAlpha(a_w.style.borderColor, a_alpha), kSegs, bt * 1.6f);
			a_dl->AddCircle(c, r - bt * 1.6f, IM_COL32(0, 0, 0, static_cast<int>(110 * a_alpha)), kSegs, 1.0f);
		}
	}

	void DrawProgressBar(
		ImDrawList*            a_dl,
		const HudWidgetConfig& a_w,
		ImVec2                 a_min,
		ImVec2                 a_max,
		float                  a_alpha,
		float                  a_pct,
		float                  a_phantomPct,
		const ImVec4&          a_fillStart,
		const ImVec4&          a_fillEnd,
		const char*            a_leftText,
		const char*            a_rightText,
		IconId                 a_icon,
		std::string_view       a_customIconPath)
	{
		if (IsRadialShape(a_w.barShape)) {
			DrawRadialBar(a_dl, a_w, a_min, a_max, a_alpha, a_pct, a_phantomPct,
				a_fillStart, a_fillEnd, a_leftText, a_rightText, a_icon, a_customIconPath);
			return;
		}

		const float h = a_max.y - a_min.y;
		const float w = a_max.x - a_min.x;
		const bool  vertical = IsVerticalDirection(a_w.fillDir);
		const auto  shape = a_w.barShape;
		const bool  isSkewed = (shape == BarShape::Skewed && std::abs(a_w.style.skewDeg) > 0.5f);
		const bool  isChevron = (shape == BarShape::Chevron);
		const bool  isBevel = (shape == BarShape::Beveled);
		const bool  isPoly = isChevron || isBevel;
		const bool  special = shape == BarShape::Dots || shape == BarShape::Line || shape == BarShape::Orb;
		const float skewSpan = isSkewed
		                           ? (vertical
		                                  ? std::clamp(std::tan(a_w.style.skewDeg * 0.01745329f) * (w * 0.5f), -h * 0.25f, h * 0.25f)
		                                  : std::clamp(std::tan(a_w.style.skewDeg * 0.01745329f) * (h * 0.5f), -w * 0.25f, w * 0.25f))
		                           : 0.0f;
		const float round = shape == BarShape::Rounded ? a_w.style.rounding : shape == BarShape::Pill ? std::floor(std::min(w, h) * 0.5f) : 0.0f;
		const float bevel = std::min(w, h) * 0.34f;
		ImVec2      poly[8]{};
		auto        buildPoly = [&](ImVec2 a_mn, ImVec2 a_mx) -> int {
            return isChevron ? BuildChevronPts(a_mn, a_mx, vertical, poly) : BuildBevelPts(a_mn, a_mx, bevel, poly);
		};

		// Pulse when low (applies to every shape)
		ImVec4 startCol = a_fillStart;
		ImVec4 endCol = a_fillEnd;
		if (a_w.style.pulseWhenLow && a_pct <= a_w.style.lowThreshold && a_pct > 0.001f) {
			const float wave = 0.72f + 0.28f * std::sin(static_cast<float>(ImGui::GetTime()) * 8.0f);
			startCol.x = std::min(1.0f, startCol.x * wave + (1.0f - wave));
			startCol.y *= wave;
			startCol.z *= wave;
		}

		auto* texMgr = TextureManager::GetSingleton();
		if (special) {
			if (shape == BarShape::Dots) DrawDots(a_dl, a_w, a_min, a_max, a_alpha, a_pct, a_phantomPct, startCol, endCol);
			else if (shape == BarShape::Line) DrawLine(a_dl, a_w, a_min, a_max, a_alpha, a_pct, a_phantomPct, startCol, endCol);
			else DrawOrb(a_dl, a_w, a_min, a_max, a_alpha, a_pct, a_phantomPct, startCol, endCol);
		} else {
			// Optional custom background texture
			if (!a_w.style.bgTexturePath.empty()) {
				const auto tex = texMgr->GetOrLoad(a_w.style.bgTexturePath);
				if (tex.valid) {
					DrawNineSliceImage(a_dl, tex.texId,
						ImVec2(static_cast<float>(tex.width), static_cast<float>(tex.height)),
						a_min, a_max, a_w.style.sliceMargin, ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha));
				}
			}

			// Background
			const ImU32 bgCol = ColWithAlpha(a_w.style.bgColor, a_alpha);
			if (isSkewed) {
				BuildSkewedPts(a_min, a_max, skewSpan, vertical, poly);
				a_dl->AddConvexPolyFilled(poly, 4, bgCol);
			} else if (isPoly) {
				const int n = buildPoly(a_min, a_max);
				a_dl->AddConvexPolyFilled(poly, n, bgCol);
			} else {
				a_dl->AddRectFilled(a_min, a_max, bgCol, round);
			}

			// Phantom lagging trail
			if (a_w.style.enablePhantom && a_phantomPct > a_pct + 0.002f) {
				ImVec2       pMax{};
				const ImVec2 pMin = ComputeFillMinMax(a_min, a_max, a_w.fillDir, a_phantomPct, pMax);
				const ImU32  phCol = ColWithAlpha(a_w.style.phantomColor, a_alpha);
				if (isSkewed) {
					BuildSkewedPts(pMin, pMax, skewSpan, vertical, poly);
					a_dl->AddConvexPolyFilled(poly, 4, phCol);
				} else if (isPoly) {
					const int n = buildPoly(pMin, pMax);
					a_dl->AddConvexPolyFilled(poly, n, phCol);
				} else {
					a_dl->AddRectFilled(pMin, pMax, phCol, std::min(round, std::min(pMax.x - pMin.x, pMax.y - pMin.y) * 0.5f));
				}
			}

			// Primary fill
			if (a_pct > 0.001f) {
				ImVec2       fMax{};
				const ImVec2 fMin = ComputeFillMinMax(a_min, a_max, a_w.fillDir, a_pct, fMax);
				const float  axMin = vertical ? a_min.y : a_min.x;
				const float  axMax = vertical ? a_max.y : a_max.x;
				const float  fRound = std::min(round, std::min(fMax.x - fMin.x, fMax.y - fMin.y) * 0.5f);
				ImVec4       cs = startCol, ce = endCol, cm;
				GradientColors(a_w.style, a_pct, cs, cm, ce);

				// The fill silhouette shaded c0 -> c1 over [aMin, aMax] on the given axis.
				auto drawShape = [&](ImU32 c0, ImU32 c1, float aMin, float aMax, bool aVert) {
					int vtx = a_dl->VtxBuffer.Size;
					if (isSkewed) {
						BuildSkewedPts(fMin, fMax, skewSpan, vertical, poly);
						a_dl->AddConvexPolyFilled(poly, 4, c0);
					} else if (isPoly) {
						const int n = buildPoly(fMin, fMax);
						a_dl->AddConvexPolyFilled(poly, n, c0);
					} else {
						a_dl->AddRectFilled(fMin, fMax, c0, fRound);
					}
					if (c0 != c1) ShadeVerticesGradient(a_dl, vtx, aMin, aMax, c0, c1, aVert);
				};

				if (a_w.style.glow) {
					for (int i = 3; i >= 1; --i) {
						const float g = static_cast<float>(i) * 1.7f;
						a_dl->AddRect(ImVec2(fMin.x - g, fMin.y - g), ImVec2(fMax.x + g, fMax.y + g), ColWithAlpha(cs, a_alpha * (0.20f - 0.05f * i)),
							fRound + g, 0, 2.0f);
					}
				}

				const ImU32 c0 = ColWithAlpha(cs, a_alpha);
				const ImU32 c1 = ColWithAlpha(ce, a_alpha);
				if (a_w.style.gradient == GradientMode::Cross) {
					// start on top (or the left of a vertical bar), end at the bottom
					if (vertical) drawShape(c0, c1, a_min.x, a_max.x, false);
					else drawShape(c1, c0, a_min.y, a_max.y, true);
				} else if (a_w.style.gradient == GradientMode::ThreeStop) {
					const ImU32 cmid = ColWithAlpha(cm, a_alpha);
					const float axMid = (axMin + axMax) * 0.5f;
					const float pad = 64.0f;
					// the scissor works in whole pixels: cut on one and overlap the halves by a pixel
					// (both are the mid colour there), or a 1 px gap / double line shows at the seam
					const float cut = std::floor(axMid);
					if (vertical) {
						a_dl->PushClipRect(ImVec2(a_min.x - pad, cut), ImVec2(a_max.x + pad, a_max.y + pad), true);
						drawShape(c0, cmid, axMid, axMax, true);
						a_dl->PopClipRect();
						a_dl->PushClipRect(ImVec2(a_min.x - pad, a_min.y - pad), ImVec2(a_max.x + pad, cut + 1.0f), true);
						drawShape(cmid, c1, axMin, axMid, true);
						a_dl->PopClipRect();
					} else {
						a_dl->PushClipRect(ImVec2(a_min.x - pad, a_min.y - pad), ImVec2(cut + 1.0f, a_max.y + pad), true);
						drawShape(c0, cmid, axMin, axMid, false);
						a_dl->PopClipRect();
						a_dl->PushClipRect(ImVec2(cut, a_min.y - pad), ImVec2(a_max.x + pad, a_max.y + pad), true);
						drawShape(cmid, c1, axMid, axMax, false);
						a_dl->PopClipRect();
					}
				} else {
					drawShape(c0, c1, axMin, axMax, vertical);
				}

				// glass highlight on the upper (left) half of the fill
				if (a_w.style.gloss) {
					const ImU32 hiTop = ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha * 0.34f);
					const ImU32 hiBot = ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha * 0.02f);
					if (vertical) {
						const float midX = (fMin.x + fMax.x) * 0.5f;
						a_dl->PushClipRect(ImVec2(fMin.x - 64, fMin.y - 64), ImVec2(midX, fMax.y + 64), true);
						drawShape(hiTop, hiBot, fMin.x, midX, false);
					} else {
						const float midY = (fMin.y + fMax.y) * 0.52f;
						a_dl->PushClipRect(ImVec2(fMin.x - 64, fMin.y - 64), ImVec2(fMax.x + 64, midY), true);
						drawShape(hiBot, hiTop, fMin.y, midY, true);
					}
					a_dl->PopClipRect();
				}

				// a band of light sweeping along the fill
				if (a_w.style.sheen) {
					const float len = vertical ? (fMax.y - fMin.y) : (fMax.x - fMin.x);
					if (len > 8.0f) {
						const float period = 2.8f;
						const float t = std::fmod(static_cast<float>(ImGui::GetTime()), period) / period;
						const float bw = std::max(18.0f, (vertical ? w : h) * 2.2f);
						const ImU32 clear = ColWithAlpha(ImVec4(1, 1, 1, 1), 0.0f);
						const ImU32 hot = ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha * 0.30f);
						if (vertical) {
							const float y = fMax.y + bw - (len + bw * 2.0f) * t;
							a_dl->PushClipRect(ImVec2(fMin.x - 8, std::max(fMin.y, y - bw)), ImVec2(fMax.x + 8, std::min(fMax.y, y)), true);
							drawShape(hot, clear, y - bw, y, true);
							a_dl->PopClipRect();
							a_dl->PushClipRect(ImVec2(fMin.x - 8, std::max(fMin.y, y)), ImVec2(fMax.x + 8, std::min(fMax.y, y + bw)), true);
							drawShape(clear, hot, y, y + bw, true);
							a_dl->PopClipRect();
						} else {
							const float x = fMin.x - bw + (len + bw * 2.0f) * t;
							a_dl->PushClipRect(ImVec2(std::max(fMin.x - 8, x - bw), fMin.y - 8), ImVec2(std::min(fMax.x + 8, x), fMax.y + 8), true);
							drawShape(clear, hot, x - bw, x, false);
							a_dl->PopClipRect();
							a_dl->PushClipRect(ImVec2(std::max(fMin.x - 8, x), fMin.y - 8), ImVec2(std::min(fMax.x + 8, x + bw), fMax.y + 8), true);
							drawShape(hot, clear, x, x + bw, false);
							a_dl->PopClipRect();
						}
					}
				}

				// bright cap where the fill ends
				if (a_w.style.leadingEdge && a_pct < 0.999f) {
					const ImU32 edge = ColWithAlpha(Brighten(cs, 1.6f), a_alpha * 0.95f);
					const ImU32 halo = ColWithAlpha(Brighten(cs, 1.3f), a_alpha * 0.25f);
					auto vEdge = [&](float x) {
						a_dl->AddRectFilled(ImVec2(x - 3.0f, fMin.y), ImVec2(x + 3.0f, fMax.y), halo);
						a_dl->AddLine(ImVec2(x + skewSpan, fMin.y + 1), ImVec2(x - skewSpan, fMax.y - 1), edge, 2.0f);
					};
					auto hEdge = [&](float y) {
						a_dl->AddRectFilled(ImVec2(fMin.x, y - 3.0f), ImVec2(fMax.x, y + 3.0f), halo);
						a_dl->AddLine(ImVec2(fMin.x + 1, y), ImVec2(fMax.x - 1, y), edge, 2.0f);
					};
					switch (a_w.fillDir) {
					case FillDirection::LeftToRight: vEdge(fMax.x); break;
					case FillDirection::RightToLeft: vEdge(fMin.x); break;
					case FillDirection::CenterOut: vEdge(fMin.x); vEdge(fMax.x); break;
					case FillDirection::BottomToTop: hEdge(fMin.y); break;
					case FillDirection::TopToBottom: hEdge(fMax.y); break;
					case FillDirection::VerticalCenterOut: hEdge(fMin.y); hEdge(fMax.y); break;
					}
				}
			}

			// Segmented dividers
			if (shape == BarShape::Segmented && a_w.style.segments >= 2) {
				const ImU32 divCol = ColWithAlpha(a_w.style.bgColor, a_alpha * 0.95f);
				for (int i = 1; i < a_w.style.segments; ++i) {
					const float t = static_cast<float>(i) / static_cast<float>(a_w.style.segments);
					if (vertical) {
						const float y = a_min.y + h * t;
						a_dl->AddLine(ImVec2(a_min.x + 1.0f, y), ImVec2(a_max.x - 1.0f, y), divCol, 1.5f);
					} else {
						const float x = a_min.x + w * t;
						a_dl->AddLine(ImVec2(x, a_min.y + 1.0f), ImVec2(x, a_max.y - 1.0f), divCol, 1.5f);
					}
				}
			}

			// Quarter ticks
			if (a_w.style.ticks) {
				const ImU32 dark = ColWithAlpha(ImVec4(0, 0, 0, 1), a_alpha * 0.55f);
				const ImU32 lite = ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha * 0.16f);
				for (int i = 1; i <= 3; ++i) {
					const float t = static_cast<float>(i) * 0.25f;
					const float len = i == 2 ? 0.55f : 0.35f;
					if (vertical) {
						const float y = a_min.y + h * t;
						a_dl->AddLine(ImVec2(a_min.x, y), ImVec2(a_min.x + w * len, y), dark, 1.0f);
						a_dl->AddLine(ImVec2(a_min.x, y + 1), ImVec2(a_min.x + w * len, y + 1), lite, 1.0f);
					} else {
						const float x = a_min.x + w * t;
						a_dl->AddLine(ImVec2(x, a_max.y), ImVec2(x, a_max.y - h * len), dark, 1.0f);
						a_dl->AddLine(ImVec2(x + 1, a_max.y), ImVec2(x + 1, a_max.y - h * len), lite, 1.0f);
					}
				}
			}

			// Border
			const ImU32 brdCol = ColWithAlpha(a_w.style.borderColor, a_alpha);
			if (a_w.style.borderThickness > 0.05f && (brdCol >> 24) > 0) {
				if (isSkewed) {
					BuildSkewedPts(a_min, a_max, skewSpan, vertical, poly);
					a_dl->AddPolyline(poly, 4, brdCol, ImDrawFlags_Closed, a_w.style.borderThickness);
				} else if (isPoly) {
					const int n = buildPoly(a_min, a_max);
					a_dl->AddPolyline(poly, n, brdCol, ImDrawFlags_Closed, a_w.style.borderThickness);
				} else {
					a_dl->AddRect(a_min, a_max, brdCol, round, 0, a_w.style.borderThickness);
				}
			}

			// Ornate: inner hairline + diamond caps at both ends
			if (shape == BarShape::Ornate) {
				const ImU32 hair = ColWithAlpha(a_w.style.borderColor, a_alpha * 0.45f);
				a_dl->AddRect(ImVec2(a_min.x + 2.5f, a_min.y + 2.5f), ImVec2(a_max.x - 2.5f, a_max.y - 2.5f), hair, 0.0f, 0, 1.0f);
				const float  d = std::clamp((vertical ? w : h) * 0.62f, 4.0f, 14.0f);
				const ImU32  cap = ColWithAlpha(Brighten(a_w.style.borderColor, 1.2f), a_alpha);
				const ImU32  capIn = ColWithAlpha(a_w.style.bgColor, a_alpha);
				auto diamond = [&](ImVec2 c) {
					a_dl->AddQuadFilled(ImVec2(c.x, c.y - d), ImVec2(c.x + d, c.y), ImVec2(c.x, c.y + d), ImVec2(c.x - d, c.y), cap);
					a_dl->AddQuadFilled(ImVec2(c.x, c.y - d * 0.45f), ImVec2(c.x + d * 0.45f, c.y), ImVec2(c.x, c.y + d * 0.45f), ImVec2(c.x - d * 0.45f, c.y), capIn);
				};
				if (vertical) {
					diamond(ImVec2((a_min.x + a_max.x) * 0.5f, a_min.y));
					diamond(ImVec2((a_min.x + a_max.x) * 0.5f, a_max.y));
				} else {
					diamond(ImVec2(a_min.x, (a_min.y + a_max.y) * 0.5f));
					diamond(ImVec2(a_max.x, (a_min.y + a_max.y) * 0.5f));
				}
			}

			// Optional custom frame overlay texture (supports 9-slice)
			if (!a_w.style.frameTexturePath.empty()) {
				const auto tex = texMgr->GetOrLoad(a_w.style.frameTexturePath);
				if (tex.valid) {
					DrawNineSliceImage(a_dl, tex.texId,
						ImVec2(static_cast<float>(tex.width), static_cast<float>(tex.height)),
						a_min, a_max, a_w.style.sliceMargin, ColWithAlpha(ImVec4(1, 1, 1, 1), a_alpha));
				}
			}
		}

		// Optional badge icon next to or inside bar
		float leftPad = 6.0f + (vertical ? 0.0f : std::abs(skewSpan)) + (shape == BarShape::Pill ? h * 0.3f : 0.0f);
		// what covers the bar's ends: the ornate diamond caps, a frame texture's 9-slice corners. The text
		// and the icon keep clear of them (unless the widget sets its own inset).
		float endPad = 0.0f;
		if (!vertical) {
			if (shape == BarShape::Ornate) endPad = std::clamp(h * 0.62f, 4.0f, 14.0f) + 2.0f;
			if (!a_w.style.frameTexturePath.empty() && a_w.style.sliceMargin > 0.0f) endPad = std::max(endPad, a_w.style.sliceMargin + 2.0f);
		}
		leftPad = std::max(leftPad, endPad);
		if ((a_icon != IconId::None || !a_customIconPath.empty()) && shape != BarShape::Dots) {
			if (shape == BarShape::Orb) {
				const float is = std::clamp(std::min(w, h) * 0.26f, 10.0f, 30.0f);
				const ImVec2 c((a_min.x + a_max.x) * 0.5f, (a_min.y + a_max.y) * 0.5f - std::min(w, h) * 0.18f);
				IconRenderer::GetSingleton()->DrawIcon(a_dl, a_icon, ImVec2(c.x - is * 0.5f, c.y - is * 0.5f), ImVec2(c.x + is * 0.5f, c.y + is * 0.5f),
					ColWithAlpha(a_w.style.textColor, a_alpha * 0.9f), a_alpha, a_customIconPath);
			} else {
				const float icoSz = std::clamp(std::min(w, h) - 2.0f, 10.0f, 24.0f);
				if (!vertical && w > icoSz + 26.0f) {
					const float iy = a_min.y + (h - icoSz) * 0.5f;
					const float ix = a_min.x + std::max(4.0f, endPad);
					IconRenderer::GetSingleton()->DrawIcon(a_dl, a_icon,
						ImVec2(ix, iy), ImVec2(ix + icoSz, iy + icoSz),
						ColWithAlpha(a_w.style.textColor, a_alpha), a_alpha, a_customIconPath);
					leftPad = (ix - a_min.x) + icoSz + 4.0f + std::abs(skewSpan);
				}
			}
		}

		// Typography (zero heap allocations via stack char buffer)
		if (a_w.textLayout == TextLayout::None) return;
		ImFont*     font = ImGui::GetFont();
		const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale, 0.55f, 2.5f);
		// dimmed (out of combat, say) a bar still shows how full it is, but its words were lost: they dim less
		const float dim = std::clamp(a_alpha, 0.0f, 1.0f);
		const ImU32 txtCol = ColWithAlpha(a_w.style.textColor, dim * (2.0f - dim));
		const bool  hasL = a_leftText && a_leftText[0] != '\0';
		const bool  hasR = a_rightText && a_rightText[0] != '\0';
		if (!hasL && !hasR) return;

		char combBuf[192];
		auto buildCombined = [&]() -> const char* {
			if (hasL && hasR) {
				std::snprintf(combBuf, sizeof(combBuf), "%s  %s", a_leftText, a_rightText);
				return combBuf;
			}
			return hasL ? a_leftText : a_rightText;
		};

		// The thin line keeps its text in the space above it; the orb centres its value.
		TextLayout layout = a_w.textLayout;
		if (shape == BarShape::Orb && (layout == TextLayout::InsideSplit || layout == TextLayout::InsideCenter)) {
			const char*  txt = hasR ? a_rightText : a_leftText;
			const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, txt);
			DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + (w - sz.x) * 0.5f, a_min.y + (h - sz.y) * 0.5f + std::min(w, h) * 0.08f),
				txtCol, true, txt);
			return;
		}
		ImVec2 tMin = a_min, tMax = a_max;
		if (shape == BarShape::Line && !vertical && (layout == TextLayout::InsideSplit || layout == TextLayout::InsideCenter)) {
			tMax.y = a_max.y - std::clamp(h * 0.3f, 2.0f, 5.0f) - 1.0f;
			leftPad = 2.0f;
		}
		// the widget's own spacing, when set (scaled with the widget)
		const float gapOut = a_w.style.textGap >= 0.0f ? a_w.style.textGap * a_w.scale : -1.0f;
		const float inset = a_w.style.textInset >= 0.0f ? a_w.style.textInset * a_w.scale : -1.0f;
		if (inset >= 0.0f) leftPad = inset;
		const float tw = tMax.x - tMin.x;
		const float th = tMax.y - tMin.y;

		if (layout == TextLayout::InsideCenter) {
			const char*  txt = vertical ? (hasR ? a_rightText : a_leftText) : buildCombined();
			const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, txt);
			DrawShadowText(a_dl, font, fontSize, ImVec2(tMin.x + (tw - sz.x) * 0.5f, tMin.y + (th - sz.y) * 0.5f),
				txtCol, a_w.style.showTextShadow, txt);
		} else if (layout == TextLayout::InsideSplit) {
			if (vertical) {
				if (hasL) {
					const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_leftText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(tMin.x + (tw - lsz.x) * 0.5f, tMin.y + 4.0f),
						txtCol, a_w.style.showTextShadow, a_leftText);
				}
				if (hasR) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_rightText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(tMin.x + (tw - rsz.x) * 0.5f, tMax.y - rsz.y - 4.0f),
						txtCol, a_w.style.showTextShadow, a_rightText);
				}
			} else {
				const float rPad = inset >= 0.0f ? inset : shape == BarShape::Line ? 2.0f : std::max(endPad, 6.0f + std::abs(skewSpan) + (shape == BarShape::Pill ? h * 0.3f : 0.0f));
				if (hasL) {
					const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_leftText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(tMin.x + leftPad, tMin.y + (th - lsz.y) * 0.5f),
						txtCol, a_w.style.showTextShadow, a_leftText);
				}
				if (hasR) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_rightText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(tMax.x - rPad - rsz.x, tMin.y + (th - rsz.y) * 0.5f),
						txtCol, a_w.style.showTextShadow, a_rightText);
				}
			}
		} else if (layout == TextLayout::Above || layout == TextLayout::Below) {
			const float g = gapOut >= 0.0f ? gapOut : 3.0f;
			const float yOff = (layout == TextLayout::Above) ? (-fontSize - g) : (h + g);
			const float side = inset >= 0.0f ? inset : 2.0f;
			if (vertical || shape == BarShape::Orb) {
				const char*  txt = buildCombined();
				const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, txt);
				// wider than an upright bar: kept on the screen when the bar stands at its edge
				const float right = ImGui::GetIO().DisplaySize.x - sz.x - 4.0f;
				DrawShadowText(a_dl, font, fontSize, ImVec2(std::max(4.0f, std::min(a_min.x + (w - sz.x) * 0.5f, right)), a_min.y + yOff),
					txtCol, a_w.style.showTextShadow, txt);
			} else {
				if (hasL) {
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + side, a_min.y + yOff),
						txtCol, a_w.style.showTextShadow, a_leftText);
				}
				if (hasR) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_rightText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_max.x - side - rsz.x, a_min.y + yOff),
						txtCol, a_w.style.showTextShadow, a_rightText);
				}
			}
		} else if (layout == TextLayout::Left || layout == TextLayout::Right) {
			const char*  txt = buildCombined();
			const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, txt);
			const float  g = gapOut >= 0.0f ? gapOut : 6.0f;
			const float  tx = (layout == TextLayout::Left) ? (a_min.x - sz.x - g) : (a_max.x + g);
			DrawShadowText(a_dl, font, fontSize, ImVec2(tx, a_min.y + (h - sz.y) * 0.5f),
				txtCol, a_w.style.showTextShadow, txt);
		}
	}
}
