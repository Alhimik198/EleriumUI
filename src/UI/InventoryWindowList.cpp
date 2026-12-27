#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"

// The items as rows instead of cells (the bag, the container / loot, the trade window): easier to read through when
// there are many. A row is a cell laid flat: the same input (HandleItemInput: clicks, keys, drag, the tooltip, groups),
// so everything that works on a cell works on a row.
namespace Elerium::UI
{
	namespace
	{
		enum ListCol : int
		{
			kName,
			kType,
			kRating,
			kWeight,
			kValue,
			kRatio,
			kCols
		};

		float ShownValue(const InvItem& a_it)
		{
			return InventoryModel::GetSingleton()->IsBarter() ? static_cast<float>(a_it.price) : static_cast<float>(a_it.value);
		}

		float Ratio(const InvItem& a_it)
		{
			const float v = ShownValue(a_it);
			return a_it.weight > 0.01f ? v / a_it.weight : v * 100.0f;  // weightless: as good as it gets
		}

		// damage / armour against what would come off: + better, - worse, 0 nothing to compare
		float CompareDelta(const InvItem& a_it)
		{
			if (a_it.worn || a_it.wornLeft) return 0.0f;
			if (a_it.category != InvCategory::Weapons && a_it.category != InvCategory::Armor && a_it.category != InvCategory::Clothing) return 0.0f;
			const auto targets = InventoryModel::GetSingleton()->CompareTargets(a_it);
			float      was = 0.0f;
			bool       any = false;
			for (const auto* t : targets) {
				if (a_it.category == InvCategory::Weapons && t->category != InvCategory::Weapons) continue;
				was += t->rating;
				any = true;
				if (a_it.category == InvCategory::Weapons) break;
			}
			return any ? a_it.rating - was : 0.0f;
		}

		std::string Short(float a_v, int a_dec)
		{
			if (a_v >= 10000.0f) return std::format("{:.0f}k", a_v / 1000.0f);
			return a_dec > 0 && std::abs(a_v - std::round(a_v)) > 0.05f ? std::format("{:.1f}", a_v) : std::format("{:.0f}", a_v);
		}
	}

	namespace
	{
		// a column ends where the next shown one starts (the last: at the list's end)
		float ColEnd(const float* a_colX, const bool* a_on, int a_c)
		{
			for (int k = a_c + 1; k < kCols; ++k) {
				if (a_on[k]) return a_colX[k];
			}
			return a_colX[kCols];
		}
	}

	namespace
	{
		// a text cut to a width, with dots at the cut (whole UTF-8 characters)
		std::string FitText(const std::string& a_s, float a_w)
		{
			if (ImGui::CalcTextSize(a_s.c_str()).x <= a_w) return a_s;
			const float dots = ImGui::CalcTextSize("…").x;
			std::size_t lo = 0, hi = a_s.size();
			while (lo < hi) {
				const std::size_t mid = (lo + hi + 1) / 2;
				if (ImGui::CalcTextSize(a_s.c_str(), a_s.c_str() + mid).x + dots <= a_w) lo = mid;
				else hi = mid - 1;
			}
			while (lo > 0 && (static_cast<unsigned char>(a_s[lo]) & 0xC0) == 0x80) --lo;
			while (lo > 0 && a_s[lo - 1] == ' ') --lo;
			return a_s.substr(0, lo) + "…";
		}
	}

