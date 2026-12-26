#pragma once

#include "HUD/HudTypes.h"
#include "HUD/IconRenderer.h"

namespace Elerium::HUD::BarPrimitives
{
	ImU32 ColWithAlpha(const ImVec4& a_col, float a_alphaMul) noexcept;

	void DrawShadowText(
		ImDrawList* a_dl,
		ImFont*     a_font,
		float       a_fontSize,
		ImVec2      a_pos,
		ImU32       a_col,
		bool        a_shadow,
		const char* a_text);

	// While it lives, words are drawn on a panel of their own: a dark one makes the edge around them needless (small dim
	// letters only got muddy). a_drawn: how much of the panel is seen
	class TextOnPanel
	{
	public:
		TextOnPanel(const ImVec4& a_bg, float a_drawn);
		~TextOnPanel();
		TextOnPanel(const TextOnPanel&) = delete;
		TextOnPanel& operator=(const TextOnPanel&) = delete;

	private:
		float before_;
	};

	void ShadeVerticesGradient(
		ImDrawList* a_dl,
		int         a_vtxStart,
		float       a_axisMin,
		float       a_axisMax,
		ImU32       a_col0,
		ImU32       a_col1,
		bool        a_vertical) noexcept;

	void DrawNineSliceImage(
		ImDrawList* a_dl,
		ImTextureID a_texId,
		ImVec2      a_texSize,
		ImVec2      a_min,
		ImVec2      a_max,
		float       a_marginPx,
		ImU32       a_tint);

	ImVec2 ComputeFillMinMax(
		ImVec2        a_min,
		ImVec2        a_max,
		FillDirection a_dir,
		float         a_pct,
		ImVec2&       a_outMax) noexcept;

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
		IconId                 a_icon = IconId::None,
		std::string_view       a_customIconPath = {});
}
