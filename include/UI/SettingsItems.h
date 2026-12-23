#pragma once

#include "UI/WheelCombo.h"

// The controls of the settings pages. The search opens a page at one setting: that setting is scrolled to
// and framed for a moment. Every control here tells its label to Spot, which does it, so a page needs
// nothing of its own for this.

namespace Elerium::UI::SettingsItems
{
	class Spot
	{
	public:
		static void Show(std::string a_label)
		{
			S() = { std::move(a_label), -1.0, ImGui::GetFrameCount() };
		}
		// looked for and not found yet (a page opens what is folded meanwhile)
		static bool Seeking() { return !S().label.empty() && S().foundAt < 0.0; }
		static bool Is(std::string_view a_label) { return !S().label.empty() && Text(a_label).starts_with(Text(S().label)); }

		// the last item is the control of a_label
		static void Item(std::string_view a_label)
		{
			auto& s = S();
			if (s.label.empty()) return;
			const double now = ImGui::GetTime();
			if (s.foundAt < 0.0) {
				if (ImGui::GetFrameCount() - s.askedFrame > 10) {  // not on this page (hidden just now): forget it
					s.label.clear();
					return;
				}
				if (!Is(a_label)) return;
				s.foundAt = now;
				s.id = ImGui::GetItemID();
				s.text = std::string(Text(a_label));
				ImGui::SetScrollHereY(0.35f);
			}
			if (Text(a_label) != s.text || ImGui::GetItemID() != s.id) return;
			const float t = static_cast<float>(now - s.foundAt);
			if (t > 2.4f) {
				s.label.clear();
				return;
			}
			ImVec4 c = Theme::kAccent;
			c.w = (0.55f + 0.45f * std::cos(t * 7.0f)) * std::min(1.0f, 2.4f - t);
			const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
			ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x - 4.0f, a.y - 3.0f), ImVec2(b.x + 4.0f, b.y + 3.0f), ImGui::ColorConvertFloat4ToU32(c), 4.0f, 0, 2.0f);
		}

	private:
		struct State
		{
			std::string label;
			double      foundAt{ -1.0 };
			int         askedFrame{ 0 };
			ImGuiID     id{ 0 };
			std::string text;
		};
		static State& S()
		{
			static State s;
			return s;
		}
		static std::string_view Text(std::string_view a_l) { return a_l.substr(0, a_l.find("##")); }  // without the ImGui id
	};

	inline bool Checkbox(const char* a_l, bool* a_v)
	{
		const bool r = ImGui::Checkbox(a_l, a_v);
		Spot::Item(a_l);
		return r;
	}
	inline bool Button(const char* a_l, const ImVec2& a_s = ImVec2(0, 0))
	{
		const bool r = ImGui::Button(a_l, a_s);
		Spot::Item(a_l);
		return r;
	}
	inline bool SliderFloat(const char* a_l, float* a_v, float a_lo, float a_hi, const char* a_f = "%.3f")
	{
		const bool r = ImGui::SliderFloat(a_l, a_v, a_lo, a_hi, a_f, ImGuiSliderFlags_AlwaysClamp);
		Spot::Item(a_l);
		return r;
	}
	inline bool SliderInt(const char* a_l, int* a_v, int a_lo, int a_hi)
	{
		const bool r = ImGui::SliderInt(a_l, a_v, a_lo, a_hi, "%d", ImGuiSliderFlags_AlwaysClamp);
		Spot::Item(a_l);
		return r;
	}
	inline bool WheelCombo(const char* a_l, int* a_v, const char* const* a_items, int a_n)
	{
		const bool r = UI::WheelCombo(a_l, a_v, a_items, a_n);
		Spot::Item(a_l);
		return r;
	}
	// a group that folds; opened when the search looks for something
	inline bool Header(const char* a_l, bool a_open = false)
	{
		if (Spot::Seeking()) ImGui::SetNextItemOpen(true);
		const bool r = ImGui::CollapsingHeader(a_l, a_open ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None);
		Spot::Item(a_l);
		return r;
	}
}
