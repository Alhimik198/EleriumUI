#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"

namespace Elerium::UI
{
	// ------------------------------------------------------------------ trading as a deal (BG3-like)
	// Nothing moves until the deal is confirmed: picking a piece only puts it on the table (it leaves
	// its list while it is there); cancelling or leaving puts everything back. Prices are the vanilla
	// ones (perks, the merchant), the same as the instant trade uses.

	bool InventoryWindow::TradeDeal() const
	{
		return TransferMode() && InventoryModel::GetSingleton()->IsBarter() && Core::ConfigManager::GetSingleton()->Get().barterDealMode;
	}

	void InventoryWindow::ClearOffer()
	{
		offerBuy_.clear();
		offerSell_.clear();
		goldGive_ = goldAsk_ = 0;
		openDealWarn_ = false;
		dealWarn_.clear();
	}

	std::int32_t InventoryWindow::OfferAvail(const InvItem& a_item, Src a_src) const
	{
		if (a_src == Src::Container) {
			const auto it = offerBuy_.find(a_item.key);
			return a_item.count - (it != offerBuy_.end() ? it->second : 0);
		}
		const auto it = offerSell_.find(a_item.key);
		return InventoryModel::BagCount(a_item, false) - (it != offerSell_.end() ? it->second : 0);
	}

	void InventoryWindow::AddToOffer(const InvItem& a_item, Src a_src, std::int32_t a_count)
	{
		const std::int32_t n = std::min(a_count, OfferAvail(a_item, a_src));
		if (n <= 0) return;
		if (a_src == Src::Bag && (!a_item.tradable || a_item.quest)) {
			RE::PlaySound("UIMenuCancel");
			return;
		}
		(a_src == Src::Container ? offerBuy_ : offerSell_)[a_item.key] += n;
		RE::PlaySound("UIMenuPrevNext");
	}

	void InventoryWindow::ToggleJunk(const InvItem& a_item)
	{
		if (a_item.quest || !a_item.formId) return;
		if (!junk_.erase(a_item.formId)) junk_.insert(a_item.formId);
		RE::PlaySound("UIMenuPrevNext");
	}

	bool InventoryWindow::JunkSellable(const InvItem& a_item) const
	{
		// junk is marked per base item: only its plain copies go (a tempered, renamed or enchanted copy of
		// the same sword is not junk because the plain ones are)
		return IsJunk(a_item) && a_item.sig == 0 && a_item.tradable && !a_item.quest && !a_item.favorite && !a_item.worn && !a_item.wornLeft &&
		       !a_item.customEnchant && !InventoryModel::GetSingleton()->BarterBlock(a_item, 1, false);
	}

	int InventoryWindow::JunkToOffer()
	{
		int kinds = 0;
		for (const auto& it : InventoryModel::GetSingleton()->Get().items) {
			if (!JunkSellable(it)) continue;
			const std::int32_t n = OfferAvail(it, Src::Bag);
			if (n <= 0) continue;
			offerSell_[it.key] += n;
			++kinds;
		}
		RE::PlaySound(kinds ? "UIMenuPrevNext" : "UIMenuCancel");
		return kinds;
	}

