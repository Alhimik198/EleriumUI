#include "UI/InventoryLayout.h"
#include "Core/Config.h"
#include "UI/Localization.h"
#include "Utils/FormUtils.h"

namespace Elerium::UI
{
	namespace
	{
		constexpr const char* kKeys[] = { "stats", "doll", "bag", "side" };

		InvBlockRect RectFromJson(const nlohmann::json& a_j, const InvBlockRect& a_def)
		{
			InvBlockRect r = a_def;
			if (!a_j.is_object()) return r;
			auto num = [&](const char* a_k, float& a_v, float a_lo, float a_hi) {
				if (a_j.contains(a_k) && a_j[a_k].is_number()) a_v = std::clamp(a_j[a_k].get<float>(), a_lo, a_hi);
			};
			num("x", r.x, -0.5f, 1.0f);
			num("y", r.y, -0.5f, 1.0f);
			num("w", r.w, 0.04f, 1.0f);
			num("h", r.h, 0.04f, 1.0f);
			if (a_j.contains("visible") && a_j["visible"].is_boolean()) r.visible = a_j["visible"].get<bool>();
			return r;
		}
	}

	InventoryLayouts* InventoryLayouts::GetSingleton()
	{
		static InventoryLayouts instance;
		return &instance;
	}

	std::filesystem::path InventoryLayouts::Dir()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "InventoryLayouts";
	}

	const char* InventoryLayouts::BlockName(InvBlock a_b)
	{
		switch (a_b) {
		case InvBlock::Stats: return Tr("Panel", "Панель");
		case InvBlock::Doll: return Tr("Character", "Персонаж");
		case InvBlock::Bag: return Tr("Bag", "Сумка");
		case InvBlock::Side: return Tr("Second panel", "Вторая панель");
		default: return "";
		}
	}

	const char* InventoryLayouts::TabName(InvTab a_t)
	{
		switch (a_t) {
		case InvTab::Stats: return Tr("Character", "Персонаж");
		case InvTab::Magic: return Tr("Magic", "Магия");
		case InvTab::Effects: return Tr("Effects", "Эффекты");
		case InvTab::Loadouts: return Tr("Sets", "Комплекты");
		case InvTab::Loot: return Tr("Container", "Контейнер");
		case InvTab::Souls: return Tr("Soul Bestiary", "Бестиарий душ");
		default: return "";
		}
	}

	const char* InventoryLayouts::TabKey(InvTab a_t)
	{
		constexpr const char* k[] = { "stats", "magic", "effects", "loadouts", "loot", "souls" };
		const int i = static_cast<int>(a_t);
		return i >= 0 && i < static_cast<int>(InvTab::COUNT) ? k[i] : "";
	}

	std::vector<std::string> InventoryLayouts::List()
	{
		std::vector<std::string> out;
		std::error_code          ec;
		for (const auto& e : std::filesystem::directory_iterator(Dir(), ec)) {
			if (!e.is_regular_file(ec)) continue;
			const auto p = e.path();
			if (FormUtils::ToLower(FormUtils::PathToUtf8(p.extension())) != ".json") continue;
			out.push_back(FormUtils::PathToUtf8(p.stem()));
		}
		std::ranges::sort(out, [](const std::string& a, const std::string& b) { return FormUtils::ToLower(a) < FormUtils::ToLower(b); });
		return out;
	}

	bool InventoryLayouts::Read(std::string_view a_name, InvLayout& a_out) const
	{
		const std::string name = FormUtils::SanitizeFilename(a_name);
		if (name.empty()) return false;
		std::ifstream in(Dir() / (name + ".json"), std::ios::binary);
		if (!in) return false;
		const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		const auto        j = nlohmann::json::parse(raw, nullptr, false, true);
		if (!j.is_object()) {
			logger::warn("[InvLayout] InventoryLayouts/{}.json is not valid JSON.", name);
			return false;
		}
		InvLayout l;
		l.name = name;
		l.joined = j.value("joined", true);
		const bool legacyOwn = j.value("sidePane", std::string("stats")) == "own";
		l.sideOnDemand = j.value("sideOnDemand", true);
		if (j.contains("cell") && j["cell"].is_number()) l.cell = std::clamp(j["cell"].get<float>(), 0.0f, 160.0f);
		if (l.cell > 0.0f && l.cell < 36.0f) l.cell = 36.0f;
		if (j.contains("fontScale") && j["fontScale"].is_number()) l.font = std::clamp(j["fontScale"].get<float>(), 0.0f, 1.5f);
		if (l.font > 0.0f && l.font < 0.7f) l.font = 0.7f;
		if (j.contains("cells") && j["cells"].is_object()) {
			const auto& c = j["cells"];
			for (int i = 0; i < 3; ++i) {
				if (c.contains(kGridKeys[i]) && c[kGridKeys[i]].is_number()) l.grids[i] = std::clamp(c[kGridKeys[i]].get<float>(), 0.0f, 160.0f);
				if (l.grids[i] > 0.0f && l.grids[i] < 36.0f) l.grids[i] = 36.0f;
			}
			if (c.contains("doll") && c["doll"].is_number()) l.doll = std::clamp(c["doll"].get<float>(), 0.0f, 1.0f);
			if (l.doll > 0.0f && l.doll < 0.6f) l.doll = 0.6f;
		}
		// the sizes as the layout came; a file from before them: what it has now
		l.KeepSizesAsDefault();
		if (j.contains("defaultCells") && j["defaultCells"].is_object()) {
			const auto& d = j["defaultCells"];
			auto        num = [&](const char* a_k, float& a_v, float a_hi) {
				if (d.contains(a_k) && d[a_k].is_number()) a_v = std::clamp(d[a_k].get<float>(), 0.0f, a_hi);
			};
			num("bag", l.cellDef, 160.0f);
			for (int i = 0; i < 3; ++i) num(kGridKeys[i], l.gridsDef[i], 160.0f);
			num("doll", l.dollDef, 1.0f);
		}
		// defaults: the columns of the automatic window
		const InvBlockRect defs[] = { { 0.06f, 0.03f, 0.20f, 0.94f }, { 0.265f, 0.03f, 0.30f, 0.94f }, { 0.57f, 0.03f, 0.37f, 0.94f }, { 0.06f, 0.03f, 0.20f, 0.94f } };
		const auto&        blocks = j.contains("blocks") ? j["blocks"] : nlohmann::json{};
		for (int i = 0; i < static_cast<int>(InvBlock::COUNT); ++i) {
			l.blocks[i] = RectFromJson(blocks.is_object() && blocks.contains(kKeys[i]) ? blocks[kKeys[i]] : nlohmann::json{}, defs[i]);
		}
		// the tabs of the two panels; a layout from before them: the loot / magic pane over the stats, or a place of its own
		auto tabsOf = [&](const char* a_key, std::uint8_t& a_out) {
			if (!blocks.is_object() || !blocks.contains(a_key) || !blocks[a_key].is_object() || !blocks[a_key].contains("tabs")) return false;
			const auto& arr = blocks[a_key]["tabs"];
			if (!arr.is_array()) return false;
			a_out = 0;
			for (const auto& t : arr) {
				if (!t.is_string()) continue;
				for (int i = 0; i < static_cast<int>(InvTab::COUNT); ++i) {
					if (t.get<std::string>() == TabKey(static_cast<InvTab>(i))) a_out |= TabBit(static_cast<InvTab>(i));
				}
			}
			return true;
		};
		const bool t0 = tabsOf("stats", l.tabs[0]);
		const bool t1 = tabsOf("side", l.tabs[1]);
		if (!t0 && !t1) {
			if (legacyOwn) {
				l.tabs[0] = TabBit(InvTab::Stats) | TabBit(InvTab::Effects) | TabBit(InvTab::Loadouts);
				l.tabs[1] = TabBit(InvTab::Loot) | TabBit(InvTab::Magic);
			} else {
				l.tabs[0] = kAllTabs;
				l.tabs[1] = 0;
			}
		} else if (!t1) {
			l.tabs[1] = 0;
		} else if (!t0) {
			l.tabs[0] = static_cast<std::uint8_t>(kAllTabs & ~l.tabs[1]);  // only the second panel's tabs given: the panel has the rest
		}
		if (t0 || t1) {
			// a tab newer than the layout (the soul bestiary) goes to the first panel, unless the file hides it
			std::uint8_t hidden = 0;
			if (j.contains("hiddenTabs") && j["hiddenTabs"].is_array()) {
				for (const auto& t : j["hiddenTabs"]) {
					if (!t.is_string()) continue;
					for (int i = 0; i < static_cast<int>(InvTab::COUNT); ++i) {
						if (t.get<std::string>() == TabKey(static_cast<InvTab>(i))) hidden |= TabBit(static_cast<InvTab>(i));
					}
				}
			}
			if (!((l.tabs[0] | l.tabs[1] | hidden) & TabBit(InvTab::Souls))) l.tabs[0] |= TabBit(InvTab::Souls);
		}
		l.Normalize();
		// the character and the bag are the window: never hidden
		l.At(InvBlock::Doll).visible = l.At(InvBlock::Bag).visible = l.At(InvBlock::Side).visible = true;
		a_out = std::move(l);
		return true;
	}

	bool InventoryLayouts::Write(const InvLayout& a_l)
	{
		const std::string name = FormUtils::SanitizeFilename(a_l.name);
		if (name.empty()) return false;
		nlohmann::ordered_json j;
		j["version"] = 1;
		j["joined"] = a_l.joined;
		j["sidePane"] = a_l.SideUsed() ? "own" : "stats";  // for builds before the tabs
		j["sideOnDemand"] = a_l.sideOnDemand;
		if (a_l.cell > 0.0f) j["cell"] = std::round(a_l.cell);
		if (a_l.font > 0.0f) j["fontScale"] = std::round(a_l.font * 100.0f) / 100.0f;
		{
			auto cells = nlohmann::ordered_json::object();
			for (int i = 0; i < 3; ++i) {
				if (a_l.grids[i] > 0.0f) cells[kGridKeys[i]] = std::round(a_l.grids[i]);
			}
			if (a_l.doll > 0.0f) cells["doll"] = std::round(a_l.doll * 100.0f) / 100.0f;
			if (!cells.empty()) j["cells"] = std::move(cells);
			// what "default" puts back, once the sizes were changed by the wheel
			const bool moved = a_l.cell != a_l.cellDef || a_l.doll != a_l.dollDef || a_l.grids[0] != a_l.gridsDef[0] || a_l.grids[1] != a_l.gridsDef[1] ||
			                   a_l.grids[2] != a_l.gridsDef[2];
			if (moved) {
				auto d = nlohmann::ordered_json::object();
				d["bag"] = std::round(a_l.cellDef);
				for (int i = 0; i < 3; ++i) d[kGridKeys[i]] = std::round(a_l.gridsDef[i]);
				d["doll"] = std::round(a_l.dollDef * 100.0f) / 100.0f;
				j["defaultCells"] = std::move(d);
			}
		}
		auto& b = j["blocks"] = nlohmann::ordered_json::object();
		auto  r2 = [](float a_v) { return std::round(a_v * 10000.0f) / 10000.0f; };
		for (int i = 0; i < static_cast<int>(InvBlock::COUNT); ++i) {
			const auto& r = a_l.blocks[i];
			b[kKeys[i]] = { { "x", r2(r.x) }, { "y", r2(r.y) }, { "w", r2(r.w) }, { "h", r2(r.h) }, { "visible", r.visible } };
			if (i == static_cast<int>(InvBlock::Stats) || i == static_cast<int>(InvBlock::Side)) {
				const std::uint8_t m = a_l.tabs[i == static_cast<int>(InvBlock::Stats) ? 0 : 1];
				auto&              arr = b[kKeys[i]]["tabs"] = nlohmann::ordered_json::array();
				for (int t = 0; t < static_cast<int>(InvTab::COUNT); ++t) {
					if (m & TabBit(static_cast<InvTab>(t))) arr.push_back(TabKey(static_cast<InvTab>(t)));
				}
			}
		}
		{
			auto& hid = j["hiddenTabs"] = nlohmann::ordered_json::array();
			for (int t = 0; t < static_cast<int>(InvTab::COUNT); ++t) {
				if (!((a_l.tabs[0] | a_l.tabs[1]) & TabBit(static_cast<InvTab>(t)))) hid.push_back(TabKey(static_cast<InvTab>(t)));
			}
		}
		std::error_code ec;
		std::filesystem::create_directories(Dir(), ec);
		const bool ok = FormUtils::WriteTextFileAtomic(Dir() / (name + ".json"), j.dump(2));
		if (ok) {
			cached_ = a_l;
			cached_.name = name;
			cachedName_ = name;
			cachedOk_ = true;
		}
		logger::info("[InvLayout] InventoryLayouts/{}.json {}.", name, ok ? "written" : "NOT written");
		return ok;
	}

	std::string InventoryLayouts::FreeName(std::string_view a_base)
	{
		const auto names = List();
		auto       taken = [&](const std::string& n) {
			return std::ranges::any_of(names, [&](const std::string& x) { return FormUtils::ToLower(x) == FormUtils::ToLower(n); });
		};
		std::string base = FormUtils::SanitizeFilename(a_base);
		if (base.empty()) base = "Layout";
		if (!taken(base)) return base;
		for (int i = 2; i < 1000; ++i) {
			std::string n = std::format("{} {}", base, i);
			if (!taken(n)) return n;
		}
		return base;
	}

	const InvLayout* InventoryLayouts::Active()
	{
		const std::string want = Core::ConfigManager::GetSingleton()->Get().inventoryLayout;
		if (want.empty()) return nullptr;
		if (want != cachedName_) {
			cachedName_ = want;
			try {
				cachedOk_ = Read(want, cached_);
			} catch (const std::exception& e) {  // a value of the wrong type in a hand-edited file
				logger::warn("[InvLayout] InventoryLayouts/{}.json not read: {}", want, e.what());
				cachedOk_ = false;
			}
			if (!cachedOk_) logger::warn("[InvLayout] layout '{}' not found in InventoryLayouts/: the automatic window is used.", want);
		}
		return cachedOk_ ? &cached_ : nullptr;
	}

	float InventoryLayouts::GridSize(InvGrid a_g)
	{
		if (const auto* l = Active()) {
			const float v = a_g == InvGrid::Doll ? l->doll : l->grids[static_cast<int>(a_g)];
			if (v > 0.0f) return v;
		}
		const auto& c = Core::ConfigManager::GetSingleton()->Get();
		switch (a_g) {
		case InvGrid::Container: return c.inventoryContainerCell;
		case InvGrid::Magic: return c.inventoryMagicCell;
		case InvGrid::Quick: return c.inventoryQuickCell;
		default: return std::clamp(c.inventoryDollCell, 0.6f, 1.0f);
		}
	}

	void InventoryLayouts::SetGridSize(InvGrid a_g, float a_v)
	{
		if (const auto* l = Active()) {
			InvLayout copy = *l;
			(a_g == InvGrid::Doll ? copy.doll : copy.grids[static_cast<int>(a_g)]) = a_v;
			SetActiveCopy(copy);
			gridsDirty_ = true;
			return;
		}
		Core::ConfigManager::GetSingleton()->Update([a_g, a_v](Core::PluginConfig& c) {
			switch (a_g) {
			case InvGrid::Container: c.inventoryContainerCell = a_v; break;
			case InvGrid::Magic: c.inventoryMagicCell = a_v; break;
			case InvGrid::Quick: c.inventoryQuickCell = a_v; break;
			default: c.inventoryDollCell = a_v > 0.0f ? a_v : 1.0f; break;
			}
		});
	}

	void InventoryLayouts::ResetGrid(InvGrid a_g)
	{
		if (const auto* l = Active()) {
			SetGridSize(a_g, a_g == InvGrid::Doll ? l->dollDef : l->gridsDef[static_cast<int>(a_g)]);
			return;
		}
		SetGridSize(a_g, 0.0f);
	}

	void InventoryLayouts::FlushGrids()
	{
		if (gridsDirty_) {
			gridsDirty_ = false;
			if (const auto* l = Active()) Write(*l);
		}
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
	}

	void InventoryLayouts::SetActiveCopy(const InvLayout& a_l)
	{
		cached_ = a_l;
		cachedName_ = Core::ConfigManager::GetSingleton()->Get().inventoryLayout;
		cachedOk_ = true;
	}
}
