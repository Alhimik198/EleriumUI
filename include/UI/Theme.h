#pragma once

// One look for every Elerium window: Studio, settings, popups, tooltips, the loot panel and the
// inventory. "Hearth" (default) is the inventory's warm dark panel with brass frames, gold
// highlights and wine-red selection; "Slate" is the original cyan look. The colours are
// variables so the palette can switch at runtime (SetPalette, then ApplyEleriumStyle).

namespace Elerium::UI::Theme
{
	enum class Palette : int
	{
		Hearth = 0,
		Slate = 1,
	};

	inline ImVec4 kWindowBg{ 0.063f, 0.059f, 0.055f, 0.960f };
	inline ImVec4 kCardBg{ 0.035f, 0.032f, 0.030f, 0.920f };
	inline ImVec4 kFrameBg{ 0.120f, 0.105f, 0.090f, 1.000f };
	inline ImVec4 kFrameHover{ 0.170f, 0.145f, 0.115f, 1.000f };
	inline ImVec4 kFrameActive{ 0.220f, 0.180f, 0.130f, 1.000f };

	inline ImVec4 kAccent{ 0.930f, 0.760f, 0.420f, 1.000f };
	inline ImVec4 kAccentHover{ 1.000f, 0.850f, 0.540f, 1.000f };
	inline ImVec4 kAccentActive{ 0.760f, 0.580f, 0.300f, 1.000f };

	// brass frame and wine-red selection, as the inventory draws them
	inline ImVec4 kBorder{ 0.470f, 0.400f, 0.300f, 0.600f };
	inline ImVec4 kSelect{ 0.500f, 0.100f, 0.080f, 1.000f };
	inline ImVec4 kSelectHover{ 0.620f, 0.160f, 0.110f, 1.000f };
	inline ImVec4 kText{ 0.940f, 0.910f, 0.850f, 1.000f };

	inline ImVec4 kAmber{ 0.960f, 0.660f, 0.220f, 1.000f };
	inline ImVec4 kGood{ 0.420f, 0.820f, 0.440f, 1.000f };
	inline ImVec4 kWarn{ 1.000f, 0.780f, 0.280f, 1.000f };
	inline ImVec4 kBad{ 0.940f, 0.340f, 0.300f, 1.000f };
	inline ImVec4 kMuted{ 0.620f, 0.580f, 0.520f, 1.000f };

	inline Palette g_palette{ Palette::Hearth };

	inline void SetPalette(Palette a_p)
	{
		g_palette = a_p;
		if (a_p == Palette::Slate) {
			kWindowBg = { 0.055f, 0.067f, 0.086f, 0.945f };
			kCardBg = { 0.090f, 0.110f, 0.138f, 0.955f };
			kFrameBg = { 0.130f, 0.155f, 0.195f, 1.000f };
			kFrameHover = { 0.175f, 0.215f, 0.270f, 1.000f };
			kFrameActive = { 0.220f, 0.275f, 0.340f, 1.000f };
			kAccent = { 0.220f, 0.800f, 0.960f, 1.000f };
			kAccentHover = { 0.340f, 0.870f, 1.000f, 1.000f };
			kAccentActive = { 0.140f, 0.650f, 0.820f, 1.000f };
			kBorder = { 0.180f, 0.250f, 0.330f, 0.900f };
			kSelect = { 0.140f, 0.520f, 0.680f, 1.000f };
			kSelectHover = { 0.180f, 0.600f, 0.780f, 1.000f };
			kText = { 0.940f, 0.960f, 0.990f, 1.000f };
			kGood = { 0.340f, 0.850f, 0.520f, 1.000f };
			kBad = { 0.940f, 0.340f, 0.340f, 1.000f };
			kMuted = { 0.560f, 0.610f, 0.680f, 1.000f };
		} else {
			kWindowBg = { 0.063f, 0.059f, 0.055f, 0.960f };
			kCardBg = { 0.035f, 0.032f, 0.030f, 0.920f };
			kFrameBg = { 0.120f, 0.105f, 0.090f, 1.000f };
			kFrameHover = { 0.170f, 0.145f, 0.115f, 1.000f };
			kFrameActive = { 0.220f, 0.180f, 0.130f, 1.000f };
			kAccent = { 0.930f, 0.760f, 0.420f, 1.000f };
			kAccentHover = { 1.000f, 0.850f, 0.540f, 1.000f };
			kAccentActive = { 0.760f, 0.580f, 0.300f, 1.000f };
			kBorder = { 0.470f, 0.400f, 0.300f, 0.600f };
			kSelect = { 0.500f, 0.100f, 0.080f, 1.000f };
			kSelectHover = { 0.620f, 0.160f, 0.110f, 1.000f };
			kText = { 0.940f, 0.910f, 0.850f, 1.000f };
			kGood = { 0.420f, 0.820f, 0.440f, 1.000f };
			kBad = { 0.940f, 0.340f, 0.300f, 1.000f };
			kMuted = { 0.620f, 0.580f, 0.520f, 1.000f };
		}
	}