	void InventoryWindow::HandleTradeInput(const InvItem& a_item, Src a_src)
	{
		const bool under = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup);
		if (under) HUD::ItemCapture::GetSingleton()->Prioritize(a_item.obj);
		const bool hovered = under && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		if (hovered) hoveredId_ = a_item.key;
		const bool gesture = SelectionClick(a_item, a_src);
		if (hovered && !wantsText_ && a_src == Src::Bag && ImGui::IsKeyPressed(ImGuiKey_J, false)) ToggleJunk(a_item);
		if (hovered && !wantsText_ && GroupSel() && InSel(a_item.key, a_src) && ImGui::IsKeyPressed(ImGuiKey_E, false)) {
			OfferGroup(a_src);
		} else if (hovered && ((!gesture && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) || (!wantsText_ && ImGui::IsKeyPressed(ImGuiKey_E, false)))) {
			const std::int32_t avail = OfferAvail(a_item, a_src);
			if (avail > 1) AskQuantity(a_item, a_src == Src::Container ? QtyMode::OfferBuy : QtyMode::OfferSell, avail);
			else AddToOffer(a_item, a_src, 1);
		}
		BeginDragSource(a_item, a_src);
		if (hovered && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) ItemTooltip(a_item, a_src);
	}

	void InventoryWindow::RenderTrade(float a_dt)
	{
		(void)a_dt;
		auto*        model = InventoryModel::GetSingleton();
		const auto&  snap = model->Get();
		const auto&  cont = model->Container();
		const auto&  sk = MS();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const auto   look = Core::ConfigManager::GetSingleton()->Get();
		const float  h = std::floor(disp.y * std::clamp(look.inventoryPanelHeight, 0.6f, 1.0f));
		const float  w = std::floor(std::min(disp.x * 0.94f, 1900.0f));
		const ImVec2 pos(std::floor((disp.x - w) * 0.5f), std::floor((disp.y - h) * 0.5f));
		panelPos_ = pos;
		panelSize_ = ImVec2(w, h);
		{
			auto* bg = ImGui::GetBackgroundDrawList();
			const int dimA = static_cast<int>(170 * std::clamp(look.inventoryWorldDimAround, 0.0f, 1.0f) / 0.67f);
			bg->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, std::clamp(dimA, 0, 255)));
			bg->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), SkinCol(sk.panelBg, std::clamp(look.inventoryPanelOpacity, 0.3f, 1.0f)), sk.panelRounding);
			bg->AddRect(pos, ImVec2(pos.x + w, pos.y + h), SkinCol(sk.frame, 0.85f), sk.panelRounding, 0, std::max(1.0f, sk.borderWidth * 1.2f));
		}
		ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
		                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
		if (!ImGui::Begin("##EleriumTrade", nullptr, kFlags)) {
			ImGui::End();
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor(2);
			return;
		}
		auto* dl = ImGui::GetWindowDrawList();
		const float fs = ImGui::GetFontSize();

		// what is on the table: the items (looked up again every frame - they may have gone) and the sums
		struct Line { const InvItem* it; std::int32_t n; };
		std::vector<Line> buys, sells;
		std::int64_t      buyV64 = 0, sellV64 = 0;  // summed wide: many dear lines must not wrap to a negative
		for (auto itr = offerBuy_.begin(); itr != offerBuy_.end();) {
			const InvItem* it = FindContainerItem(itr->first);
			const std::int32_t n = it ? std::min(itr->second, it->count) : 0;
			if (n <= 0) { itr = offerBuy_.erase(itr); continue; }
			itr->second = n;
			buys.push_back({ it, n });
			buyV64 += InventoryModel::BuyTotal(*it, n);
			++itr;
		}
		for (auto itr = offerSell_.begin(); itr != offerSell_.end();) {
			const InvItem* it = FindItem(itr->first);
			const std::int32_t n = it ? std::min(itr->second, InventoryModel::BagCount(*it, false)) : 0;
			if (n <= 0) { itr = offerSell_.erase(itr); continue; }
			itr->second = n;
			sells.push_back({ it, n });
			sellV64 += InventoryModel::SellTotal(*it, n);
			++itr;
		}
		constexpr std::int64_t kSumCap = 1'000'000'000;
		const std::int32_t     buyV = static_cast<std::int32_t>(std::min(buyV64, kSumCap));
		const std::int32_t     sellV = static_cast<std::int32_t>(std::min(sellV64, kSumCap));
		const std::int32_t myGold = snap.gold, theirGold = cont.merchantGold;
		goldGive_ = std::clamp(goldGive_, 0, myGold);
		goldAsk_ = std::clamp(goldAsk_, 0, theirGold);

		// header: the merchant, the mode
		{
			ImGui::PushFont(nullptr, fs * 1.25f);
			const char* title = tradeMode_ == 0 ? Tr("Trade", "Торговля") : Tr("Barter", "Бартер");
			const float tw = ImGui::CalcTextSize(title).x;
			ImGui::SetCursorPosX((w - tw) * 0.5f);
			ImGui::TextColored(sk.gold, "%s", title);
			ImGui::PopFont();
			const float bw = 110.0f * Big();
			ImGui::SetCursorPosX((w - bw * 2 - 6) * 0.5f);
			for (int m = 0; m < 2; ++m) {
				if (m) ImGui::SameLine(0, 6);
				const bool on = tradeMode_ == m;
				if (on) Theme::PushActiveButtonStyle();
				if (ImGui::Button(m == 0 ? Tr("Trade##tm", "Торговля##tm") : Tr("Barter##tm", "Бартер##tm"), ImVec2(bw, 0))) tradeMode_ = m;
				if (on) Theme::PopActiveButtonStyle();
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", m == 0 ? Tr("The gold balances itself: you pay or are paid the difference.", "Золото считается само: вы доплачиваете или вам доплачивают разницу.")
					                               : Tr("You set the gold on both sides; the merchant takes a deal worth at least what you ask.",
					                                    "Золото с обеих сторон задаёте вы; торговец согласен, если отданное не дешевле запрошенного."));
				}
			}
			ImGui::SameLine(w - 28.0f - 74.0f * Big());
			if (const bool l = Core::ConfigManager::GetSingleton()->Get().inventoryTradeList; ListToggle("##tradelist", l)) SetListView(2, !l);
			ImGui::SameLine(w - 28.0f - 34.0f * Big());
			if (ImGui::Button("✕##tradeclose", ImVec2(34.0f * Big(), 0))) InventoryMenu::RequestClose();
			// junk -> the deal table (on the left of the mode row)
			{
				int ready = 0;
				for (const auto& it : snap.items) {
					if (JunkSellable(it) && OfferAvail(it, Src::Bag) > 0) ++ready;
				}
				ImGui::SameLine(ImGui::GetStyle().WindowPadding.x);
				ImGui::BeginDisabled(ready == 0);
				if (ImGui::Button(std::format("{} ({})##junk", Tr("Junk to the deal", "Хлам в сделку"), ready).c_str())) JunkToOffer();
				ImGui::EndDisabled();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
					ImGui::SetTooltip("%s", Tr("Puts everything you marked as junk (J or the item's menu) on your side of the table.\nWorn, favourite, quest and player-enchanted items are left out, and what this merchant doesn't buy.",
					                           "Кладёт на ваш край стола всё, что вы пометили как хлам (J или меню предмета).\nНадетое, избранное, квестовое, зачарованное вами и то, что торговец не берёт, пропускается."));
				}
			}
		}
		ImGui::Spacing();

		const float footH = fs * 9.4f + 40.0f * Big();
		const float bodyH = ImGui::GetContentRegionAvail().y - footH;
		const float gap = 10.0f;
		const float inner = ImGui::GetContentRegionAvail().x;
		const float tableW = std::floor(std::clamp(inner * 0.13f, 150.0f, 260.0f));
		const float sideW = std::floor((inner - tableW * 2 - gap * 3) * 0.5f);
		const float cell = std::floor(std::clamp(cellSize_ * 0.85f, 48.0f, 76.0f));
		const float cg = 4.0f;

		auto grid = [&](const char* a_id, float a_w, auto&& a_items, Src a_src) {
			ImGui::PushStyleColor(ImGuiCol_ChildBg, sk.paneBg);
			ImGui::BeginChild(a_id, ImVec2(a_w, ImGui::GetContentRegionAvail().y), ImGuiChildFlags_Borders);
			if (Core::ConfigManager::GetSingleton()->Get().inventoryTradeList) {
				std::vector<const InvItem*> items;
				for (const InvItem* it : a_items) {
					if (it) items.push_back(it);
				}
				RenderItemList("##rows", items, a_src, [this, a_src](const InvItem& a_it) { return OfferAvail(a_it, a_src); });
				ImGui::EndChild();
				ImGui::PopStyleColor();
				return;
			}
			const float cw = ImGui::GetContentRegionAvail().x;
			const int   cols = std::max(1, static_cast<int>((cw + cg) / (cell + cg)));
			int         col = 0;
			for (const InvItem* it : a_items) {
				if (!it) continue;  // the bag in manual order keeps empty cells as nullptr
				const std::int32_t avail = OfferAvail(*it, a_src);
				if (avail <= 0) continue;
				if (col) ImGui::SameLine(0, cg);
				DrawCell(*it, cell, avail, a_src);
				col = (col + 1) % cols;
			}
			MarqueeUpdate(a_src);
			ImGui::EndChild();
			ImGui::PopStyleColor();
		};

		// a table column: what is on it, a drop target for one side
		auto table = [&](const char* a_id, const char* a_title, std::int32_t a_value, std::vector<Line>& a_lines, Src a_from, std::int32_t& a_gold, std::int32_t a_goldMax) {
			ImGui::BeginGroup();
			ImGui::TextColored(sk.gold, "%s", a_title);
			ImGui::TextColored(Theme::kMuted, "%d %s", a_value + (tradeMode_ == 1 ? a_gold : 0), Tr("septims", "септимов"));
			ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(sk.paneBg.x * 0.7f, sk.paneBg.y * 0.7f, sk.paneBg.z * 0.7f, std::max(0.6f, sk.paneBg.w)));
			const ImVec2 c0 = ImGui::GetCursorScreenPos();
			ImGui::BeginChild(a_id, ImVec2(tableW, ImGui::GetContentRegionAvail().y), ImGuiChildFlags_Borders);
			auto*       cdl = ImGui::GetWindowDrawList();
			const float tw = ImGui::GetContentRegionAvail().x;
			const float tc = std::floor(std::min(cell, (tw - cg) * 0.5f));
			const int   cols = std::max(1, static_cast<int>((tw + cg) / (tc + cg)));
			int         col = 0;
			for (const auto& l : a_lines) {
				if (col) ImGui::SameLine(0, cg);
				PushKeyId(l.it->key);
				const ImVec2 p0 = ImGui::GetCursorScreenPos();
				const ImVec2 p1(p0.x + tc, p0.y + tc);
				ImGui::InvisibleButton("##off", ImVec2(tc, tc), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
				const bool hov = ImGui::IsItemHovered();
				const ImVec4 topC = hov ? sk.cellTopHover : sk.cellTop;
				cdl->AddRectFilledMultiColor(p0, p1, SkinCol(topC), SkinCol(topC), SkinBottom(topC, sk.cellBottom), SkinBottom(topC, sk.cellBottom));
				cdl->AddRect(p0, p1, SkinCol(sk.gold, 0.8f), sk.cellRounding, 0, sk.borderWidth);
				DrawItemImage(cdl, *l.it, ImVec2(p0.x + 4, p0.y + 4), ImVec2(p1.x - 4, p1.y - 4), 1.0f, true);
				if (l.n > 1) {
					const std::string c = std::format("×{}", l.n);
					const ImVec2      ts = ImGui::CalcTextSize(c.c_str());
					TextShadowed(cdl, ImVec2(p1.x - ts.x - 4, p0.y + 3), SkinCol(MS().label, 0.9f), c.c_str());
				}
				if (hov) {
					const std::int32_t v = a_from == Src::Container ? InventoryModel::BuyTotal(*l.it, l.n) : InventoryModel::SellTotal(*l.it, l.n);
					ImGui::SetTooltip("%s  ×%d\n%s: %d\n%s", l.it->name.c_str(), l.n, Tr("Value", "Стоимость"), v,
						Tr("2xLMB / RMB: take it off the table", "2×ЛКМ / ПКМ: убрать со стола"));
					if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
						(a_from == Src::Container ? offerBuy_ : offerSell_).erase(l.it->key);
						RE::PlaySound("UIMenuPrevNext");
					}
				}
				ImGui::PopID();
				col = (col + 1) % cols;
			}
			if (a_lines.empty()) {
				ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + tw);
				ImGui::TextColored(Theme::kMuted, "%s", a_from == Src::Bag ? Tr("Double click or drag your things here.", "Двойной клик или перетащите сюда свои вещи.")
				                                                          : Tr("Double click or drag the merchant's goods here.", "Двойной клик или перетащите сюда товары торговца."));
				ImGui::PopTextWrapPos();
			}
			ImGui::EndChild();
			ImGui::PopStyleColor();
			// the whole column takes a drop from its side
			const ImRect rect(c0, ImVec2(c0.x + tableW, ImGui::GetItemRectMax().y));
			if (ImGui::BeginDragDropTargetCustom(rect, ImGui::GetID(a_id))) {
				if (const auto* pl = AcceptAnyDrag(); pl && static_cast<Src>(pl->src) == a_from && pl->group) {
					OfferGroup(a_from);
				} else if (pl && static_cast<Src>(pl->src) == a_from) {
					const InvItem* it = a_from == Src::Container ? FindContainerItem(pl->id) : FindItem(pl->id);
					if (it) {
						const std::int32_t avail = OfferAvail(*it, a_from);
						if (avail > 1) AskQuantity(*it, a_from == Src::Container ? QtyMode::OfferBuy : QtyMode::OfferSell, avail);
						else AddToOffer(*it, a_from, 1);
					}
				}
				ImGui::EndDragDropTarget();
			}
			(void)a_gold;
			(void)a_goldMax;
			ImGui::EndGroup();
		};

		ImGui::BeginChild("##tradebody", ImVec2(inner, bodyH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
		// the merchant's side, filtered by category as the bag is
		ImGui::BeginGroup();
		ImGui::TextColored(sk.title, "%s", cont.merchantName.empty() ? cont.name.c_str() : cont.merchantName.c_str());
		ImGui::SameLine();
		ImGui::TextColored(Theme::kMuted, "   %s %d", Tr("gold", "золото"), theirGold);
		{
			int counts[static_cast<int>(InvCategory::COUNT)]{};
			for (const auto& it : cont.items) {
				for (int c = 0; c < static_cast<int>(InvCategory::COUNT); ++c) {
					if (InventoryModel::Matches(it, static_cast<InvCategory>(c))) ++counts[c];
				}
			}
			if (counts[static_cast<int>(tradeCat_)] == 0) tradeCat_ = InvCategory::All;
			auto*       tdl = ImGui::GetWindowDrawList();
			const float th = 30.0f, tw = 34.0f;
			bool        firstTab = true;
			for (int c = 0; c < static_cast<int>(InvCategory::COUNT); ++c) {
				const auto cat = static_cast<InvCategory>(c);
				if (counts[c] == 0 && cat != InvCategory::All) continue;
				if (!firstTab) ImGui::SameLine(0, 4);
				firstTab = false;
				ImGui::PushID(500 + c);
				const ImVec2 p0 = ImGui::GetCursorScreenPos();
				const ImVec2 p1(p0.x + tw, p0.y + th);
				if (ImGui::InvisibleButton("##mtab", ImVec2(tw, th))) tradeCat_ = cat;
				const bool   act = cat == tradeCat_;
				const bool   hv = ImGui::IsItemHovered();
				const ImVec4 tc = act ? sk.tabTop : sk.tabIdleTop;
				tdl->AddRectFilledMultiColor(p0, p1, SkinCol(tc), SkinCol(tc), SkinBottom(tc, act ? sk.tabBottom : sk.tabIdleBottom), SkinBottom(tc, act ? sk.tabBottom : sk.tabIdleBottom));
				tdl->AddRect(p0, p1, Col(act ? sk.tabEdge : kFrame, act ? 0.95f : (hv ? 0.9f : 0.5f)), std::min(sk.slotRounding, 4.0f), 0, sk.borderWidth * (act ? 1.5f : 1.0f));
				const float is = th * 0.56f;
				const ImVec2 ic((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
				HUD::IconRenderer::GetSingleton()->DrawIcon(tdl, CategoryIcon(cat), ImVec2(ic.x - is * 0.5f, ic.y - is * 0.5f), ImVec2(ic.x + is * 0.5f, ic.y + is * 0.5f),
					Col(act ? sk.tabText : (hv ? sk.title : sk.tabIdleText)));
				if (hv) ImGui::SetTooltip("%s  (%d)", InventoryModel::CategoryName(cat), counts[c]);
				ImGui::PopID();
			}
		}
		std::vector<const InvItem*> goods;
		goods.reserve(cont.items.size());
		for (const auto& it : cont.items) {
			if (InventoryModel::Matches(it, tradeCat_)) goods.push_back(&it);
		}
		grid("##tradegoods", sideW, goods, Src::Container);
		ImGui::EndGroup();
		ImGui::SameLine(0, gap);
		table("##demand", Tr("You get", "Вы получаете"), buyV, buys, Src::Container, goldAsk_, theirGold);
		ImGui::SameLine(0, gap);
		table("##offer", Tr("You give", "Вы отдаёте"), sellV, sells, Src::Bag, goldGive_, myGold);
		ImGui::SameLine(0, gap);
		// the player's side: the bag by category
		ImGui::BeginGroup();
		ImGui::TextColored(sk.title, "%s", snap.playerName.empty() ? Tr("You", "Вы") : snap.playerName.c_str());
		ImGui::SameLine();
		ImGui::TextColored(Theme::kMuted, "   %s %d", Tr("gold", "золото"), myGold);
		ImGui::BeginChild("##tradebag", ImVec2(sideW, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
		RenderTabs(snap, Big() > 1.2f);  // large letters: the search over the categories, not on them
		grid("##tradebaggrid", sideW, view_, Src::Bag);
		ImGui::EndChild();
		ImGui::EndGroup();
		ImGui::EndChild();

		// the bottom: the gold, the balance, confirm / cancel
		ImGui::Separator();
		std::int32_t pay = 0, get = 0;
		const char*  block = nullptr;
		std::string  warn;
		if (tradeMode_ == 0) {
			const std::int32_t net = buyV - sellV;
			if (net > 0) {
				pay = net;
				if (myGold < pay) block = Tr("You don't have enough gold.", "Не хватает золота.");
			} else if (net < 0) {
				get = std::min(-net, theirGold);
				if (theirGold < -net) warn = std::format("{} {} {}. {} {} {}.", Tr("The merchant has only", "У торговца только"), theirGold, Tr("septims", "септимов"),
					Tr("You will lose", "Вы потеряете"), -net - theirGold, Tr("septims", "септимов"));
			}
			(void)net;
		} else {
			// barter: the player sets both sides' gold
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Your gold in the deal", "Ваше золото в сделке"));
			ImGui::SameLine();
			ImGui::SetNextItemWidth(130.0f * Big());
			ImGui::InputInt("##goldgive", &goldGive_, 10, 100);
			ImGui::SameLine(0, 24);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("The merchant's gold you ask", "Золото торговца, которое просите"));
			ImGui::SameLine();
			ImGui::SetNextItemWidth(130.0f * Big());
			ImGui::InputInt("##goldask", &goldAsk_, 10, 100);
			goldGive_ = std::clamp(goldGive_, 0, myGold);
			goldAsk_ = std::clamp(goldAsk_, 0, theirGold);
			ImGui::SameLine(0, 18);
			const std::int32_t mine = sellV + goldGive_, theirs = buyV + goldAsk_;
			if (ImGui::Button(Tr("Balance", "Уравнять"))) {
				// the gold that evens it out, on the side that is short
				if (mine < theirs) goldGive_ = std::min(myGold, goldGive_ + (theirs - mine));
				else if (mine > theirs) goldAsk_ = std::min(theirGold, goldAsk_ + (mine - theirs));
			}
			const std::int32_t m2 = sellV + goldGive_, t2 = buyV + goldAsk_;
			pay = goldGive_;
			get = goldAsk_;
			if (m2 < t2) {
				block = Tr("The merchant won't take less than what you ask for.", "Торговец не согласится отдать больше, чем получает.");
			} else if (m2 > t2) {
				warn = std::format("{} {} {}.", Tr("You give the merchant", "Вы подарите торговцу"), m2 - t2, Tr("septims' worth more than you get", "септимов сверх полученного"));
			}
		}
		// the terms of the deal, in the middle: what each side hands over, then who pays whom
		{
			const float boxW = std::min(w * 0.6f, 820.0f);
			const float x0 = (w - boxW) * 0.5f;
			const ImVec2 b0(pos.x + x0, ImGui::GetCursorScreenPos().y + 2);
			const float lineH = ImGui::GetFontSize() + 4;
			const ImVec2 b1(b0.x + boxW, b0.y + lineH * 3 + 10);
			dl->AddRectFilled(b0, b1, SkinCol(sk.paneBg), 4.0f);
			dl->AddRect(b0, b1, SkinCol(sk.frame, 0.6f), 4.0f);
			const float half = boxW * 0.5f;
			auto side = [&](float a_x, const char* a_who, std::int32_t a_items, std::int32_t a_value, std::int32_t a_gold) {
				dl->AddText(ImVec2(a_x, b0.y + 5), SkinCol(Theme::kMuted), a_who);
				dl->AddText(ImVec2(a_x, b0.y + 5 + lineH), SkinCol(sk.title),
					std::format("{} {} {} {}", a_items, Tr("item(s) worth", "предм. на"), a_value, Tr("septims", "септимов")).c_str());
				if (a_gold > 0) dl->AddText(ImVec2(a_x, b0.y + 5 + lineH * 2), SkinCol(sk.gold), std::format("+ {} {}", a_gold, Tr("septims of gold", "септимов золотом")).c_str());
			};
			std::int32_t nb = 0, ns = 0;
			for (const auto& l : buys) nb += l.n;
			for (const auto& l : sells) ns += l.n;
			const std::int32_t merchantGold = tradeMode_ == 0 ? get : goldAsk_;
			const std::int32_t playerGold = tradeMode_ == 0 ? pay : goldGive_;
			side(b0.x + 12, Tr("The merchant gives you", "Торговец отдаёт вам"), nb, buyV, merchantGold);
			side(b0.x + half + 12, Tr("You give the merchant", "Вы отдаёте торговцу"), ns, sellV, playerGold);
			dl->AddLine(ImVec2(b0.x + half, b0.y + 6), ImVec2(b0.x + half, b1.y - 6), SkinCol(sk.frame, 0.4f));
			ImGui::Dummy(ImVec2(0, b1.y - b0.y + 4));
			// the result line, big
			std::string res;
			ImVec4      rc = sk.gold;
			const std::int32_t mine = sellV + playerGold, theirs = buyV + merchantGold;
			if (buys.empty() && sells.empty() && playerGold == 0 && merchantGold == 0) {
				res = Tr("Put things on the table", "Положите вещи на стол");
				rc = Theme::kMuted;
			} else if (block) {
				res = tradeMode_ == 1 ? std::format("{} {}", Tr("The merchant wants more by", "Торговцу не хватает"), theirs - mine) : std::string(block);
				rc = Theme::kBad;
			} else if (tradeMode_ == 0) {
				res = pay > 0 ? std::format("{} {} {}", Tr("You pay", "Вы платите"), pay, Tr("septims", "септимов"))
				    : get > 0 ? std::format("{} {} {}", Tr("The merchant pays you", "Торговец платит вам"), get, Tr("septims", "септимов"))
				              : std::string(Tr("Even exchange", "Равный обмен"));
				if (!warn.empty()) rc = Theme::kAmber;
			} else {
				res = mine > theirs ? std::format("{} {}", Tr("You overpay by", "Ваша переплата"), mine - theirs) : std::string(Tr("Balanced", "Сделка сбалансирована"));
				rc = mine > theirs ? Theme::kAmber : sk.good;
			}
			ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.2f);
			const float rw = ImGui::CalcTextSize(res.c_str()).x;
			ImGui::SetCursorPosX((w - rw) * 0.5f);
			ImGui::TextColored(rc, "%s", res.c_str());
			ImGui::PopFont();
		}
		const bool empty = buys.empty() && sells.empty() && goldGive_ == 0 && goldAsk_ == 0;
		const float bw = std::min(170.0f * Big(), (w - 36.0f) * 0.5f);
		ImGui::SetCursorPosX(w - 28 - bw * 2 - 8);
		ImGui::BeginDisabled(empty || block != nullptr);
		Theme::PushActiveButtonStyle();
		bool confirm = ImGui::Button(Tr("Confirm the deal", "Подтвердить"), ImVec2(bw, 32.0f * Big()));
		Theme::PopActiveButtonStyle();
		ImGui::EndDisabled();
		if (block && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", block);
		ImGui::SameLine(0, 8);
		if (ImGui::Button(Tr("Cancel", "Отменить"), ImVec2(bw, 32.0f * Big()))) ClearOffer();

		auto run = [&]() {
			std::vector<InventoryModel::DealLine> b, s2;
			for (const auto& l : buys) b.push_back({ l.it->formId, l.it->sig, l.n, l.it->value, InventoryModel::BuyTotal(*l.it, l.n) });
			for (const auto& l : sells) s2.push_back({ l.it->formId, l.it->sig, l.n, l.it->value, InventoryModel::SellTotal(*l.it, l.n) });
			model->ExecuteDeal(std::move(b), std::move(s2), pay, get);
			ClearOffer();
		};
		if (confirm) {
			if (!warn.empty()) {
				dealWarn_ = warn;
				openDealWarn_ = true;
			} else {
				run();
			}
		}
		// the warning: accept or decline
		if (openDealWarn_) {
			ImGui::OpenPopup("##dealwarn");
			openDealWarn_ = false;
		}
		ImGui::SetNextWindowPos(ImVec2(pos.x + w * 0.5f, pos.y + h * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(sk.popupTop.x, sk.popupTop.y, sk.popupTop.z, 0.98f));
		if (ImGui::BeginPopupModal("##dealwarn", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
			ImGui::TextColored(Theme::kAmber, "%s", dealWarn_.c_str());
			ImGui::Spacing();
			Theme::PushActiveButtonStyle();
			if (ImGui::Button(Tr("Accept", "Принять"), ImVec2(140.0f * Big(), 30.0f * Big()))) {
				run();
				ImGui::CloseCurrentPopup();
			}
			Theme::PopActiveButtonStyle();
			ImGui::SameLine();
			if (ImGui::Button(Tr("Decline", "Отклонить"), ImVec2(140.0f * Big(), 30.0f * Big())) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
		ImGui::PopStyleColor();

		RenderPopups();
		wantsText_ = ImGui::GetIO().WantTextInput;
		popupOpen_ = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
	}
}
