#pragma once

// The time of day as Elerium's windows and the HUD write it: 14:05 or 2:05 PM ([General] time_format).

namespace Elerium::UI::Clock
{
	bool        Use12h();  // the setting; "auto": AM / PM while the interface is English
	std::string Time(float a_hour, bool a_12h);
	inline std::string Time(float a_hour) { return Time(a_hour, Use12h()); }
	// the game's own date line ("Tirdas, 2:05 PM, 3rd of Sun's Dusk, 4E 201") with its time written our way
	std::string InDate(const std::string& a_line, float a_hour, bool a_12h);
}
