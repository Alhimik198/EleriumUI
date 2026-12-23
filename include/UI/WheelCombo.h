#pragma once

// Combo boxes the mouse wheel turns: with the pointer resting on a closed combo, the wheel picks the
// entry above / below without opening the list, and the window under it does not scroll.
//
// A combo written as BeginComboW / ComboItem / EndComboW works with any body: when the wheel turns, the
// body runs once in a hidden window to learn which entry is chosen and how many there are, and on the
// next frame once more, where ComboItem returns true for the neighbour, so the body's own code applies
// it exactly as a click would. The pointer must rest a moment (as for a tooltip) so that scrolling a
// window past a combo does not change it.

namespace Elerium::UI
{
	// over a closed combo (the last item): -1 the entry above, +1 the entry below, 0 nothing
	inline int ComboWheel()
	{
		if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_NoSharedDelay)) return 0;
		ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);  // the window does not scroll
		const float w = ImGui::GetIO().MouseWheel;
		return w > 0.0f ? -1 : w < 0.0f ? 1 : 0;
	}

	namespace detail
	{
		struct WheelPick
		{
			ImGuiID id{ 0 };
			int     phase{ 0 };  // 1 = learning the entries, 2 = picking
			int     dir{ 0 };
			int     sel{ -1 };
			int     idx{ 0 };
			int     target{ -1 };
			int     frame{ -1 };  // the frame that learned the entries: the pick is for the very next one only
			bool    active{ false };
		};
		inline WheelPick& Pick()
		{
			static WheelPick s;
			return s;
		}
		inline void BeginHidden()
		{
			ImGui::SetNextWindowPos(ImVec2(-30000.0f, -30000.0f), ImGuiCond_Always);
			ImGui::Begin("##EleriumWheelPick", nullptr,
				ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings |
					ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground);
		}
	}

	inline bool BeginComboW(const char* a_label, const char* a_preview, ImGuiComboFlags a_flags = 0)
	{
		auto& w = detail::Pick();
		if (ImGui::BeginCombo(a_label, a_preview, a_flags)) return true;  // the list is open: as ever
		if (w.active) return false;                                      // a combo inside a hidden body
		const ImGuiID id = ImGui::GetItemID();
		// a pick left over from a combo that is no longer drawn (the page changed) must not land on it later
		if (w.phase == 2 && w.frame != ImGui::GetFrameCount() - 1 && w.frame != ImGui::GetFrameCount()) w = {};
		if (w.phase == 2 && w.id == id) {
			detail::BeginHidden();
			w.active = true;
			w.idx = 0;
			return true;
		}
		const int d = ComboWheel();
		if (!d) return false;
		w = {};
		w.id = id, w.phase = 1, w.dir = d, w.active = true;
		detail::BeginHidden();
		return true;
	}

	inline bool ComboItem(const char* a_label, bool a_selected = false, ImGuiSelectableFlags a_flags = 0, const ImVec2& a_size = ImVec2(0, 0))
	{
		auto& w = detail::Pick();
		if (!w.active) return ImGui::Selectable(a_label, a_selected, a_flags, a_size);
		const int i = w.idx++;
		if (w.phase == 1) {
			if (a_selected && w.sel < 0) w.sel = i;
			return false;
		}
		return i == w.target;
	}

	inline void EndComboW()
	{
		auto& w = detail::Pick();
		if (!w.active) {
			ImGui::EndCombo();
			return;
		}
		ImGui::End();
		w.active = false;
		if (w.phase == 1) {
			const int n = w.idx;
			w.target = w.sel < 0 ? (w.dir > 0 ? 0 : n - 1) : w.sel + w.dir;
			if (n <= 0 || w.target < 0 || w.target >= n) w = {};
			else {
				w.phase = 2;
				w.frame = ImGui::GetFrameCount();
			}
		} else {
			w = {};
		}
	}

	// ImGui::Combo over an array of names, turned by the wheel as well
	inline bool WheelCombo(const char* a_label, int* a_cur, const char* const a_items[], int a_count)
	{
		bool changed = false;
		const char* preview = (*a_cur >= 0 && *a_cur < a_count) ? a_items[*a_cur] : "";
		if (ImGui::BeginCombo(a_label, preview)) {
			for (int i = 0; i < a_count; ++i) {
				const bool sel = i == *a_cur;
				if (ImGui::Selectable(a_items[i], sel) && !sel) {
					*a_cur = i;
					changed = true;
				}
				if (sel) ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		} else if (const int d = a_count > 0 ? ComboWheel() : 0) {
			const int v = std::clamp(*a_cur + d, 0, a_count - 1);
			if (v != *a_cur) {
				*a_cur = v;
				changed = true;
			}
		}
		return changed;
	}
}