	inline void PushActiveButtonStyle()
	{
		ImGui::PushStyleColor(ImGuiCol_Button, kSelect);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kSelectHover);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccentActive);
	}

	inline void PopActiveButtonStyle()
	{
		ImGui::PopStyleColor(3);
	}

	inline ImVec4 WithAlpha(const ImVec4& a_c, float a_a) { return ImVec4(a_c.x, a_c.y, a_c.z, a_a); }

	inline void ApplyEleriumStyle(ImGuiStyle& a_style)
	{
		ImGui::StyleColorsDark(&a_style);
		const bool hearth = g_palette == Palette::Hearth;

		// the inventory's tighter, squarer corners
		a_style.WindowRounding = hearth ? 4.0f : 10.0f;
		a_style.ChildRounding = hearth ? 3.0f : 7.0f;
		a_style.FrameRounding = hearth ? 3.0f : 5.0f;
		a_style.PopupRounding = hearth ? 4.0f : 7.0f;
		a_style.ScrollbarRounding = hearth ? 3.0f : 5.0f;
		a_style.GrabRounding = hearth ? 2.0f : 5.0f;
		a_style.TabRounding = hearth ? 3.0f : 6.0f;

		a_style.WindowPadding = ImVec2(11.0f, 9.0f);
		a_style.FramePadding = ImVec2(7.0f, 4.0f);
		a_style.CellPadding = ImVec2(6.0f, 4.0f);
		a_style.ItemSpacing = ImVec2(7.0f, 5.0f);
		a_style.ItemInnerSpacing = ImVec2(5.0f, 4.0f);
		a_style.WindowBorderSize = 1.0f;
		a_style.ChildBorderSize = 1.0f;
		a_style.PopupBorderSize = 1.0f;
		a_style.ScrollbarSize = 11.0f;
		a_style.GrabMinSize = 10.0f;

		auto* c = a_style.Colors;
		c[ImGuiCol_Text] = kText;
		c[ImGuiCol_TextDisabled] = kMuted;

		c[ImGuiCol_WindowBg] = kWindowBg;
		c[ImGuiCol_ChildBg] = kCardBg;
		c[ImGuiCol_PopupBg] = hearth ? ImVec4(0.055f, 0.050f, 0.046f, 0.98f) : ImVec4(0.065f, 0.080f, 0.105f, 0.98f);

		c[ImGuiCol_Border] = kBorder;
		c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

		c[ImGuiCol_FrameBg] = kFrameBg;
		c[ImGuiCol_FrameBgHovered] = kFrameHover;
		c[ImGuiCol_FrameBgActive] = kFrameActive;

		c[ImGuiCol_TitleBg] = hearth ? ImVec4(0.070f, 0.062f, 0.056f, 0.98f) : ImVec4(0.055f, 0.070f, 0.095f, 0.98f);
		c[ImGuiCol_TitleBgActive] = hearth ? ImVec4(0.180f, 0.070f, 0.050f, 0.98f) : ImVec4(0.075f, 0.125f, 0.175f, 0.98f);
		c[ImGuiCol_TitleBgCollapsed] = WithAlpha(c[ImGuiCol_TitleBg], 0.75f);
		c[ImGuiCol_MenuBarBg] = hearth ? ImVec4(0.080f, 0.072f, 0.064f, 1.0f) : ImVec4(0.070f, 0.085f, 0.110f, 1.0f);

		c[ImGuiCol_ScrollbarBg] = WithAlpha(kCardBg, 0.65f);
		c[ImGuiCol_ScrollbarGrab] = hearth ? ImVec4(0.32f, 0.27f, 0.20f, 0.90f) : ImVec4(0.22f, 0.28f, 0.36f, 0.90f);
		c[ImGuiCol_ScrollbarGrabHovered] = kAccentActive;
		c[ImGuiCol_ScrollbarGrabActive] = kAccent;

		c[ImGuiCol_CheckMark] = kAccent;
		c[ImGuiCol_SliderGrab] = hearth ? kAccentActive : ImVec4(0.88f, 0.94f, 0.99f, 1.00f);
		c[ImGuiCol_SliderGrabActive] = kAccent;

		c[ImGuiCol_Button] = kFrameBg;
		c[ImGuiCol_ButtonHovered] = hearth ? ImVec4(0.30f, 0.12f, 0.08f, 0.95f) : ImVec4(0.19f, 0.29f, 0.38f, 0.95f);
		c[ImGuiCol_ButtonActive] = kSelect;

		c[ImGuiCol_Header] = WithAlpha(kSelect, 0.72f);
		c[ImGuiCol_HeaderHovered] = WithAlpha(kSelectHover, 0.85f);
		c[ImGuiCol_HeaderActive] = kSelect;

		c[ImGuiCol_Separator] = WithAlpha(kBorder, 0.50f);
		c[ImGuiCol_SeparatorHovered] = kAccentActive;
		c[ImGuiCol_SeparatorActive] = kAccent;
		c[ImGuiCol_ResizeGrip] = WithAlpha(kBorder, 0.30f);
		c[ImGuiCol_ResizeGripHovered] = kAccentActive;
		c[ImGuiCol_ResizeGripActive] = kAccent;

		c[ImGuiCol_Tab] = hearth ? ImVec4(0.090f, 0.080f, 0.070f, 1.00f) : ImVec4(0.095f, 0.115f, 0.145f, 1.00f);
		c[ImGuiCol_TabHovered] = WithAlpha(kSelectHover, 0.90f);
		c[ImGuiCol_TabSelected] = kSelect;
		c[ImGuiCol_TabSelectedOverline] = kAccent;
		c[ImGuiCol_TabDimmed] = c[ImGuiCol_Tab];
		c[ImGuiCol_TabDimmedSelected] = WithAlpha(kSelect, 0.70f);

		c[ImGuiCol_PlotLines] = kAccent;
		c[ImGuiCol_PlotHistogram] = kAccent;
		c[ImGuiCol_TextSelectedBg] = WithAlpha(kSelect, 0.55f);
		c[ImGuiCol_DragDropTarget] = kAccent;
		c[ImGuiCol_NavCursor] = kAccent;
		// The default modal dim is a light grey that washes the whole screen out; darken instead.
		c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
		c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.45f);
	}
}