	bool InventoryWindow::ListToggle(const char* a_id, bool a_list)
	{
		const float  h = ImGui::GetFrameHeight();
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const bool   clicked = ImGui::Button(a_id, ImVec2(std::floor(34.0f * Big()), 0));
		const bool   hov = ImGui::IsItemHovered();
		auto*        dl = ImGui::GetWindowDrawList();
		const ImU32  c = Col(hov ? kGoldText : Theme::kText);
		const float  cx = p0.x + 17.0f, cy = p0.y + h * 0.5f, s = std::floor(h * 0.26f);
		if (a_list) {
			// what a click gives: the cells
			for (int i = 0; i < 2; ++i) {
				for (int j = 0; j < 2; ++j) {
					const float x = cx - s + i * (s + 1.0f), y = cy - s + j * (s + 1.0f);
					dl->AddRectFilled(ImVec2(x, y), ImVec2(x + s - 1.0f, y + s - 1.0f), c, 1.0f);
				}
			}
		} else {
			// what a click gives: the rows
			for (int i = -1; i <= 1; ++i) {
				const float y = cy + i * s * 0.8f;
				dl->AddRectFilled(ImVec2(cx - s, y - 1.0f), ImVec2(cx - s + 2.5f, y + 1.0f), c);
				dl->AddRectFilled(ImVec2(cx - s + 4.5f, y - 1.0f), ImVec2(cx + s, y + 1.0f), c);
			}
		}
		if (hov) ImGui::SetTooltip("%s", a_list ? Tr("Show as cells", "Показать ячейками") : Tr("Show as a list", "Показать списком"));
		return clicked;
	}

	void InventoryWindow::SetListView(int a_which, bool a_list)
	{
		Core::ConfigManager::GetSingleton()->Update([a_which, a_list](Core::PluginConfig& c) {
			(a_which == 0 ? c.inventoryBagList : a_which == 1 ? c.inventoryContainerList : a_which == 2 ? c.inventoryTradeList : c.inventoryMagicList) = a_list;
		});
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
		RE::PlaySound("UIMenuFocus");
	}

