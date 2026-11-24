#pragma once

#include "Game/CompassTracker.h"
#include "HUD/HudTypes.h"

namespace Elerium::HUD::CompassRenderer
{
	void DrawCompassStrip(
		ImDrawList*                  a_dl,
		const HudWidgetConfig&       a_w,
		ImVec2                       a_min,
		ImVec2                       a_max,
		float                        a_alpha,
		float                        a_headingDeg,
		std::string_view             a_location,
		const Game::CompassSnapshot& a_compass);
}
