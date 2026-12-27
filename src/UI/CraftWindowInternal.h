#pragma once

// Shared by the crafting page's files (CraftWindow.cpp, CraftWindowAlchemy.cpp).

#include "UI/MenuSkin.h"

namespace Elerium::UI::CraftDetail
{
	// the player's skill level for the headers (0 while the player is not there)
	inline float PlayerSkill(RE::ActorValue a_av)
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		auto* avo = p ? p->AsActorValueOwner() : nullptr;
		return avo ? avo->GetActorValue(a_av) : 0.0f;
	}

	inline float Big() { return std::max(1.0f, ImGui::GetFontSize() / 17.5f); }  // larger letters need larger buttons

	// one line, its letters smaller when it would not fit (down to a_least of their size)
	inline void AddTextFit(ImDrawList* a_dl, ImVec2 a_pos, float a_width, ImU32 a_col, const char* a_text, float a_least = 0.7f)
	{
		const float fs = ImGui::GetFontSize(), w = ImGui::CalcTextSize(a_text).x;
		const float k = w > a_width && w > 0.0f ? std::max(a_least, a_width / w) : 1.0f;
		a_dl->AddText(ImGui::GetFont(), fs * k, ImVec2(a_pos.x, a_pos.y + fs * (1.0f - k) * 0.5f), a_col, a_text);
	}

	// the window skin's colours (references into the live skin)
	inline const ImVec4& kGold = MS().gold;
	inline const ImVec4& kFrameC = MS().frame;
	inline const ImVec4& kLack = MS().bad;
	inline const ImVec4& kOk = MS().good;

	inline ImU32 Col(const ImVec4& a_c, float a_alpha = 1.0f) { return ImGui::GetColorU32(ImVec4(a_c.x, a_c.y, a_c.z, a_c.w * a_alpha)); }
}