	void InventoryWindow::RenderItemList(const char* a_id, const std::vector<const InvItem*>& a_items, Src a_src, const std::function<std::int32_t(const InvItem&)>& a_count)
	{
		const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		const int   sortCol = std::clamp(cfg.inventoryListSort, -1, kCols - 1);
		const bool  desc = cfg.inventoryListSortDesc;
		const float fs = ImGui::GetFontSize();
		const float W = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
		const float rowH = std::round(std::max(28.0f, fs * 2.0f));
		const char* names[kCols] = { Tr("Name", "Название"), Tr("Type", "Тип"), Tr("Dmg / Arm", "Урон / Бр."), Tr("Weight", "Вес"), Tr("Value", "Цена"), Tr("Per weight", "За вес") };

		// the columns, as wide as what they hold (and their header); the name takes what they leave.
		// Damage / armour only when something here has it; too narrow: per weight, the type, damage go first.
		float colW[kCols]{};
		bool  anyRating = false;
		float typeW = 0.0f;
		for (const auto* it : a_items) {
			if (!it) continue;
			anyRating |= it->rating > 0.0f;
			typeW = std::max(typeW, ImGui::CalcTextSize(it->typeText.c_str()).x);
		}
		const float sortMark = ImGui::CalcTextSize(" ▼").x;
		for (int c = kType; c < kCols; ++c) colW[c] = ImGui::CalcTextSize(names[c]).x + sortMark + 12.0f;
		for (int c = kRating; c < kCols; ++c) colW[c] = std::max(colW[c], std::round(fs * 3.0f));
		colW[kType] = std::max(colW[kType], std::min(typeW, std::round(fs * 7.5f)) + 12.0f);
		bool on[kCols] = { true, true, anyRating, true, true, true };
		// the name wants its longest (with a count and marks), within reason; the columns give way to it
		float nameWant = 0.0f;
		for (const auto* it : a_items) {
			if (!it) continue;
			const auto n = a_count(*it);
			nameWant = std::max(nameWant, ImGui::CalcTextSize(it->name.c_str()).x + (n > 1 ? ImGui::CalcTextSize(std::format("×{}", n).c_str()).x + 6.0f : 0.0f));
		}
		const float minName = std::clamp(nameWant + fs * 2.5f, fs * 10.0f, fs * 26.0f);
		auto        rest = [&]() {
            float r = W - 4.0f - (rowH + 6.0f);
            for (int c = kType; c < kCols; ++c) r -= on[c] ? colW[c] : 0.0f;
            return r;
		};
		// per weight goes first; then the type narrows (cut off at its end) and only then goes; damage last
		if (rest() < minName) on[kRatio] = false;
		if (rest() < minName) {
			const float typeMin = ImGui::CalcTextSize(names[kType]).x + sortMark + 12.0f;
			colW[kType] = std::max(typeMin, colW[kType] - (minName - rest()));
		}
		if (rest() < minName * 0.95f) on[kType] = false;  // its icon tells it, and the tooltip
		if (rest() < minName * 0.7f) on[kRating] = false;
		float colX[kCols + 1]{};
		float x = W - 4.0f;
		for (int c = kCols - 1; c >= kType; --c) {
			if (!on[c]) continue;
			x -= colW[c];
			colX[c] = x;
		}
		colX[kName] = rowH + 6.0f;
		colX[kCols] = W - 4.0f;  // the end

		// --- the headers: a click sorts by the column (again: the other way), right click: back to the cells' order ---
		{
			auto*        dl = ImGui::GetWindowDrawList();
			const ImVec2 o = ImGui::GetCursorScreenPos();
			const float  hh = fs + 8.0f;
			ImGui::PushID(a_id);
			for (int c = 0; c < kCols; ++c) {
				if (!on[c]) continue;
				const float end = ColEnd(colX, on, c);
				const float x0 = o.x + colX[c], x1 = o.x + end;
				ImGui::SetCursorScreenPos(ImVec2(x0, o.y));
				ImGui::PushID(c);
				const bool clicked = ImGui::InvisibleButton("##h", ImVec2(std::max(8.0f, x1 - x0), hh));
				const bool hov = ImGui::IsItemHovered();
				const bool rclick = ImGui::IsItemClicked(ImGuiMouseButton_Right);
				ImGui::PopID();
				std::string lbl = names[c];
				if (sortCol == c) lbl += desc ? " ▼" : " ▲";
				const ImVec2 ts = ImGui::CalcTextSize(lbl.c_str());
				const float  tx = c >= kRating ? x1 - ts.x - 6.0f : x0 + 2.0f;
				dl->AddText(ImVec2(tx, o.y + 4.0f), Col(sortCol == c ? kGoldText : (hov ? MS().title : MS().label)), lbl.c_str());
				if (hov) ImGui::SetTooltip("%s", Tr("Click: sort by it (again: the other way)\nRight click: the order of the cells", "Клик: сортировать (ещё раз - в обратную сторону)\nПравый клик: порядок как в ячейках"));
				if (clicked || rclick) {
					const int  col = rclick ? -1 : c;
					const bool d = rclick ? desc : (sortCol == c ? !desc : c >= kRating);  // numbers: the most first; text: A to Z
					Core::ConfigManager::GetSingleton()->Update([col, d](Core::PluginConfig& a_c) {
						a_c.inventoryListSort = col;
						a_c.inventoryListSortDesc = d;
					});
					Core::ConfigManager::GetSingleton()->FlushIfDirty();
				}
			}
			ImGui::PopID();
			ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + hh));
			dl->AddLine(ImVec2(o.x, o.y + hh - 1.0f), ImVec2(o.x + W, o.y + hh - 1.0f), Col(kFrame, 0.6f));
		}

		// --- the order ---
		std::vector<const InvItem*> rows;
		rows.reserve(a_items.size());
		for (const auto* it : a_items) {
			if (it && a_count(*it) > 0) rows.push_back(it);
		}
		if (sortCol >= 0) {
			auto key = [sortCol](const InvItem& a) -> float {
				switch (sortCol) {
				case kRating: return a.rating;
				case kWeight: return a.weight;
				case kValue: return ShownValue(a);
				case kRatio: return Ratio(a);
				default: return 0.0f;
				}
			};
			std::ranges::stable_sort(rows, [&](const InvItem* a, const InvItem* b) {
				if (sortCol == kName || sortCol == kType) {
					const int r = sortCol == kName ? a->nameLower.compare(b->nameLower) : a->typeText.compare(b->typeText);
					if (r != 0) return desc ? r > 0 : r < 0;
					return a->nameLower < b->nameLower;
				}
				const float ka = key(*a), kb = key(*b);
				if (ka != kb) return desc ? ka > kb : ka < kb;
				return a->nameLower < b->nameLower;
			});
		}
		const auto si = static_cast<std::size_t>(a_src);
		listOrder_[si].clear();
		for (const auto* it : rows) listOrder_[si].push_back(it->key);
		listFrame_[si] = ImGui::GetFrameCount();

		// --- the rows, in a child of their own (the headers stay) ---
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
		ImGui::BeginChild(a_id, ImVec2(0, 0), ImGuiChildFlags_None);
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 1));
		ImGuiListClipper clipper;
		clipper.Begin(static_cast<int>(rows.size()), rowH + 1.0f);
		while (clipper.Step()) {
			for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
				DrawRow(*rows[r], W, rowH, a_count(*rows[r]), a_src, colX, on);
			}
		}
		ImGui::PopStyleVar();
		if (rows.empty()) ImGui::TextColored(Theme::kMuted, "  %s", Tr("Empty", "Пусто"));
		MarqueeUpdate(a_src);
		ImGui::EndChild();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
	}

	void InventoryWindow::DrawRow(const InvItem& a_item, float a_w, float a_h, std::int32_t a_count, Src a_src, const float* a_colX, const bool* a_colOn)
	{
		PushKeyId(a_item.key);
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const ImVec2 p1(p0.x + a_w, p0.y + a_h);
		ImGui::InvisibleButton("##row", ImVec2(a_w, a_h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hovered = ImGui::IsItemHovered();
		const bool inSel = InSel(a_item.key, a_src);
		const bool selected = inSel || (a_src == Src::Bag && sel_.empty() && selectedId_ == a_item.key);
		if (hovered) cellHovered_ = true;
		cellsNow_.push_back({ a_item.key, a_src, p0, p1 });
		drawnNow_[static_cast<std::size_t>(a_src)].push_back(a_item.key);
		auto*       dl = ImGui::GetWindowDrawList();
		const auto& sk = MS();
		const float fs = ImGui::GetFontSize();
		const float ty = p0.y + (a_h - fs) * 0.5f;

		// the row: the cell's look laid flat (quest gold / enchanted blue at the left edge)
		const ImVec4 topC = hovered ? sk.cellTopHover : sk.cellTop;
		dl->AddRectFilledMultiColor(p0, p1, SkinCol(topC, 0.55f), SkinCol(topC, 0.25f), SkinCol(topC, 0.25f), SkinCol(topC, 0.55f));
		if (a_item.quest || a_item.enchanted) dl->AddRectFilled(p0, ImVec2(p0.x + 3.0f, p1.y), Col(a_item.quest ? kQuest : kEnchanted, 0.9f));
		if (selected) dl->AddRect(p0, p1, Col(Theme::kAccent), 2.0f, 0, 1.5f);
		if (inSel && GroupSel()) dl->AddRectFilled(p0, p1, Col(Theme::kAccent, 0.14f), 2.0f);

		// the picture, the marks on it
		const ImVec2 i0(p0.x + 4.0f, p0.y + 2.0f), i1(p0.x + 2.0f + a_h, p1.y - 2.0f);
		DrawItemImage(dl, a_item, i0, i1, 1.0f, true);
		if (a_item.isNew && Core::ConfigManager::GetSingleton()->IsShowNewItemsFast()) {
			dl->AddCircleFilled(ImVec2(i0.x + 4, i1.y - 4), 3.0f, Col(Theme::kAccent, 0.55f + 0.45f * std::sin(pulse_ * 4.0f)));
		}
		if (a_item.bookRead >= 0) {
			const bool spellNew = !a_item.bookSpell.empty() && !a_item.spellKnown;
			const bool skillNew = a_item.bookSpell.empty() && !a_item.skillName.empty() && a_item.bookRead == 0;
			if (spellNew || skillNew) {
				dl->AddCircleFilled(ImVec2(i0.x + 4, i0.y + 4), 3.8f, IM_COL32(16, 15, 14, 220));
				dl->AddCircleFilled(ImVec2(i0.x + 4, i0.y + 4), 2.7f, Col(spellNew ? sk.effect : Theme::kGood));
			}
		}

		// the name: the worn mark, the name, the count, the small marks
		// The numbers of the columns, right-aligned: the name may run into the empty part of the cells next to it.
		const bool  barter = InventoryModel::GetSingleton()->IsBarter() && (a_src == Src::Container || a_src == Src::Bag);
		const bool  untradable = barter && a_src == Src::Bag && !a_item.tradable;
		std::string cell[kCols];
		if (a_item.rating > 0.0f) cell[kRating] = Short(a_item.rating, 0);
		cell[kWeight] = Short(a_item.weight, 1);
		cell[kValue] = untradable ? std::string("-") : Short(ShownValue(a_item), 0);
		cell[kRatio] = Short(Ratio(a_item), 1);
		float nameEnd = ColEnd(a_colX, a_colOn, kName);
		for (int c = kType; c < kCols; ++c) {
			if (!a_colOn[c]) continue;
			if (c == kType) break;  // text from its left edge
			nameEnd = ColEnd(a_colX, a_colOn, c) - 6.0f;
			if (cell[c].empty()) continue;
			nameEnd -= ImGui::CalcTextSize(cell[c].c_str()).x + 8.0f;
			break;
		}
		{
			float x = p0.x + a_colX[kName];
			dl->PushClipRect(ImVec2(x, p0.y), ImVec2(p0.x + nameEnd - 6.0f, p1.y), true);
			if ((a_item.worn || a_item.wornLeft) && a_src == Src::Bag) {
				const char*  tag = (a_item.wornLeft && !a_item.worn) ? "L" : (a_item.wornLeft && a_item.worn ? "LR" : "E");
				const ImVec2 ts = ImGui::CalcTextSize(tag);
				dl->AddRectFilled(ImVec2(x, ty - 1), ImVec2(x + ts.x + 6, ty + ts.y + 1), Col(kWorn, 0.9f), 3.0f);
				dl->AddText(ImVec2(x + 3, ty), IM_COL32(10, 20, 12, 255), tag);
				x += ts.x + 10.0f;
			}
			const ImVec4 nc = a_item.quest ? kQuest : a_item.enchanted ? kEnchanted : sk.title;
			// too long: the name is cut with dots, the count and the marks after it always stay
			const std::string cnt = a_count > 1 ? std::format("×{}", a_count) : std::string();
			float             tail = 0.0f;
			if (!cnt.empty()) tail += ImGui::CalcTextSize(cnt.c_str()).x + 6.0f;
			if (a_item.favorite) tail += ImGui::CalcTextSize("★").x + 4.0f;
			if (a_item.poisoned) tail += 11.0f;
			if (a_item.stolen) tail += 11.0f;
			if (a_src != Src::Slot && IsJunk(a_item)) tail += fs;
			if (a_src == Src::Container && a_item.pickChance >= 0) tail += fs * 3.0f;
			const std::string name = FitText(a_item.name, p0.x + nameEnd - 6.0f - x - (tail > 0.0f ? tail + 6.0f : 0.0f));
			dl->AddText(ImVec2(x, ty), Col(nc), name.c_str());
			x += ImGui::CalcTextSize(name.c_str()).x + 6.0f;
			if (!cnt.empty()) {
				dl->AddText(ImVec2(x, ty), Col(Theme::kMuted), cnt.c_str());
				x += ImGui::CalcTextSize(cnt.c_str()).x + 6.0f;
			}
			if (a_item.favorite) {
				dl->AddText(ImVec2(x, ty), Col(Theme::kWarn), "★");
				x += ImGui::CalcTextSize("★").x + 4.0f;
			}
			if (a_item.poisoned) {
				dl->AddCircleFilled(ImVec2(x + 4, ty + fs * 0.5f), 3.5f, Col(Theme::kGood));
				x += 11.0f;
			}
			if (a_item.stolen) {
				dl->AddCircleFilled(ImVec2(x + 4, ty + fs * 0.5f), 3.5f, Col(kStolen));
				x += 11.0f;
			}
			if (a_src != Src::Slot && IsJunk(a_item)) DrawJunkMark(dl, ImVec2(x + 1, ty + fs * 0.95f), fs * 0.8f);
			dl->PopClipRect();
		}
		if (a_colOn[kType]) {
			dl->PushClipRect(ImVec2(p0.x + a_colX[kType], p0.y), ImVec2(p0.x + ColEnd(a_colX, a_colOn, kType) - 6.0f, p1.y), true);
			dl->AddText(ImVec2(p0.x + a_colX[kType] + 2.0f, ty), Col(Theme::kMuted), a_item.typeText.c_str());
			dl->PopClipRect();
		}
		auto num = [&](int a_col, const std::string& a_txt, ImU32 a_c) {
			if (!a_colOn[a_col] || a_txt.empty()) return;
			const ImVec2 ts = ImGui::CalcTextSize(a_txt.c_str());
			dl->AddText(ImVec2(p0.x + ColEnd(a_colX, a_colOn, a_col) - ts.x - 6.0f, ty), a_c, a_txt.c_str());
		};
		if (a_item.rating > 0.0f) {
			const float d = CompareDelta(a_item);
			num(kRating, cell[kRating], Col(d > 0.5f ? Theme::kGood : d < -0.5f ? Theme::kBad : Theme::kText));
		}
		num(kWeight, cell[kWeight], Col(Theme::kText));
		// the value: in a trade the price (what this merchant asks / pays), struck out when they don't buy it
		if (untradable) {
			num(kValue, cell[kValue], Col(Theme::kMuted));
		} else {
			const bool blocked = barter && InventoryModel::GetSingleton()->BarterBlock(a_item, 1, a_src == Src::Container) != nullptr;
			num(kValue, cell[kValue], Col(blocked ? kStolen : kGoldText));
		}
		num(kRatio, cell[kRatio], Col(Theme::kMuted));
		if (a_src == Src::Container && a_item.pickChance >= 0) {
			// pickpocketing: the chance where the type would be, else after the name
			const std::string pc = std::format("{}%", a_item.pickChance);
			const ImVec4      c = a_item.pickChance >= 75 ? Theme::kGood : a_item.pickChance >= 40 ? Theme::kWarn : kStolen;
			const ImVec2      ts = ImGui::CalcTextSize(pc.c_str());
			dl->AddRectFilled(ImVec2(p0.x + nameEnd - ts.x - 12.0f, ty - 1), ImVec2(p0.x + nameEnd - 4.0f, ty + ts.y + 1), IM_COL32(0, 0, 0, 170), 3.0f);
			dl->AddText(ImVec2(p0.x + nameEnd - ts.x - 8.0f, ty), Col(c), pc.c_str());
		}
		if (a_item.chargePct >= 0.0f && a_item.category == InvCategory::Weapons) {
			const float w = (i1.x - i0.x) * std::clamp(a_item.chargePct / 100.0f, 0.0f, 1.0f);
			dl->AddRectFilled(ImVec2(i0.x, i1.y - 2), ImVec2(i1.x, i1.y), IM_COL32(0, 0, 0, 160));
			dl->AddRectFilled(ImVec2(i0.x, i1.y - 2), ImVec2(i0.x + w, i1.y), Col(kEnchanted));
		}

		HandleItemInput(a_item, a_src);
		ImGui::PopID();
	}
}
