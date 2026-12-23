#pragma once

#include "HUD/HudLayoutEngine.h"
#include "UI/Localization.h"

// What is on the screen, one line per thing: health, compass, stealth eye... Each is drawn by Elerium, by the
// game, or by nobody. Shared by Studio's table and the page in SKSE Menu Framework; kept in the HUD preset
// (the widgets' "enabled" and the vanillaHud flags), so it is one choice instead of two that can disagree.

namespace Elerium::UI
{
	struct ScreenElement
	{
		TrPair                         name;
		std::optional<HUD::WidgetKind> kind;  // null: Elerium draws nothing in its place, only show / hide
		bool HUD::VanillaHudFlags::*   flag;
	};

	enum class ScreenState : int
	{
		Elerium = 0,
		Game,    // for a thing without a widget: shown
		Hidden,
		Both     // drawn twice, one over the other: never chosen, only found
	};

	std::span<const ScreenElement> ScreenElements();
	ScreenState                    GetScreenState(const HUD::HudPreset& a_p, const ScreenElement& a_e);
	void                           SetScreenState(const ScreenElement& a_e, ScreenState a_s);
	// everything Elerium has a widget for: from Elerium, or from the game
	void                           SetAllScreenStates(ScreenState a_s);
}
