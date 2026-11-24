#pragma once

namespace Elerium::UI::Theme
{
	inline constexpr ImVec4 kWindowBg{ 0.055f, 0.067f, 0.086f, 0.945f };
	inline constexpr ImVec4 kCardBg{ 0.090f, 0.110f, 0.138f, 0.955f };
	inline constexpr ImVec4 kFrameBg{ 0.130f, 0.155f, 0.195f, 1.000f };
	inline constexpr ImVec4 kFrameHover{ 0.175f, 0.215f, 0.270f, 1.000f };
	inline constexpr ImVec4 kFrameActive{ 0.220f, 0.275f, 0.340f, 1.000f };

	inline constexpr ImVec4 kAccent{ 0.220f, 0.800f, 0.960f, 1.000f };
	inline constexpr ImVec4 kAccentHover{ 0.340f, 0.870f, 1.000f, 1.000f };
	inline constexpr ImVec4 kAccentActive{ 0.140f, 0.650f, 0.820f, 1.000f };

	inline constexpr ImVec4 kAmber{ 0.960f, 0.660f, 0.220f, 1.000f };
	inline constexpr ImVec4 kGood{ 0.340f, 0.850f, 0.520f, 1.000f };
	inline constexpr ImVec4 kWarn{ 1.000f, 0.780f, 0.280f, 1.000f };
	inline constexpr ImVec4 kBad{ 0.940f, 0.340f, 0.340f, 1.000f };
	inline constexpr ImVec4 kMuted{ 0.560f, 0.610f, 0.680f, 1.000f };

	inline void PushActiveButtonStyle()
	{
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.68f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccent);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccentActive);
	}

	inline void PopActiveButtonStyle()
	{
		ImGui::PopStyleColor(3);
	}

	inline void ApplyEleriumStyle(ImGuiStyle& a_style)
	{
		ImGui::StyleColorsDark(&a_style);

		a_style.WindowRounding = 10.0f;
		a_style.ChildRounding = 7.0f;
		a_style.FrameRounding = 5.0f;
		a_style.PopupRounding = 7.0f;
		a_style.ScrollbarRounding = 5.0f;
		a_style.GrabRounding = 5.0f;
		a_style.TabRounding = 6.0f;

		a_style.WindowPadding = ImVec2(11.0f, 9.0f);
		a_style.FramePadding = ImVec2(7.0f, 4.0f);
		a_style.CellPadding = ImVec2(6.0f, 4.0f);
		a_style.ItemSpacing = ImVec2(7.0f, 5.0f);
		a_style.ItemInnerSpacing = ImVec2(5.0f, 4.0f);
		a_style.WindowBorderSize = 1.0f;
		a_style.ChildBorderSize = 1.0f;
		a_style.ScrollbarSize = 11.0f;
		a_style.GrabMinSize = 10.0f;

		auto* c = a_style.Colors;
		c[ImGuiCol_Text] = ImVec4(0.94f, 0.96f, 0.99f, 1.00f);
		c[ImGuiCol_TextDisabled] = kMuted;

		c[ImGuiCol_WindowBg] = kWindowBg;
		c[ImGuiCol_ChildBg] = kCardBg;
		c[ImGuiCol_PopupBg] = ImVec4(0.065f, 0.080f, 0.105f, 0.98f);

		c[ImGuiCol_Border] = ImVec4(0.18f, 0.25f, 0.33f, 0.90f);
		c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

		c[ImGuiCol_FrameBg] = kFrameBg;
		c[ImGuiCol_FrameBgHovered] = kFrameHover;
		c[ImGuiCol_FrameBgActive] = kFrameActive;

		c[ImGuiCol_TitleBg] = ImVec4(0.055f, 0.070f, 0.095f, 0.98f);
		c[ImGuiCol_TitleBgActive] = ImVec4(0.075f, 0.125f, 0.175f, 0.98f);
		c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.055f, 0.070f, 0.095f, 0.75f);

		c[ImGuiCol_ScrollbarBg] = ImVec4(0.045f, 0.055f, 0.072f, 0.65f);
		c[ImGuiCol_ScrollbarGrab] = ImVec4(0.22f, 0.28f, 0.36f, 0.90f);
		c[ImGuiCol_ScrollbarGrabHovered] = kAccent;
		c[ImGuiCol_ScrollbarGrabActive] = kAccentHover;

		c[ImGuiCol_CheckMark] = kAccent;
		c[ImGuiCol_SliderGrab] = ImVec4(0.88f, 0.94f, 0.99f, 1.00f);
		c[ImGuiCol_SliderGrabActive] = kAccent;

		c[ImGuiCol_Button] = kFrameBg;
		c[ImGuiCol_ButtonHovered] = ImVec4(0.19f, 0.29f, 0.38f, 0.95f);
		c[ImGuiCol_ButtonActive] = kAccentActive;

		c[ImGuiCol_Header] = ImVec4(0.14f, 0.27f, 0.37f, 0.72f);
		c[ImGuiCol_HeaderHovered] = ImVec4(0.18f, 0.38f, 0.50f, 0.85f);
		c[ImGuiCol_HeaderActive] = kAccentActive;

		c[ImGuiCol_Tab] = ImVec4(0.095f, 0.115f, 0.145f, 1.00f);
		c[ImGuiCol_TabHovered] = ImVec4(0.16f, 0.39f, 0.52f, 0.90f);
		c[ImGuiCol_TabSelected] = ImVec4(0.13f, 0.34f, 0.46f, 1.00f);
		c[ImGuiCol_TabSelectedOverline] = kAccent;
	}
}
