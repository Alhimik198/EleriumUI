#include "HUD/BarPrimitives.h"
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
				const float  yPos = (a_w.textLayout == TextLayout::Above) ? (a_min.y - lSz - 2.0f) : (a_max.y + 2.0f);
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
		const bool  isSkewed = (a_w.barShape == BarShape::Skewed && std::abs(a_w.style.skewDeg) > 0.5f);
		const bool  isChevron = (a_w.barShape == BarShape::Chevron);
		const float skewSpan = isSkewed
		                           ? (vertical
		                                  ? std::clamp(std::tan(a_w.style.skewDeg * 0.01745329f) * (w * 0.5f), -h * 0.25f, h * 0.25f)
		                                  : std::clamp(std::tan(a_w.style.skewDeg * 0.01745329f) * (h * 0.5f), -w * 0.25f, w * 0.25f))
		                           : 0.0f;
		const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;

		// Optional custom background texture
		auto* texMgr = TextureManager::GetSingleton();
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
		ImVec2      poly[6]{};
		if (isSkewed) {
			BuildSkewedPts(a_min, a_max, skewSpan, vertical, poly);
			a_dl->AddConvexPolyFilled(poly, 4, bgCol);
		} else if (isChevron) {
			const int n = BuildChevronPts(a_min, a_max, vertical, poly);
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
			} else if (isChevron) {
				const int n = BuildChevronPts(pMin, pMax, vertical, poly);
				a_dl->AddConvexPolyFilled(poly, n, phCol);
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
			ImVec2       fMax{};
			const ImVec2 fMin = ComputeFillMinMax(a_min, a_max, a_w.fillDir, a_pct, fMax);
			const ImU32  c0 = ColWithAlpha(startCol, a_alpha);
			const ImU32  c1 = ColWithAlpha(endCol, a_alpha);
			const float  axMin = vertical ? a_min.y : a_min.x;
			const float  axMax = vertical ? a_max.y : a_max.x;

			if (isSkewed) {
				BuildSkewedPts(fMin, fMax, skewSpan, vertical, poly);
				DrawGradientPoly(a_dl, poly, 4, c0, c1, axMin, axMax, vertical);
			} else if (isChevron) {
				const int n = BuildChevronPts(fMin, fMax, vertical, poly);
				DrawGradientPoly(a_dl, poly, n, c0, c1, axMin, axMax, vertical);
			} else if (round > 0.5f) {
				const int vtxStart = a_dl->VtxBuffer.Size;
				a_dl->AddRectFilled(fMin, fMax, c0, round);
				if (c0 != c1) {
					ShadeVerticesGradient(a_dl, vtxStart, axMin, axMax, c0, c1, vertical);
				}
			} else if (vertical) {
				a_dl->AddRectFilledMultiColor(fMin, fMax, c1, c1, c0, c0);
			} else {
				a_dl->AddRectFilledMultiColor(fMin, fMax, c0, c1, c1, c0);
			}
		}

		// Segmented dividers
		if (a_w.barShape == BarShape::Segmented && a_w.style.segments >= 2) {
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

		// Border
		const ImU32 brdCol = ColWithAlpha(a_w.style.borderColor, a_alpha);
		if (a_w.style.borderThickness > 0.05f && (brdCol >> 24) > 0) {
			if (isSkewed) {
				BuildSkewedPts(a_min, a_max, skewSpan, vertical, poly);
				a_dl->AddPolyline(poly, 4, brdCol, ImDrawFlags_Closed, a_w.style.borderThickness);
			} else if (isChevron) {
				const int n = BuildChevronPts(a_min, a_max, vertical, poly);
				a_dl->AddPolyline(poly, n, brdCol, ImDrawFlags_Closed, a_w.style.borderThickness);
			} else {
				a_dl->AddRect(a_min, a_max, brdCol, round, 0, a_w.style.borderThickness);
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

		// Optional badge icon next to or inside bar
		float leftPad = 6.0f + (vertical ? 0.0f : std::abs(skewSpan));
		if (a_icon != IconId::None || !a_customIconPath.empty()) {
			const float icoSz = std::clamp(std::min(w, h) - 2.0f, 10.0f, 24.0f);
			if (!vertical && w > icoSz + 26.0f) {
				const float iy = a_min.y + (h - icoSz) * 0.5f;
				IconRenderer::GetSingleton()->DrawIcon(a_dl, a_icon,
					ImVec2(a_min.x + 4.0f, iy), ImVec2(a_min.x + 4.0f + icoSz, iy + icoSz),
					ColWithAlpha(a_w.style.textColor, a_alpha), a_alpha, a_customIconPath);
				leftPad = icoSz + 8.0f + std::abs(skewSpan);
			}
		}

		// Typography (zero heap allocations via stack char buffer)
		if (a_w.textLayout == TextLayout::None) return;
		ImFont*     font = ImGui::GetFont();
		const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale, 0.55f, 2.5f);
		const ImU32 txtCol = ColWithAlpha(a_w.style.textColor, a_alpha);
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

		if (a_w.textLayout == TextLayout::InsideCenter) {
			const char*  txt = vertical ? (hasR ? a_rightText : a_leftText) : buildCombined();
			const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, txt);
			DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + (w - sz.x) * 0.5f, a_min.y + (h - sz.y) * 0.5f),
				txtCol, a_w.style.showTextShadow, txt);
		} else if (a_w.textLayout == TextLayout::InsideSplit) {
			if (vertical) {
				if (hasL) {
					const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_leftText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + (w - lsz.x) * 0.5f, a_min.y + 4.0f),
						txtCol, a_w.style.showTextShadow, a_leftText);
				}
				if (hasR) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_rightText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + (w - rsz.x) * 0.5f, a_max.y - rsz.y - 4.0f),
						txtCol, a_w.style.showTextShadow, a_rightText);
				}
			} else {
				if (hasL) {
					const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_leftText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + leftPad, a_min.y + (h - lsz.y) * 0.5f),
						txtCol, a_w.style.showTextShadow, a_leftText);
				}
				if (hasR) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_rightText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_max.x - (6.0f + std::abs(skewSpan)) - rsz.x, a_min.y + (h - rsz.y) * 0.5f),
						txtCol, a_w.style.showTextShadow, a_rightText);
				}
			}
		} else if (a_w.textLayout == TextLayout::Above || a_w.textLayout == TextLayout::Below) {
			const float yOff = (a_w.textLayout == TextLayout::Above) ? (-fontSize - 3.0f) : (h + 3.0f);
			if (vertical) {
				const char*  txt = buildCombined();
				const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, txt);
				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + (w - sz.x) * 0.5f, a_min.y + yOff),
					txtCol, a_w.style.showTextShadow, txt);
			} else {
				if (hasL) {
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 2.0f, a_min.y + yOff),
						txtCol, a_w.style.showTextShadow, a_leftText);
				}
				if (hasR) {
					const ImVec2 rsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, a_rightText);
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_max.x - 2.0f - rsz.x, a_min.y + yOff),
						txtCol, a_w.style.showTextShadow, a_rightText);
				}
			}
		} else if (a_w.textLayout == TextLayout::Left || a_w.textLayout == TextLayout::Right) {
			const char*  txt = buildCombined();
			const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, txt);
			const float  tx = (a_w.textLayout == TextLayout::Left) ? (a_min.x - sz.x - 6.0f) : (a_max.x + 6.0f);
			DrawShadowText(a_dl, font, fontSize, ImVec2(tx, a_min.y + (h - sz.y) * 0.5f),
				txtCol, a_w.style.showTextShadow, txt);
		}
	}
}
