#include "Game/SurvivalNeeds.h"
#include "UI/Localization.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game
{
	namespace
	{
		std::filesystem::path FilePath() { return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "survival_needs.json"; }

		// Survival Mode's globals and the effects that show each stage (read from ccQDRSSE001-SurvivalMode.esl)
		constexpr const char* kDefault = R"({
  "_help": "value / max / rate (per game hour) are global editor ids; stages: global ids or numbers, ascending; effects: plugin|0xLOCALID of the effects that show the stages",
  "needs": [
    {
      "name": "hunger",
      "value": "Survival_HungerNeedValue",
      "max": "Survival_HungerNeedMaxValue",
      "rate": "Survival_HungerNeedRate",
      "stages": [ "Survival_HungerStage1Value", "Survival_HungerStage2Value", "Survival_HungerStage3Value", "Survival_HungerStage4Value", "Survival_HungerStage5Value" ],
      "effects": [ "ccQDRSSE001-SurvivalMode.esl|0x845", "ccQDRSSE001-SurvivalMode.esl|0x95E", "ccQDRSSE001-SurvivalMode.esl|0x95D",
                   "ccQDRSSE001-SurvivalMode.esl|0x95C", "ccQDRSSE001-SurvivalMode.esl|0x95B" ]
    },
    {
      "name": "exhaustion",
      "value": "Survival_ExhaustionNeedValue",
      "max": "Survival_ExhaustionNeedMaxValue",
      "rate": "Survival_ExhaustionNeedRate",
      "stages": [],
      "effects": [ "ccQDRSSE001-SurvivalMode.esl|0x832", "ccQDRSSE001-SurvivalMode.esl|0x95A", "ccQDRSSE001-SurvivalMode.esl|0x959",
                   "ccQDRSSE001-SurvivalMode.esl|0x958", "ccQDRSSE001-SurvivalMode.esl|0x957" ]
    }
  ]
}
)";

		std::string Key(std::string_view a_plugin, RE::FormID a_local) { return FormUtils::ToLower(std::format("{}|0x{:X}", a_plugin, a_local)); }

		// "plugin|0x00ABC" -> "plugin|0xabc" (no leading zeros), so any spelling matches Key()
		std::string NormKey(std::string a_k)
		{
			a_k = FormUtils::ToLower(FormUtils::Trim(a_k));
			const auto bar = a_k.find('|');
			if (bar == std::string::npos) return a_k;
			std::string id = a_k.substr(bar + 1);
			if (id.starts_with("0x")) id = id.substr(2);
			unsigned long v = 0;
			try {
				v = std::stoul(id, nullptr, 16);
			} catch (...) {
				return a_k;
			}
			return std::format("{}|0x{:x}", a_k.substr(0, bar), v);
		}

		std::string Hours(float a_gameHours)
		{
			const float timescale = [] {
				const auto* cal = RE::Calendar::GetSingleton();
				return cal ? std::max(1.0f, cal->GetTimescale()) : 20.0f;
			}();
			const int   gm = static_cast<int>(std::round(a_gameHours * 60.0f));
			const float realMin = a_gameHours * 60.0f / timescale;
			std::string g = gm >= 60 ? std::format("{} {} {} {}", gm / 60, UI::Tr("h", "ч"), gm % 60, UI::Tr("min", "мин")) : std::format("{} {}", gm, UI::Tr("min", "мин"));
			return std::format("{} ({} ~{:.0f} {})", g, UI::Tr("real", "реально"), std::max(1.0f, realMin), UI::Tr("min", "мин"));
		}
	}

	SurvivalNeeds* SurvivalNeeds::GetSingleton()
	{
		static SurvivalNeeds instance;
		return &instance;
	}

	void SurvivalNeeds::Load()
	{
		loaded_ = true;
		std::error_code ec;
		std::string     text;
		if (std::filesystem::exists(FilePath(), ec)) {
			std::ifstream in(FilePath(), std::ios::binary);
			text.assign(std::istreambuf_iterator<char>(in), {});
		} else {
			text = kDefault;
			std::filesystem::create_directories(FilePath().parent_path(), ec);
			std::ofstream out(FilePath(), std::ios::binary | std::ios::trunc);
			out << kDefault;
		}
		try {
			const auto j = nlohmann::json::parse(text, nullptr, true, true);
			if (!j.contains("needs") || !j["needs"].is_array()) return;
			for (const auto& e : j["needs"]) {
				Need n;
				n.name = e.value("name", std::string{});
				n.valueId = e.value("value", std::string{});
				n.maxId = e.value("max", std::string{});
				n.rateId = e.value("rate", std::string{});
				if (e.contains("stages") && e["stages"].is_array()) {
					for (const auto& s : e["stages"]) {
						if (s.is_string()) n.stageIds.push_back(s.get<std::string>());
						else if (s.is_number()) n.stageIds.push_back(std::format("{}", s.get<float>()));
					}
				}
				if (e.contains("effects") && e["effects"].is_array()) {
					for (const auto& s : e["effects"]) {
						if (s.is_string()) n.effects.insert(NormKey(s.get<std::string>()));
					}
				}
				if (!n.valueId.empty() && !n.effects.empty()) needs_.push_back(std::move(n));
			}
			logger::info("[Survival] survival_needs.json: {} need(s).", needs_.size());
		} catch (const std::exception& e) {
			logger::warn("[Survival] survival_needs.json not read: {}", e.what());
		}
	}

	const SurvivalNeeds::Need* SurvivalNeeds::Find(std::string_view a_plugin, RE::FormID a_localId)
	{
		if (!loaded_) Load();
		if (needs_.empty() || a_plugin.empty()) return nullptr;
		const auto key = Key(a_plugin, a_localId);
		for (auto& n : needs_) {
			if (!n.effects.contains(key)) continue;
			if (!n.resolved) {
				n.resolved = true;
				auto glob = [](const std::string& a_id) { return a_id.empty() ? nullptr : RE::TESForm::LookupByEditorID<RE::TESGlobal>(a_id); };
				n.value = glob(n.valueId);
				n.max = glob(n.maxId);
				n.rate = glob(n.rateId);
				for (const auto& s : n.stageIds) {
					float v = 0.0f;
					const auto [p, err] = std::from_chars(s.data(), s.data() + s.size(), v);
					if (err == std::errc{} && p == s.data() + s.size()) n.stages.emplace_back(nullptr, v);
					else if (auto* g = glob(s)) n.stages.emplace_back(g, 0.0f);
				}
				if (!n.value) logger::warn("[Survival] need '{}': global '{}' not found.", n.name, n.valueId);
			}
			return n.value ? &n : nullptr;
		}
		return nullptr;
	}

	bool SurvivalNeeds::Tracks(std::string_view a_plugin, RE::FormID a_localId)
	{
		std::scoped_lock lk(mtx_);
		return Find(a_plugin, a_localId) != nullptr;
	}

	std::string SurvivalNeeds::TimerText(std::string_view a_plugin, RE::FormID a_localId, bool a_short)
	{
		std::scoped_lock lk(mtx_);
		const Need* n = Find(a_plugin, a_localId);
		if (!n) return {};
		const float value = n->value->value;
		const float rate = n->rate ? n->rate->value : 0.0f;
		const float max = n->max ? n->max->value : 0.0f;
		if (rate <= 0.0001f) return std::format("{:.0f}{}", value, max > 0 ? std::format(" / {:.0f}", max) : std::string{});
		// the next threshold above the value: a stage, or the maximum
		float next = -1.0f;
		for (const auto& [g, v] : n->stages) {
			const float t = g ? g->value : v;
			if (t > value) {
				next = t;
				break;
			}
		}
		auto shortH = [](float a_h) {
			const int m = static_cast<int>(std::round(a_h * 60.0f));
			return m >= 60 ? std::format("{}{}{:02}", m / 60, UI::Tr("h", "ч"), m % 60) : std::format("{}{}", m, UI::Tr("m", "м"));
		};
		if (next > 0.0f) return a_short ? shortH((next - value) / rate) : std::format("{} {}", UI::Tr("next stage in", "следующая стадия через"), Hours((next - value) / rate));
		if (max > value) return a_short ? shortH((max - value) / rate) : std::format("{} {}", UI::Tr("at its worst in", "до предела"), Hours((max - value) / rate));
		return UI::Tr("at its worst", "предел");
	}
}
