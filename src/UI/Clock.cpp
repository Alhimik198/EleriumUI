#include "UI/Clock.h"
#include "Core/Config.h"
#include "UI/Localization.h"

namespace Elerium::UI::Clock
{
	bool Use12h()
	{
		const int f = Core::ConfigManager::GetSingleton()->Get().timeFormat;
		return f == 0 ? std::string_view(Tr("en", "ru")) == "en" : f == 2;
	}

	std::string Time(float a_hour, bool a_12h)
	{
		const int all = static_cast<int>(std::fmod(std::max(0.0f, a_hour), 24.0f) * 60.0f);
		const int h = all / 60, m = all % 60;
		if (a_12h) return std::format("{}:{:02} {}", h % 12 == 0 ? 12 : h % 12, m, h < 12 ? "AM" : "PM");
		return std::format("{:02}:{:02}", h, m);
	}

	std::string InDate(const std::string& a_line, float a_hour, bool a_12h)
	{
		const auto digit = [&](std::size_t i) { return i < a_line.size() && a_line[i] >= '0' && a_line[i] <= '9'; };
		for (std::size_t c = a_line.find(':'); c != std::string::npos; c = a_line.find(':', c + 1)) {
			if (c == 0 || !digit(c - 1) || !digit(c + 1) || !digit(c + 2) || digit(c + 3)) continue;
			std::size_t from = c - 1;
			if (from > 0 && digit(from - 1)) --from;
			// "AM" / "PM" in the game's language goes with the time: up to the comma, when it is as short as that
			std::size_t to = c + 3;
			const auto  comma = std::min(a_line.find(',', to), a_line.size());
			if (comma - to <= 14) to = comma;
			return a_line.substr(0, from) + Time(a_hour, a_12h) + a_line.substr(to);
		}
		return a_line;
	}
}
