#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"

namespace Elerium::UI
{
	// Every bag cell (with an item or empty) takes a bag item dropped on it.
	void InventoryWindow::BagCellDropTarget(std::size_t a_cell)
	{
		const auto* drag = PeekAnyDrag();
		if (!drag || static_cast<Src>(drag->src) != Src::Bag || !search_.empty()) return;
		if (ImGui::BeginDragDropTarget()) {
			const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
			ImGui::GetWindowDrawList()->AddRect(mn, mx, Col(kCanDrop, 0.95f), 2.0f, 0, 2.0f);
			if (const auto* pl = AcceptAnyDrag(); pl && static_cast<Src>(pl->src) == Src::Bag) {
				if (pl->group) MoveGroupInOrder(pl->id, a_cell);
				else MoveInOrder(pl->id, a_cell);
			}
			ImGui::EndDragDropTarget();
		}
	}

	// ------------------------------------------------------------------ drawing helpers

	void InventoryWindow::DrawItemImage(ImDrawList* a_dl, const InvItem& a_item, ImVec2 a_min, ImVec2 a_max, float a_alpha, bool a_queue)
	{
		const bool cfg3d = Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast();
		if (cfg3d) {
			if (const auto* spr = HUD::ItemCapture::GetSingleton()->GetSprite(a_item.obj, a_queue); spr && spr->srv && spr->width > 0 && spr->height > 0) {
				const float bw = a_max.x - a_min.x, bh = a_max.y - a_min.y;
				const float s = std::min(bw / static_cast<float>(spr->width), bh / static_cast<float>(spr->height));
				const float w = spr->width * s, h = spr->height * s;
				const ImVec2 p0(a_min.x + (bw - w) * 0.5f, a_min.y + (bh - h) * 0.5f);
				a_dl->AddImage(spr->texId, p0, ImVec2(p0.x + w, p0.y + h), spr->uv0, spr->uv1, Col(ImVec4(1, 1, 1, 1), a_alpha));
				return;
			}
		}
		const ImVec4 tint = HUD::DefaultIconTint(a_item.icon);
		const float  pad = (a_max.x - a_min.x) * 0.16f;
		HUD::IconRenderer::GetSingleton()->DrawIcon(a_dl, a_item.icon, ImVec2(a_min.x + pad, a_min.y + pad),
			ImVec2(a_max.x - pad, a_max.y - pad), Col(tint, a_alpha), a_alpha);
	}

	void InventoryWindow::BeginDragSource(const InvItem& a_item, Src a_src, EquipSlotKind a_slot)
	{
		if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
			const bool        group = a_src != Src::Slot && GroupSel() && InSel(a_item.key, a_src);
			const DragPayload pl{ a_item.key, a_slot, static_cast<std::uint8_t>(a_src), static_cast<std::uint8_t>(group ? 1 : 0) };
			ImGui::SetDragDropPayload(kDragPayload, &pl, sizeof(pl));
			const ImVec2 p = ImGui::GetCursorScreenPos();
			if (group) {
				// a little stack of what goes, and how many
				const auto items = SelItems();
				const int  show = std::min<int>(3, static_cast<int>(items.size()));
				ImGui::Dummy(ImVec2(56 + 8.0f * (show - 1), 56 + 8.0f * (show - 1)));
				auto* dl = ImGui::GetWindowDrawList();
				for (int i = show - 1; i >= 0; --i) {
					const ImVec2 q(p.x + 8.0f * i, p.y + 8.0f * i);
					dl->AddRectFilled(q, ImVec2(q.x + 56, q.y + 56), SkinDark(20, 18, 16, 230), 3.0f);
					dl->AddRect(q, ImVec2(q.x + 56, q.y + 56), Col(Theme::kAccent, 0.8f), 3.0f);
					DrawItemImage(dl, *items[static_cast<std::size_t>(i)], q, ImVec2(q.x + 56, q.y + 56), 1.0f, false);
				}
				ImGui::SameLine();
				ImGui::Text("%s%d", Tr("Items: ", "Предметов: "), static_cast<int>(items.size()));
			} else {
				ImGui::Dummy(ImVec2(56, 56));
				DrawItemImage(ImGui::GetWindowDrawList(), a_item, p, ImVec2(p.x + 56, p.y + 56), 1.0f, false);
				ImGui::SameLine();
				ImGui::TextUnformatted(a_item.name.c_str());
			}
			ImGui::EndDragDropSource();
		}
	}

	// ------------------------------------------------------------------ group selection

	bool InventoryWindow::InSel(Game::ItemKey a_key, Src a_src) const
	{
		return selSrc_ == a_src && std::ranges::find(sel_, a_key) != sel_.end();
	}

	std::vector<Game::ItemKey> InventoryWindow::PanelOrder(Src a_src) const
	{
		std::vector<Game::ItemKey> out;
		// shown as rows (this frame or the last): their order
		if (const auto si = static_cast<std::size_t>(a_src); si < listFrame_.size() && listFrame_[si] >= ImGui::GetFrameCount() - 1) return listOrder_[si];
		if (a_src == Src::Bag) {
			for (const auto* it : view_) {
				if (it) out.push_back(it->key);
			}
		} else if (TradeDeal()) {
			out = drawnPrev_[static_cast<std::size_t>(Src::Container)];  // the merchant's side, filtered as drawn
		} else {
			for (const auto& it : InventoryModel::GetSingleton()->Container().items) out.push_back(it.key);
		}
		return out;
	}

	std::vector<const InvItem*> InventoryWindow::SelItems() const
	{
		std::vector<const InvItem*> out;
		for (const auto k : sel_) {
			if (const auto* it = selSrc_ == Src::Container ? FindContainerItem(k) : FindItem(k)) out.push_back(it);
		}
		return out;
	}

	bool InventoryWindow::SelectionClick(const InvItem& a_item, Src a_src)
	{
		if (!ImGui::IsItemClicked(ImGuiMouseButton_Left)) return false;
		const auto& io = ImGui::GetIO();
		if (selSrc_ != a_src) {
			sel_.clear();
			selAnchor_ = 0;
			selSrc_ = a_src;
		}
		selPending_ = 0;
		if (io.KeyCtrl) {
			if (const auto f = std::ranges::find(sel_, a_item.key); f != sel_.end()) sel_.erase(f);
			else sel_.push_back(a_item.key);
			selAnchor_ = a_item.key;
			RE::PlaySound("UIMenuFocus");
			return true;
		}
		if (io.KeyShift && selAnchor_ != 0) {
			const auto order = PanelOrder(a_src);
			const auto ia = std::ranges::find(order, selAnchor_);
			const auto ib = std::ranges::find(order, a_item.key);
			if (ia != order.end() && ib != order.end()) {
				const auto lo = std::min(ia, ib), hi = std::max(ia, ib);
				sel_.assign(lo, hi + 1);  // the anchor stays: Shift again from the same start
				RE::PlaySound("UIMenuFocus");
				return true;
			}
		}
		if (GroupSel() && InSel(a_item.key, a_src)) {
			selPending_ = a_item.key;  // dragged: the group goes; released in place: only this one
			return false;
		}
		sel_.assign(1, a_item.key);
		selAnchor_ = a_item.key;
		return false;
	}

	void InventoryWindow::BeginSelectionFrame()
	{
		const auto& io = ImGui::GetIO();
		drawnPrev_ = std::move(drawnNow_);
		for (auto& v : drawnNow_) v.clear();
		cellsNow_.clear();
		cellHovered_ = false;
		if (clearSelReq_.exchange(false, std::memory_order_acq_rel)) {
			sel_.clear();
			selPending_ = selAnchor_ = 0;
		}
		if (selPending_ != 0 && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
			if (io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < 16.0f) {
				sel_.assign(1, selPending_);
				selAnchor_ = selPending_;
			}
			selPending_ = 0;
		}
		// another tab or search: what was picked may not be on screen any more
		if (category_ != selCat_ || search_ != selSearch_) {
			if (selSrc_ == Src::Bag) sel_.clear();
			selCat_ = category_;
			selSearch_ = search_;
		}
		// gone from the bag / the container (taken, sold, used)
		const auto rev = InventoryModel::GetSingleton()->Get().revision;
		if (rev != selRev_ && !sel_.empty()) {
			std::erase_if(sel_, [this](Game::ItemKey k) { return !(selSrc_ == Src::Container ? FindContainerItem(k) : FindItem(k)); });
		}
		selRev_ = rev;
		groupSelected_.store(sel_.size() > 1, std::memory_order_release);
	}

	void InventoryWindow::SelectAllIn(Src a_src)
	{
		sel_ = PanelOrder(a_src);
		selSrc_ = a_src;
		selAnchor_ = sel_.empty() ? 0 : sel_.front();
		selPending_ = 0;
		RE::PlaySound("UIMenuFocus");
	}

	void InventoryWindow::MarqueeUpdate(Src a_src)
	{
		auto*       win = ImGui::GetCurrentWindow();
		const auto& io = ImGui::GetIO();
		const ImVec2 wp = ImGui::GetWindowPos();
		const ImVec2 scroll(ImGui::GetScrollX(), ImGui::GetScrollY());
		const bool  noPopup = !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

		// Ctrl+A over the panel: all of it
		if (!wantsText_ && noPopup && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
			SelectAllIn(a_src);
		}
		if (!marquee_) {
			// a press on empty space of the grid (not on an item, not on the scrollbar) starts a frame
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && noPopup && !cellHovered_ && !ImGui::GetDragDropPayload() &&
			    ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && win->InnerRect.Contains(io.MousePos)) {
				marquee_ = true;
				marqueeSrc_ = a_src;
				marqueeWin_ = win->ID;
				marqueeStart_ = ImVec2(io.MousePos.x - wp.x + scroll.x, io.MousePos.y - wp.y + scroll.y);
				if (selSrc_ != a_src || !io.KeyCtrl) sel_.clear();  // Ctrl: add to what is picked
				selSrc_ = a_src;
				selPending_ = 0;
				marqueeBase_ = sel_;
			}
			return;
		}
		if (marqueeWin_ != win->ID) return;
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::GetDragDropPayload()) {
			marquee_ = false;
			return;
		}
		// at the edge the grid scrolls on
		const ImVec2 ws = ImGui::GetWindowSize();
		if (io.MousePos.y > wp.y + ws.y - 14.0f) ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), ImGui::GetScrollY() + 10.0f));
		else if (io.MousePos.y < wp.y + 14.0f) ImGui::SetScrollY(std::max(0.0f, ImGui::GetScrollY() - 10.0f));

		const ImVec2 a(marqueeStart_.x + wp.x - scroll.x, marqueeStart_.y + wp.y - scroll.y);
		const ImVec2 b = io.MousePos;
		const ImVec2 mn(std::min(a.x, b.x), std::min(a.y, b.y)), mx(std::max(a.x, b.x), std::max(a.y, b.y));
		if (mx.x - mn.x < 4.0f && mx.y - mn.y < 4.0f) return;  // a click on empty space: the selection just cleared
		auto* dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(mn, mx, Col(Theme::kAccent, 0.12f), 2.0f);
		dl->AddRect(mn, mx, Col(Theme::kAccent, 0.85f), 2.0f, 0, 1.5f);
		sel_ = marqueeBase_;
		for (const auto& c : cellsNow_) {
			if (c.src != a_src || c.max.x < mn.x || c.min.x > mx.x || c.max.y < mn.y || c.min.y > mx.y) continue;
			if (std::ranges::find(sel_, c.key) == sel_.end()) sel_.push_back(c.key);
		}
		selAnchor_ = sel_.empty() ? 0 : sel_.front();
	}

	void InventoryWindow::StoreGroup()
	{
		auto* model = InventoryModel::GetSingleton();
		if (model->IsPickpocket() || selSrc_ != Src::Bag) {  // planting is a roll per piece: one at a time
			RE::PlaySound("UIMenuCancel");
			return;
		}
		for (const auto* it : SelItems()) {
			const std::int32_t n = InventoryModel::BagCount(*it, false);
			if (it->quest || n <= 0) continue;
			if (model->IsBarter() && model->BarterBlock(*it, n, false)) continue;  // not bought here: it stays, quietly
			model->StoreInContainer(*it, n);
		}
		sel_.clear();
		RE::PlaySound("UIMenuFocus");
	}

	void InventoryWindow::TakeGroup()
	{
		auto* model = InventoryModel::GetSingleton();
		if (model->IsPickpocket() || selSrc_ != Src::Container) {  // stealing is a roll per piece: one at a time
			RE::PlaySound("UIMenuCancel");
			return;
		}
		for (const auto* it : SelItems()) {
			if (it->count <= 0) continue;
			if (model->IsBarter() && model->BarterBlock(*it, it->count, true)) continue;
			model->TakeFromContainer(*it, it->count);
		}
		sel_.clear();
		RE::PlaySound("UIMenuFocus");
	}

	void InventoryWindow::OfferGroup(Src a_src)
	{
		if (selSrc_ != a_src) return;
		for (const auto* it : SelItems()) AddToOffer(*it, a_src, OfferAvail(*it, a_src));
		sel_.clear();
	}

	void InventoryWindow::DropGroup()
	{
		if (selSrc_ != Src::Bag) return;
		auto* model = InventoryModel::GetSingleton();
		for (const auto* it : SelItems()) {
			const std::int32_t n = InventoryModel::BagCount(*it, false);
			if (!it->quest && n > 0) model->Drop(*it, n);
		}
		sel_.clear();
		RE::PlaySound("ITMGenericDown");
	}

	// The group lands with the item under the cursor on a_cell, every other one where it stood
	// relative to it. A piece that would leave the grid or land on an item outside the group: nothing moves.
	bool InventoryWindow::MoveGroupInOrder(Game::ItemKey a_lead, std::size_t a_cell)
	{
		if (!search_.empty() || selSrc_ != Src::Bag) return false;
		const int cols = std::max(1, bagCols_);
		std::vector<std::pair<const InvItem*, int>> from;  // item, its cell now
		int lead = -1;
		for (std::size_t i = 0; i < view_.size(); ++i) {
			const auto* it = view_[i];
			if (!it || !InSel(it->key, Src::Bag)) continue;
			from.emplace_back(it, static_cast<int>(i));
			if (it->key == a_lead) lead = static_cast<int>(i);
		}
		if (lead < 0 || from.empty()) return false;
		const int dr = static_cast<int>(a_cell) / cols - lead / cols;
		const int dc = static_cast<int>(a_cell) % cols - lead % cols;
		if (dr == 0 && dc == 0) return false;
		std::vector<std::pair<const InvItem*, int>> to;
		for (const auto& [it, idx] : from) {
			const int r = idx / cols + dr, c = idx % cols + dc;
			const int t = r * cols + c;
			const bool blocked = r < 0 || c < 0 || c >= cols || t > 4095 ||
			                     (t < static_cast<int>(view_.size()) && view_[static_cast<std::size_t>(t)] && !InSel(view_[static_cast<std::size_t>(t)]->key, Src::Bag));
			if (blocked) {
				RE::PlaySound("UIMenuCancel");
				return false;
			}
			to.emplace_back(it, t);
		}
		auto& pos = bagPos_[TabKey()];
		for (const auto& [it, t] : to) pos[OrderKey(*it)] = t;
		viewRev_ = 0;  // rebuild
		RE::PlaySound("UIMenuFocus");
		return true;
	}

	void InventoryWindow::AskDrop(const InvItem& a_item)
	{
		if (a_item.quest) return;
		// what is in the bag (worn copies and those a profile holds stay)
		const std::int32_t inBag = InventoryModel::BagCount(a_item, false);
		if (inBag <= 0) {
			// a piece dragged out of its slot: the worn one goes
			if ((a_item.worn || a_item.wornLeft) && a_item.count - a_item.reserved > 0) {
				InventoryModel::GetSingleton()->Drop(a_item, 1);
				RE::PlaySound("ITMGenericDown");
			}
			return;
		}
		if (inBag == 1) {
			InventoryModel::GetSingleton()->Drop(a_item, 1);
			RE::PlaySound("ITMGenericDown");
			return;
		}
		AskQuantity(a_item, QtyMode::Drop, inBag);
	}

	void InventoryWindow::AskQuantity(const InvItem& a_item, QtyMode a_mode, std::int32_t a_max)
	{
		dropId_ = a_item.key;
		dropMax_ = std::max(1, a_max);
		dropCount_ = dropMax_;
		qtyMode_ = a_mode;
		openDrop_ = true;
		qtyArmed_ = false;
	}

	void InventoryWindow::Store(const InvItem& a_item, bool a_ask)
	{
		if (a_item.quest) {
			RE::PlaySound("UIMenuCancel");
			return;
		}
		// what is in the bag; with none there, the worn copies (as the vanilla menu stores / sells what is
		// worn). Never what another outfit / weapon profile holds back: that would empty the profile.
		const std::int32_t bag = InventoryModel::BagCount(a_item, false);
		const std::int32_t n = bag > 0 ? bag : InventoryModel::BagCount(a_item, true);
		if (n <= 0) {
			RE::PlaySound("UIMenuCancel");
			return;
		}
		if (a_ask && n > 1) AskQuantity(a_item, QtyMode::Store, n);
		else InventoryModel::GetSingleton()->StoreInContainer(a_item, n);
	}

	void InventoryWindow::Take(const InvItem& a_item, bool a_ask)
	{
		if (a_ask && a_item.count > 1) AskQuantity(a_item, QtyMode::Take, a_item.count);
		else InventoryModel::GetSingleton()->TakeFromContainer(a_item, a_item.count);
	}

	void InventoryWindow::HandleItemInput(const InvItem& a_item, Src a_src)
	{
		if (TradeDeal() && a_src != Src::Slot) {
			HandleTradeInput(a_item, a_src);
			return;
		}
		auto* model = InventoryModel::GetSingleton();
		const bool under = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup);
		if (under) HUD::ItemCapture::GetSingleton()->Prioritize(a_item.obj);
		// clicks and keys don't go through an open popup to the cell under it
		const bool hovered = under && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		const bool gesture = a_src != Src::Slot && SelectionClick(a_item, a_src);
		const bool inGroup = GroupSel() && InSel(a_item.key, a_src);
		if (a_src == Src::Container) {
			// container cell: take on double-click / E, Shift asks how many; E over a selected group takes it all
			if (hovered && !wantsText_ && inGroup && ImGui::IsKeyPressed(ImGuiKey_E, false)) {
				TakeGroup();
			} else if (hovered && !gesture && (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || (!wantsText_ && ImGui::IsKeyPressed(ImGuiKey_E, false)))) {
				Take(a_item, ImGui::GetIO().KeyShift);
			}
			BeginDragSource(a_item, Src::Container);
			if (hovered && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) ItemTooltip(a_item, Src::Container);
			return;
		}
		if (hovered) hoveredId_ = a_item.key;
		if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) selectedId_ = a_item.key;
		if (hovered && !gesture && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
			if (TransferMode() && ImGui::GetIO().KeyAlt) Store(a_item, false);
			else model->Use(a_item, false);
		}
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
			ctxId_ = a_item.key;
			ctxCell_ = -1;
			selectedId_ = a_item.key;
			openCtx_ = true;
		}
		if (hovered && !wantsText_) {
			if (ImGui::IsKeyPressed(ImGuiKey_E, false)) model->Use(a_item, false);
			if (ImGui::IsKeyPressed(ImGuiKey_Q, false) && a_item.category == InvCategory::Weapons) model->Use(a_item, true);
			if (ImGui::IsKeyPressed(ImGuiKey_R, false)) AskDrop(a_item);
			if (ImGui::IsKeyPressed(ImGuiKey_F, false)) model->ToggleFavorite(a_item);
			if (ImGui::IsKeyPressed(ImGuiKey_J, false)) ToggleJunk(a_item);
			if (TransferMode() && ImGui::IsKeyPressed(ImGuiKey_T, false)) {
				if (inGroup) StoreGroup();
				else Store(a_item, ImGui::GetIO().KeyShift);
			}
		}
		BeginDragSource(a_item, Src::Bag);
		if (hovered && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
			ItemTooltip(a_item);
		}
	}

	void InventoryWindow::ItemTooltip(const InvItem& a_item, Src a_src)
	{
		if (CellBadgeShown()) return;  // Ctrl + the wheel: the cells' badge is there
		const auto* cmp = InventoryModel::GetSingleton()->CompareTarget(a_item);
		ImGui::SetNextWindowSizeConstraints(ImVec2(280, 0), ImVec2(420, FLT_MAX));
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(400.0f);
		ImGui::TextColored(a_item.enchanted || a_item.quest ? RarityColor(a_item) : MS().title, "%s", a_item.name.c_str());
		ImGui::TextColored(Theme::kMuted, "%s%s%s", a_item.typeText.c_str(),
			a_item.worn || a_item.wornLeft ? Tr("  |  equipped", "  |  надето") : "",
			a_item.favorite ? "  |  ★" : "");
		if (a_item.category == InvCategory::Weapons && !a_item.skillName.empty()) {
			ImGui::TextColored(Theme::kMuted, "%s: %s", Tr("Skill", "Навык"), a_item.skillName.c_str());
		}
		ImGui::Separator();

		const auto targets = InventoryModel::GetSingleton()->CompareTargets(a_item);
		const bool weapon = a_item.category == InvCategory::Weapons;
		// a stat with its change against what would come off (green better, red worse; a_lowerBetter for weight)
		auto stat = [&](const char* a_label, float a_v, float a_was, bool a_has, const char* a_fmt, bool a_lowerBetter = false) {
			ImGui::Text(a_fmt, a_label, a_v);
			if (!a_has) return;
			const float d = a_v - a_was;
			if (std::abs(d) < 0.05f) return;
			const bool better = a_lowerBetter ? d < 0 : d > 0;
			ImGui::SameLine(0, 6);
			ImGui::TextColored(better ? Theme::kGood : Theme::kBad, "%s %s%.*f", better ? "▲" : "▼", d > 0 ? "+" : "", std::abs(d) < 10.0f && std::abs(d) != std::floor(std::abs(d)) ? 1 : 0, d);
		};
		float was = 0.0f, wasW = 0.0f, wasSpeed = 0.0f, wasReach = 0.0f;
		const InvItem* wasWeapon = nullptr;
		for (const auto* t : targets) {
			if (weapon) {
				if (t->category == InvCategory::Weapons && !wasWeapon) {
					wasWeapon = t;
					was += t->rating;
				}
			} else {
				was += t->rating;
			}
			wasW += t->weight;
		}
		if (wasWeapon) {
			wasSpeed = wasWeapon->speed;
			wasReach = wasWeapon->reach;
		}
		const bool has = !targets.empty();
		if (weapon || a_item.category == InvCategory::Ammo) {
			stat(Tr("Damage", "Урон"), a_item.rating, was, weapon && wasWeapon, "%s: %.0f");
			if (weapon && a_item.speed > 0.0f) {
				stat(Tr("Speed", "Скорость"), a_item.speed, wasSpeed, wasWeapon != nullptr, "%s: %.2f");
				if (a_item.reach > 0.0f) {
					ImGui::SameLine(0, 14);
					stat(Tr("Reach", "Дальность"), a_item.reach, wasReach, wasWeapon != nullptr, "%s: %.2f");
				}
			}
			if (weapon && a_item.critDamage > 0) ImGui::TextColored(Theme::kMuted, "%s: %d", Tr("Critical damage", "Критический урон"), a_item.critDamage);
			if (weapon && a_item.stagger > 0.0f) {
				if (a_item.critDamage > 0) ImGui::SameLine(0, 14);
				ImGui::TextColored(Theme::kMuted, "%s: %.2f", Tr("Stagger", "Оглушение"), a_item.stagger);
			}
		} else if (a_item.category == InvCategory::Armor || a_item.category == InvCategory::Clothing ||
		           a_item.category == InvCategory::Jewelry) {
			if (a_item.rating > 0.0f || has) stat(Tr("Armor", "Броня"), a_item.rating, was, has, "%s: %.0f");
		}
		if (has && !(a_item.worn || a_item.wornLeft)) {
			const float dw = a_item.weight - wasW;
			if (std::abs(dw) >= 0.05f) {
				ImGui::TextColored(dw < 0 ? Theme::kGood : Theme::kMuted, "%s %s%.1f", Tr("Weight on you", "Вес на вас"), dw > 0 ? "+" : "", dw);
			}
			std::string names;
			for (const auto* t : targets) {
				if (!names.empty()) names += ", ";
				names += t->name;
			}
			ImGui::TextColored(Theme::kMuted, "%s %s", Tr("Replaces:", "Заменит:"), names.c_str());
		}
		ImGui::Text("%s: %s    %s: %d", Tr("Weight", "Вес"), std::format("{:.1f}", a_item.weight).c_str(), Tr("Value", "Цена"), a_item.value);
		if (a_item.slotMask) {
			ImGui::TextColored(Theme::kMuted, "%s: %s", Tr("Body slots", "Слоты тела"), DollLayout::SlotList(a_item.slotMask, ImGui::GetIO().KeyShift).c_str());
		}
		if (a_item.weight > 0.01f) {
			ImGui::TextColored(Theme::kMuted, "%s: %.1f", Tr("Value per weight", "Цена за единицу веса"), a_item.value / a_item.weight);
		}
		if (a_item.count > 1) ImGui::TextColored(Theme::kMuted, "x%d", a_item.count);
		if (a_item.chargePct >= 0.0f) {
			if (a_item.chargeUses >= 0) {
				ImGui::TextColored(kEnchanted, "%s: %.0f%%  (%s %d)", Tr("Charge", "Заряд"), a_item.chargePct, Tr("hits left: about", "ударов осталось: около"), a_item.chargeUses);
			} else {
				ImGui::TextColored(kEnchanted, "%s: %.0f%%", Tr("Charge", "Заряд"), a_item.chargePct);
			}
		}
		if (!a_item.effectText.empty()) {
			ImGui::Spacing();
			ImGui::TextColored(a_item.enchanted ? kEnchanted : MS().effect, "%s", a_item.effectText.c_str());
		}
		if (!a_item.description.empty()) {
			ImGui::Spacing();
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 22.0f);
			ImGui::TextColored(MS().desc, "%s", a_item.description.c_str());
			ImGui::PopTextWrapPos();
		}
		// books: read or not, what they teach
		if (a_item.bookRead >= 0) {
			ImGui::Spacing();
			if (!a_item.bookSpell.empty()) {
				ImGui::TextColored(MS().effect, "%s: %s", Tr("Teaches the spell", "Учит заклинанию"), a_item.bookSpell.c_str());
				if (const auto* sp = a_item.bookSpellInfo.get()) {
					// what the magic page says of it: school, level, magicka, cast time, delivery, the effects
					using Game::MagicModel;
					const float col = ImGui::GetFontSize() * 6.5f;
					const float x0 = ImGui::GetCursorPosX();
					if (MagicWindow::IsHandSpell(*sp)) {
						ImGui::TextColored(Theme::kMuted, "%s", Tr("School", "Школа"));
						ImGui::SameLine(x0 + col);
						ImGui::Text("%s", MagicModel::CategoryName(sp->cat));
						ImGui::TextColored(Theme::kMuted, "%s", Tr("Level", "Уровень"));
						ImGui::SameLine(x0 + col);
						ImGui::Text("%s (%d)", MagicModel::LevelName(sp->level), sp->level);
						ImGui::TextColored(Theme::kMuted, "%s", Tr("Magicka", "Магия"));
						ImGui::SameLine(x0 + col);
						ImGui::TextColored(MS().magicka, sp->concentration ? Tr("%.0f / s", "%.0f / с") : "%.0f", sp->cost);
						if (sp->castTime > 0.05f) {
							ImGui::TextColored(Theme::kMuted, "%s", Tr("Cast time", "Подготовка"));
							ImGui::SameLine(x0 + col);
							ImGui::Text("%.1f %s", sp->castTime, Tr("s", "с"));
						}
					}
					if (sp->delivery && sp->delivery[0]) {
						ImGui::TextColored(Theme::kMuted, "%s", Tr("Delivery", "Применение"));
						ImGui::SameLine(x0 + col);
						ImGui::Text("%s%s%s", sp->delivery, sp->concentration ? Tr(", concentration", ", концентрация") : "", sp->twoHanded ? Tr(", both hands", ", обе руки") : "");
					}
					if (!sp->description.empty()) {
						ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 22.0f);
						ImGui::TextColored(MS().desc, "%s", sp->description.c_str());
						ImGui::PopTextWrapPos();
					}
				}
				ImGui::TextColored(a_item.spellKnown ? Theme::kMuted : Theme::kGood, "%s", a_item.spellKnown ? Tr("You know it already", "Вы его уже знаете") : Tr("Not learned yet", "Ещё не изучено"));
			} else if (!a_item.skillName.empty()) {
				ImGui::TextColored(MS().effect, "%s: %s", Tr("Raises the skill", "Повышает навык"), a_item.skillName.c_str());
				ImGui::TextColored(a_item.bookRead ? Theme::kMuted : Theme::kGood, "%s", a_item.bookRead ? Tr("Read: the skill was raised", "Прочитано: навык уже повышен") : Tr("Unread: reading it raises the skill", "Не прочитано: чтение повысит навык"));
			} else {
				ImGui::TextColored(a_item.bookRead ? Theme::kMuted : Theme::kGood, "%s", a_item.bookRead ? Tr("Read", "Прочитано") : Tr("Unread", "Не прочитано"));
			}
		}
		if (a_item.unknownEffects > 0) {
			ImGui::TextColored(Theme::kMuted, "%s: %d", Tr("Effects not found yet", "Неизвестных эффектов"), a_item.unknownEffects);
		}
		if (a_item.poisoned) {
			if (!a_item.poisonName.empty()) {
				ImGui::TextColored(Theme::kGood, "%s: %s  (%s %d)", Tr("Poisoned", "Отравлено"), a_item.poisonName.c_str(), Tr("hits left:", "ударов осталось:"), a_item.poisonCharges);
			} else {
				ImGui::TextColored(Theme::kGood, "%s", Tr("Poisoned", "Отравлено"));
			}
		}
		if (a_item.quest) ImGui::TextColored(kQuest, "%s", Tr("Quest item", "Квестовый предмет"));
		if (a_item.stolen) {
			if (!a_item.ownerName.empty()) ImGui::TextColored(kStolen, "%s: %s", Tr("Stolen from", "Украдено у"), a_item.ownerName.c_str());
			else ImGui::TextColored(kStolen, "%s", Tr("Stolen", "Краденое"));
		}
		if (!a_item.plugin.empty()) {
			ImGui::PushFont(nullptr, ImGui::GetFontSize() * 0.85f);
			ImGui::TextColored(Theme::kMuted, "%s: %s", Tr("From", "Из"), a_item.plugin.c_str());
			ImGui::PopFont();
		}
		const bool barter = InventoryModel::GetSingleton()->IsBarter();
		if (barter && a_src == Src::Container) {
			ImGui::Spacing();
			ImGui::TextColored(kGoldText, "%s: %d", Tr("Price", "Цена"), a_item.price);
			if (a_item.count > 1) {
				ImGui::SameLine();
				ImGui::TextColored(Theme::kMuted, "(%s %d)", Tr("all:", "все:"), InventoryModel::BuyTotal(a_item, a_item.count));
			}
			if (const char* why = InventoryModel::GetSingleton()->BarterBlock(a_item, 1, true)) ImGui::TextColored(kStolen, "%s", why);
		} else if (barter && a_src == Src::Bag) {
			ImGui::Spacing();
			if (const char* why = InventoryModel::GetSingleton()->BarterBlock(a_item, 1, false)) {
				ImGui::TextColored(kStolen, "%s", why);
			} else {
				ImGui::TextColored(kGoldText, "%s: %d", Tr("Sells for", "Продать за"), a_item.price);
			}
		}

		// lines other plugins add (EleriumAPI v2)
		if (const auto lines = API::EleriumApiServer::GetSingleton()->TooltipLines(a_item.formId); !lines.empty()) {
			ImGui::Spacing();
			for (const auto& l : lines) ImGui::TextColored(l.color, "%s", l.text.c_str());
		}
		if (cmp && ImGui::GetIO().KeyShift) {
			ImGui::Separator();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Equipped:", "Надето:"));
			ImGui::TextColored(RarityColor(*cmp), "%s", cmp->name.c_str());
			ImGui::Text("%s %.0f  |  %s %.1f  |  %s %d", cmp->category == InvCategory::Weapons ? Tr("Damage", "Урон") : Tr("Armor", "Броня"),
				cmp->rating, Tr("Weight", "Вес"), cmp->weight, Tr("Value", "Цена"), cmp->value);
			if (!cmp->effectText.empty()) ImGui::TextColored(kEnchanted, "%s", cmp->effectText.c_str());
		} else if (cmp) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Hold Shift to see the equipped item", "Shift — показать надетое"));
		}
		if (MS().showHints) ImGui::Separator();
		if (!MS().showHints) {
		} else if (barter && a_src == Src::Container) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("2xLMB/E buy   Shift - choose amount   drag into the bag or onto a slot",
				"2xЛКМ/E купить   Shift - выбрать количество   тащите в сумку или в слот"));
		} else if (barter && a_src == Src::Bag) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("T / Alt+2xLMB sell   Shift+T choose amount   drag onto the merchant's side",
				"T / Alt+2xЛКМ продать   Shift+T выбрать количество   тащите к торговцу"));
		} else if (a_src == Src::Container) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("2xLMB/E take   Shift - choose amount   drag into the bag",
				"2xЛКМ/E взять   Shift - выбрать количество   тащите в сумку"));
		} else if (a_src == Src::Slot) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("2xLMB unequip   drag into the bag to take it off", "2xЛКМ снять   тащите в сумку, чтобы снять"));
		} else if (TransferMode()) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("2xLMB/E use   T / Alt+2xLMB store   drag into the container or onto a slot",
				"2xЛКМ/E использовать   T / Alt+2xЛКМ положить   тащите в контейнер или в слот"));
		} else {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("2xLMB/E use   Q left hand   RMB menu   R drop   F favorite   J junk   drag to a slot",
				"2xЛКМ/E использовать   Q в левую   ПКМ меню   R выбросить   F избранное   J хлам   тащите в слот"));
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}

	void InventoryWindow::DrawCell(const InvItem& a_item, float a_size, std::int32_t a_count, Src a_src)
	{
		PushKeyId(a_item.key);
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const ImVec2 p1(p0.x + a_size, p0.y + a_size);
		ImGui::InvisibleButton("##cell", ImVec2(a_size, a_size), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hovered = ImGui::IsItemHovered();
		const bool inSel = InSel(a_item.key, a_src);
		const bool selected = inSel || (a_src == Src::Bag && sel_.empty() && selectedId_ == a_item.key);
		if (hovered) cellHovered_ = true;
		if (a_src != Src::Slot) {
			cellsNow_.push_back({ a_item.key, a_src, p0, p1 });
			drawnNow_[static_cast<std::size_t>(a_src)].push_back(a_item.key);
		}
		auto*      dl = ImGui::GetWindowDrawList();
		const float rnd = MS().cellRounding;

		// rarity is the cell's fill (gold = quest, blue = enchanted), like a loot grid
		const auto& sk = MS();
		auto lift = [hovered](const ImVec4& a_c) { return hovered ? ImVec4(std::min(1.0f, a_c.x * 1.22f + 0.02f), std::min(1.0f, a_c.y * 1.22f + 0.02f), std::min(1.0f, a_c.z * 1.22f + 0.02f), a_c.w) : a_c; };
		ImVec4 topC = hovered ? sk.cellTopHover : sk.cellTop;
		ImVec4 botC = sk.cellBottom;
		ImVec4 edgeC = hovered ? sk.cellEdgeHover : sk.cellEdge;
		if (a_item.quest) {
			topC = lift(sk.questTop);
			botC = sk.questBottom;
			edgeC = sk.questEdge;
		} else if (a_item.enchanted) {
			topC = lift(sk.magicTop);
			botC = sk.magicBottom;
			edgeC = sk.magicEdge;
		}
		const ImU32 top = SkinCol(topC), bot = SkinBottom(topC, botC);
		if (rnd > 0.5f) {
			dl->AddRectFilled(p0, p1, bot, rnd);
			dl->AddRectFilledMultiColor(ImVec2(p0.x + rnd * 0.3f, p0.y + rnd * 0.3f), ImVec2(p1.x - rnd * 0.3f, p1.y - rnd * 0.3f), top, top, bot, bot);
		} else {
			dl->AddRectFilledMultiColor(p0, p1, top, top, bot, bot);
		}
		dl->AddRect(p0, p1, SkinCol(edgeC), rnd, 0, sk.borderWidth * ((a_item.quest || a_item.enchanted) ? 1.5f : 1.0f));
		if (selected) dl->AddRect(ImVec2(p0.x - 1, p0.y - 1), ImVec2(p1.x + 1, p1.y + 1), Col(Theme::kAccent), rnd + 1, 0, 2.0f);
		if (inSel && GroupSel()) dl->AddRectFilled(p0, p1, Col(Theme::kAccent, 0.16f), rnd);

		const float pad = a_size * 0.08f;
		DrawItemImage(dl, a_item, ImVec2(p0.x + pad, p0.y + pad), ImVec2(p1.x - pad, p1.y - pad), 1.0f, true);

		// badges
		if ((a_item.worn || a_item.wornLeft) && a_src == Src::Bag && a_count >= a_item.count) {
			const char* tag = (a_item.wornLeft && !a_item.worn) ? "L" : (a_item.wornLeft && a_item.worn ? "LR" : "E");
			const ImVec2 ts = ImGui::CalcTextSize(tag);
			dl->AddRectFilled(ImVec2(p0.x + 3, p0.y + 3), ImVec2(p0.x + 9 + ts.x, p0.y + 5 + ts.y), Col(kWorn, 0.9f), 3.0f);
			dl->AddText(ImVec2(p0.x + 6, p0.y + 4), IM_COL32(10, 20, 12, 255), tag);
		}
		float rx = p1.x - 5.0f;
		if (a_item.favorite) {
			const ImVec2 ts = ImGui::CalcTextSize("★");
			rx -= ts.x;
			TextShadowed(dl, ImVec2(rx, p0.y + 3), Col(Theme::kWarn), "★");
			rx -= 2.0f;
		}
		if (a_item.poisoned) {
			dl->AddCircleFilled(ImVec2(rx - 4, p0.y + 10), 4.0f, Col(Theme::kGood));
			rx -= 11.0f;
		}
		if (a_item.stolen) {
			dl->AddCircleFilled(ImVec2(rx - 4, p0.y + 10), 3.5f, Col(kStolen));
		}
		if (a_src != Src::Slot && IsJunk(a_item)) {
			dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 70), rnd);
			DrawJunkMark(dl, ImVec2(p0.x + 4, p1.y - 4), std::clamp(a_size * 0.2f, 9.0f, 14.0f));
		}
		if (MS().showCompareArrows && a_size >= 36.0f && !(a_item.worn || a_item.wornLeft) && a_src != Src::Slot &&
			(a_item.category == InvCategory::Weapons || a_item.category == InvCategory::Armor || a_item.category == InvCategory::Clothing)) {
			const auto targets = InventoryModel::GetSingleton()->CompareTargets(a_item);
			if (!targets.empty()) {
				float was = 0.0f;
				bool  any = false;
				for (const auto* t : targets) {
					if (a_item.category == InvCategory::Weapons && t->category != InvCategory::Weapons) continue;
					was += t->rating;
					any = true;
					if (a_item.category == InvCategory::Weapons) break;
				}
				const float d = a_item.rating - was;
				if (any && std::abs(d) >= 0.5f) {
					const ImVec4 c = d > 0 ? Theme::kGood : Theme::kBad;
					const float  ax = p0.x + 7.0f, ay = p0.y + (a_item.worn || a_item.wornLeft ? 22.0f : 8.0f), r = 4.5f;
					if (d > 0) dl->AddTriangleFilled(ImVec2(ax, ay - r), ImVec2(ax + r, ay + r * 0.7f), ImVec2(ax - r, ay + r * 0.7f), Col(c));
					else dl->AddTriangleFilled(ImVec2(ax - r, ay - r * 0.7f), ImVec2(ax + r, ay - r * 0.7f), ImVec2(ax, ay + r), Col(c));
				}
			}
		}
		// marks other plugins put on the cell (EleriumAPI v2): small pills down the left edge
		if (auto* api = API::EleriumApiServer::GetSingleton(); api->HasBadgeProviders() && a_size >= 36.0f) {
			float by = p0.y + ((a_item.worn || a_item.wornLeft) ? 20.0f : 4.0f);
			for (const auto& b : api->Badges(a_item.formId)) {
				if (b.frame.a > 0.01f) dl->AddRect(p0, p1, SkinCol(ImVec4(b.frame.r, b.frame.g, b.frame.b, b.frame.a)), rnd, 0, 1.6f);
				if (!b.text[0]) continue;
				ImGui::PushFont(nullptr, ImGui::GetFontSize() * 0.78f);
				const ImVec2 ts = ImGui::CalcTextSize(b.text);
				dl->AddRectFilled(ImVec2(p0.x + 2, by), ImVec2(p0.x + ts.x + 8, by + ts.y + 2), SkinCol(ImVec4(b.fill.r, b.fill.g, b.fill.b, b.fill.a)), 3.0f);
				dl->AddText(ImVec2(p0.x + 5, by + 1), SkinCol(ImVec4(b.textColor.r, b.textColor.g, b.textColor.b, b.textColor.a)), b.text);
				ImGui::PopFont();
				by += ts.y + 4;
				if (by > p1.y - 14) break;
			}
		}
		if (a_item.isNew && Core::ConfigManager::GetSingleton()->IsShowNewItemsFast()) {
			const float a = 0.55f + 0.45f * std::sin(pulse_ * 4.0f);
			dl->AddCircleFilled(ImVec2(p0.x + 7, p1.y - 7), 4.0f, Col(Theme::kAccent, a));
		}
		// a book still worth reading: a skill book not read (green), a spell tome whose spell is not known (the effect colour)
		if (a_item.bookRead >= 0) {
			const bool skillNew = a_item.bookSpell.empty() && !a_item.skillName.empty() && a_item.bookRead == 0;
			const bool spellNew = !a_item.bookSpell.empty() && !a_item.spellKnown;
			if (skillNew || spellNew) {
				const ImVec2 c(p0.x + 8, p0.y + 8);
				dl->AddCircleFilled(c, 4.5f, IM_COL32(16, 15, 14, 220));
				dl->AddCircleFilled(c, 3.2f, Col(spellNew ? MS().effect : Theme::kGood));
			}
		}
		if (a_count > 1 && MS().showCellCounts) {
			// the count: "×N", a little see-through (the price is gold with a coin, bottom left)
			const std::string cnt = std::string("×") + (a_count >= 10000 ? std::format("{}k", a_count / 1000) : std::to_string(a_count));
			ImGui::PushFont(nullptr, ImGui::GetFontSize() * 0.9f);
			const ImVec2 ts = ImGui::CalcTextSize(cnt.c_str());
			TextShadowed(dl, ImVec2(p1.x - ts.x - 4, p0.y + 3), SkinCol(MS().label, 0.9f), cnt.c_str());
			ImGui::PopFont();
		}
		if (InventoryModel::GetSingleton()->IsBarter() && (a_src == Src::Container || a_src == Src::Bag)) {
			if (a_src == Src::Bag && !a_item.tradable) {
				// this merchant does not buy it: greyed out and struck through (a plain black veil read as a
				// dark icon), no price
				dl->AddRectFilled(p0, p1, SkinDark(24, 22, 20, 120), rnd);
				dl->AddLine(ImVec2(p0.x + 5, p1.y - 5), ImVec2(p1.x - 5, p0.y + 5), IM_COL32(150, 60, 50, 150), 1.5f);
				if (a_size >= 40.0f) {
					const char*  t = Tr("not bought", "не купит");
					const ImVec2 ts = ImGui::CalcTextSize(t);
					if (ts.x < a_size - 8) {
						dl->AddRectFilled(ImVec2(p0.x + 2, p1.y - ts.y - 4), ImVec2(p0.x + ts.x + 8, p1.y - 2), IM_COL32(0, 0, 0, 170), 3.0f);
						TextShadowed(dl, ImVec2(p0.x + 5, p1.y - ts.y - 3), Col(Theme::kMuted), t);
					}
				}
			} else {
				// can't pay for it (or the merchant can't): dimmed, the price in red
				const bool blocked = InventoryModel::GetSingleton()->BarterBlock(a_item, 1, a_src == Src::Container) != nullptr;
				if (blocked && !TradeDeal()) dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 140), rnd);
				if (a_size >= 40.0f) {
					const std::string pr = a_item.price >= 10000 ? std::format("{}k", a_item.price / 1000) : std::to_string(a_item.price);
					// always the whole number: a price cut by the next cell reads as another one. Too wide: without the
					// coin, then in smaller figures
					ImVec2      ts = ImGui::CalcTextSize(pr.c_str());
					const bool  coin = ts.x + ts.y + 12 <= a_size;
					const float room = a_size - (coin ? ts.y + 12 : 12);
					const float fz = ImGui::GetFontSize() * std::min(1.0f, room / std::max(1.0f, ts.x));
					ts = ImGui::GetFont()->CalcTextSizeA(fz, FLT_MAX, 0.0f, pr.c_str());
					const float ic = coin ? ts.y : -2.0f;
					dl->AddRectFilled(ImVec2(p0.x + 2, p1.y - ts.y - 4), ImVec2(p0.x + ts.x + ic + 10, p1.y - 2), IM_COL32(0, 0, 0, 170), 3.0f);
					if (coin) HUD::IconRenderer::GetSingleton()->DrawIcon(dl, HUD::IconId::Gold, ImVec2(p0.x + 4, p1.y - ts.y - 3), ImVec2(p0.x + 4 + ic, p1.y - 3), Col(kGoldText));
					ImGui::PushFont(nullptr, fz);
					TextShadowed(dl, ImVec2(p0.x + 6 + ic, p1.y - ts.y - 3), blocked ? Col(kStolen) : Col(kGoldText), pr.c_str());
					ImGui::PopFont();
				}
			}
		}
		if (a_src == Src::Container && a_item.pickChance >= 0 && a_size >= 36.0f) {
			const std::string pc = std::format("{}%", a_item.pickChance);
			ImGui::PushFont(nullptr, ImGui::GetFontSize() * std::min(1.0f, (a_size - 12.0f) / std::max(1.0f, ImGui::CalcTextSize(pc.c_str()).x)));  // whole, too
			const ImVec2      ts = ImGui::CalcTextSize(pc.c_str());
			const ImVec4      c = a_item.pickChance >= 75 ? Theme::kGood : a_item.pickChance >= 40 ? Theme::kWarn : kStolen;
			dl->AddRectFilled(ImVec2(p0.x + 2, p1.y - ts.y - 4), ImVec2(p0.x + ts.x + 8, p1.y - 2), IM_COL32(0, 0, 0, 180), 3.0f);
			TextShadowed(dl, ImVec2(p0.x + 5, p1.y - ts.y - 3), Col(c), pc.c_str());
			ImGui::PopFont();
		}
		if (a_item.chargePct >= 0.0f && a_item.category == InvCategory::Weapons) {
			const float w = (a_size - 12.0f) * std::clamp(a_item.chargePct / 100.0f, 0.0f, 1.0f);
			dl->AddRectFilled(ImVec2(p0.x + 6, p1.y - 4), ImVec2(p1.x - 6, p1.y - 2), IM_COL32(0, 0, 0, 160), 1.0f);
			dl->AddRectFilled(ImVec2(p0.x + 6, p1.y - 4), ImVec2(p0.x + 6 + w, p1.y - 2), Col(kEnchanted), 1.0f);
		}

		HandleItemInput(a_item, a_src);
		ImGui::PopID();
	}

	void InventoryWindow::RenderContainerColumn(float a_width, float a_height, bool a_pane)
	{
		auto*       model = InventoryModel::GetSingleton();
		const auto& cont = model->Container();
		ImGui::BeginChild("##invcont", ImVec2(a_width, a_height), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
		auto*        dl = ImGui::GetWindowDrawList();
		const ImVec2 o = ImGui::GetCursorScreenPos();
		const float  cw = ImGui::GetContentRegionAvail().x;
		const float  fs = ImGui::GetFontSize();

		// --- header: container name, ownership warning, take all ---
		const bool contList = Core::ConfigManager::GetSingleton()->Get().inventoryContainerList;
		ImGui::PushFont(nullptr, fs * 1.2f);
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw - 42.0f);
		ImGui::TextColored(MS().title, "%s", cont.name.empty() ? Tr("Container", "Контейнер") : cont.name.c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopFont();
		{
			const ImVec2 back = ImGui::GetCursorScreenPos();
			ImGui::SetCursorScreenPos(ImVec2(o.x + cw - 34.0f, o.y));
			if (ListToggle("##contlist", contList)) SetListView(1, !contList);
			ImGui::SetCursorScreenPos(back);
		}
		if (cont.barter) {
			ImGui::TextColored(kGoldText, "%s: %d", Tr("Merchant's gold", "Золото торговца"), cont.merchantGold);
			ImGui::SameLine();
			ImGui::TextColored(Theme::kMuted, "   %s: %d", Tr("yours", "ваше"), model->Get().gold);
			ImGui::TextColored(Theme::kMuted, "%s", !cont.takesStolen ? Tr("Doesn't buy stolen goods.", "Краденое не покупает.")
			                                     : !cont.takesClean   ? Tr("A fence: buys only stolen goods.", "Скупщик: берёт только краденое.")
			                                                          : Tr("A fence: buys stolen goods too.", "Скупщик: берёт и краденое."));
		} else if (cont.pickpocket) {
			ImGui::TextColored(kStolen, "%s", Tr("Pickpocketing - every piece is a roll", "Карманная кража - каждая вещь на удачу"));
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Drag onto the mark's side to plant. Caught: the window closes.", "Перетащите сюда, чтобы подбросить. Поймают - окно закроется."));
		} else if (cont.gift == 1) {
			ImGui::TextColored(kGoldText, "%s: %d", Tr("A gift - its value", "Подарок - его ценность"), cont.giftValue);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Drag here what you give. A double click takes it back.", "Перетащите сюда то, что дарите. Двойной клик забирает обратно."));
		} else if (cont.gift == 2) {
			ImGui::TextColored(kGoldText, "%s: %d", Tr("A gift for you - taken", "Подарок вам - взято на"), cont.giftValue);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Take what you want of it.", "Возьмите, что нужно."));
		} else if (cont.follower) {
			ImGui::TextColored(cont.carryMax > 0.0f && cont.carry > cont.carryMax * 0.9f ? Theme::kAmber : Theme::kMuted, "%s %.0f / %.0f", Tr("Your follower carries", "Спутник несёт"),
				cont.carry, cont.carryMax);
		} else if (cont.owned) {
			ImGui::TextColored(kStolen, "%s", Tr("Owned - taking is stealing", "Чужое - взять значит украсть"));
		} else {
			ImGui::TextColored(Theme::kMuted, Tr("%d items", "Предметов: %d"), static_cast<int>(cont.items.size()));
		}
		// R over an item in the bag drops that item; anywhere else it takes everything
		const bool takeAllKey = !wantsText_ && lastHoveredId_ == 0 && ImGui::IsKeyPressed(ImGuiKey_R, false) &&
		                        !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		if (!cont.barter && !cont.pickpocket && cont.gift != 1) {
			ImGui::BeginDisabled(cont.items.empty());
			if (ImGui::Button(Tr("Take all  (R)", "Взять всё  (R)"), ImVec2(cw, 28.0f * Big())) || (takeAllKey && !cont.items.empty())) {
				model->TakeAllFromContainer();
			}
			ImGui::EndDisabled();
		}
		HLine(dl, o.x, o.x + cw, ImGui::GetCursorScreenPos().y + 2);
		ImGui::Dummy(ImVec2(cw, 6));

		// --- container grid (drop target for bag items) ---
		ImGui::PushStyleColor(ImGuiCol_ChildBg, MS().paneBg);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
		ImGui::BeginChild("##invcontgrid", ImVec2(0, 0), ImGuiChildFlags_Borders);
		if (contList) {
			std::vector<const InvItem*> items;
			items.reserve(cont.items.size());
			for (const auto& it : cont.items) items.push_back(&it);
			RenderItemList("##controws", items, Src::Container, [](const InvItem& a_it) { return a_it.count; });
		} else {
			const float gap = 3.0f;
			float       cell = contCellCfg_ > 0.0f ? std::round(std::clamp(contCellCfg_, 36.0f, 160.0f))
			                   : a_pane            ? std::round(std::clamp(cellSize_ * 0.92f, 48.0f, 96.0f))
			                                       : std::round(std::clamp(cellSize_ * 0.78f, 44.0f, 80.0f));
			if (const int r = GridWheel(cell, 4.0f, 36.0f, 140.0f)) {
				auto* lays = InventoryLayouts::GetSingleton();
				if (r == 2) lays->ResetGrid(InvGrid::Container);
				else lays->SetGridSize(InvGrid::Container, cell);
				contCellCfg_ = lays->GridSize(InvGrid::Container);
				QueueCellSave();
			}
			const int   cols = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + gap) / (cell + gap)));
			{
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
				const int rows = static_cast<int>((cont.items.size() + cols - 1) / cols);
				ImGuiListClipper clipper;
				clipper.Begin(rows, cell + gap);
				while (clipper.Step()) {
					for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
						for (int c = 0; c < cols; ++c) {
							const std::size_t i = static_cast<std::size_t>(r) * cols + c;
							if (i >= cont.items.size()) break;
							if (c > 0) ImGui::SameLine(0, gap);
							DrawCell(cont.items[i], cell, cont.items[i].count, Src::Container);
						}
					}
				}
				ImGui::PopStyleVar();
			}
			if (cont.items.empty()) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Empty", "Пусто"));
			}
			MarqueeUpdate(Src::Container);
		}
		// drop zone = the whole visible grid
		const ImVec2 wp = ImGui::GetWindowPos();
		const ImVec2 ws = ImGui::GetWindowSize();
		const auto*  drag = PeekAnyDrag();
		const bool   accepts = drag && static_cast<Src>(drag->src) != Src::Container;
		if (accepts) {
			const bool over = ImGui::IsMouseHoveringRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
			ImGui::GetWindowDrawList()->AddRect(ImVec2(wp.x + 1, wp.y + 1), ImVec2(wp.x + ws.x - 1, wp.y + ws.y - 1), Col(kCanDrop, over ? 0.95f : 0.45f), 3.0f, 0, over ? 2.5f : 1.5f);
			const ImRect r(wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
			if (ImGui::BeginDragDropTargetCustom(r, ImGui::GetID("##contdrop"))) {
				if (const auto* gp = AcceptAnyDrag(); gp && gp->group) {
					StoreGroup();
				} else if (const auto* pl = gp) {
					if (const auto* it = FindItem(pl->id)) {
						if (static_cast<Src>(pl->src) == Src::Slot) model->StoreInContainer(*it, it->category == InvCategory::Ammo ? it->count : 1);
						else Store(*it, ImGui::GetIO().KeyShift);
					}
				}
				ImGui::EndDragDropTarget();
			}
		}
		ImGui::EndChild();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
		ImGui::EndChild();
	}

	void InventoryWindow::RenderTabs(const Game::InvSnapshot& a_snap, bool a_stacked)
	{
		auto*       dl = ImGui::GetWindowDrawList();
		const float bw = std::floor(34.0f * Big());  // the buttons
		const float h = bw;
		const float buttonsW = 5 * (bw + 6.0f);
		const float rightW = a_stacked ? 0.0f : 200.0f + buttonsW;
		const float availW = ImGui::GetContentRegionAvail().x;
		const float searchW = a_stacked ? std::max(80.0f, availW - buttonsW) : 194.0f;

		// search, sort, magic / workbench, settings, close: on the right of the tabs, or a row of their own above them
		auto controls = [&]() {
			ImGui::SetNextItemWidth(searchW);
			if (focusSearch_) {
				ImGui::SetKeyboardFocusHere();
				focusSearch_ = false;
			}
			const char* hint = Tr("Search...  (Ctrl+F)", "Поиск...  (Ctrl+F)");
			if (ImGui::CalcTextSize(hint).x > searchW - ImGui::GetStyle().FramePadding.x * 2.0f) hint = Tr("Search...", "Поиск...");
			ImGui::InputTextWithHint("##invsearch", hint, &search_);
			if (ImGui::IsItemHovered() && !ImGui::IsItemActive()) {
				ImGui::SetTooltip("%s", Tr("Searches names and effects", "Ищет по названию и эффектам"));
			}
			// the trade window has its own (in its header, for both sides)
			if (!TradeDeal()) {
				ImGui::SameLine(0, 6);
				if (const bool l = Core::ConfigManager::GetSingleton()->Get().inventoryBagList; ListToggle("##invlist", l)) SetListView(0, !l);
			}
			ImGui::SameLine(0, 6);
			if (ImGui::Button("⇅##invsort", ImVec2(bw, 0))) ImGui::OpenPopup("##invsortpop");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s: %s", Tr("Sort", "Сортировка"), InventoryModel::SortName(sort_));
			if (ImGui::BeginPopup("##invsortpop")) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Arrange this tab by:", "Упорядочить эту вкладку по:"));
				for (int i = 0; i < static_cast<int>(InvSort::COUNT); ++i) {
					const auto s = static_cast<InvSort>(i);
					if (s == InvSort::Manual) continue;
					if (ImGui::Selectable(InventoryModel::SortName(s), s == sort_)) {
						sort_ = s;
						ArrangeTab();
					}
				}
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Otherwise items stay where you put them (drag to any cell).", "Иначе предметы лежат там, куда вы их положили (тащите в любую ячейку)."));
				ImGui::Separator();
				ImGui::Checkbox(Tr("Descending", "По убыванию"), &sortDesc_);
				ImGui::SetNextItemWidth(160.0f * Big());
				ImGui::SliderFloat("##cellsize", &cellSize_, 44.0f, 120.0f, Tr("Cells %.0f", "Ячейки %.0f"));
				ImGui::EndPopup();
			}
			ImGui::SameLine(0, 6);
			if ((Game::CraftModel::GetSingleton()->HasBench() || Game::TemperModel::GetSingleton()->Active() || Game::AlchemyModel::GetSingleton()->Active() || Game::EnchantModel::GetSingleton()->Active())) {
				if (ImGui::Button("⚒##invcraft", ImVec2(bw, 0))) page_ = Page::Craft;
			} else {
				const bool magicOn = page_.load() == Page::Magic && !TransferMode();
				if (magicOn) Theme::PushActiveButtonStyle();
				if (ImGui::Button("✦##invmagic", ImVec2(bw, 0)) && !TransferMode()) page_ = magicOn ? Page::Items : Page::Magic;
				if (magicOn) Theme::PopActiveButtonStyle();
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", (Game::CraftModel::GetSingleton()->HasBench() || Game::TemperModel::GetSingleton()->Active() || Game::AlchemyModel::GetSingleton()->Active() || Game::EnchantModel::GetSingleton()->Active()) ? Tr("Back to the workbench", "Назад к верстаку") : Tr("Magic  (P)", "Магия  (P)"));
			}
			ImGui::SameLine(0, 6);
			if (ImGui::Button("⚙##invcfg", ImVec2(bw, 0))) openSettings_ = true;
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Inventory settings", "Настройки инвентаря"));
			ImGui::SameLine(0, 6);
			if (ImGui::Button("✕##invclose", ImVec2(bw, 0))) InventoryMenu::RequestClose();
		};
		if (a_stacked) {
			controls();
			ImGui::Dummy(ImVec2(0, 2));
		}
		// a tab counts what it shows; what is worn (or held by a set) is told apart in its tooltip
		std::array<int, static_cast<std::size_t>(InvCategory::COUNT)> shown{};
		const bool showWorn = Core::ConfigManager::GetSingleton()->Get().inventoryShowWornInBag;
		for (const auto& it : a_snap.items) {
			if (InventoryModel::BagCount(it, showWorn) <= 0) continue;
			++shown[0];
			if (it.category != InvCategory::All) ++shown[static_cast<std::size_t>(it.category)];
		}
		int         nTabs = 0;
		for (int i = 0; i < static_cast<int>(InvCategory::COUNT); ++i) {
			if (a_snap.categoryCounts[i] > 0 || i == 0) ++nTabs;
		}
		const float tabW = std::clamp((availW - rightW) / std::max(nTabs, 1) - 4.0f, 26.0f, 46.0f);
		bool first = true;
		for (int i = 0; i < static_cast<int>(InvCategory::COUNT); ++i) {
			const auto cat = static_cast<InvCategory>(i);
			const int  cnt = a_snap.categoryCounts[i];
			if (cnt == 0 && cat != InvCategory::All) continue;
			if (!first) ImGui::SameLine(0, 4);
			first = false;
			ImGui::PushID(i);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const ImVec2 p1(p0.x + tabW, p0.y + h);
			if (ImGui::InvisibleButton("##tab", ImVec2(tabW, h))) category_ = cat;
			const bool active = cat == category_;
			const bool hov = ImGui::IsItemHovered();
			{
				const auto&  sk = MS();
				const ImVec4 tc = active ? sk.tabTop : sk.tabIdleTop;
				const ImU32  t = SkinCol(tc), b = SkinBottom(tc, active ? sk.tabBottom : sk.tabIdleBottom);
				dl->AddRectFilledMultiColor(p0, p1, t, t, b, b);
				dl->AddRect(p0, p1, Col(active ? sk.tabEdge : kFrame, active ? 0.95f : (hov ? 0.9f : 0.5f)), std::min(sk.slotRounding, 4.0f), 0, sk.borderWidth * (active ? 1.5f : 1.0f));
			}
			const float is = std::min(tabW, h) * 0.56f;
			const ImVec2 ic((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
			HUD::IconRenderer::GetSingleton()->DrawIcon(dl, CategoryIcon(cat), ImVec2(ic.x - is * 0.5f, ic.y - is * 0.5f), ImVec2(ic.x + is * 0.5f, ic.y + is * 0.5f),
				Col(active ? MS().tabText : (hov ? MS().title : MS().tabIdleText)));
			if (hov) {
				const int n = shown[static_cast<std::size_t>(i)];
				if (cnt > n) ImGui::SetTooltip("%s  (%d)\n%s: %d", InventoryModel::CategoryName(cat), n, Tr("Worn or in a set", "Надето или в комплекте"), cnt - n);
				else ImGui::SetTooltip("%s  (%d)", InventoryModel::CategoryName(cat), n);
			}
			ImGui::PopID();
		}
		if (!a_stacked) {
			const float xRight = ImGui::GetWindowContentRegionMax().x - rightW;
			ImGui::SameLine(std::max(xRight, ImGui::GetCursorPosX() + 8.0f));
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (h - ImGui::GetFrameHeight()) * 0.5f);
			controls();
		}
	}

	void InventoryWindow::RenderGrid(float a_height)
	{
		ImGui::PushStyleColor(ImGuiCol_ChildBg, MS().paneBg);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
		ImGui::BeginChild("##invgrid", ImVec2(0, a_height), ImGuiChildFlags_Borders);
		const bool asList = Core::ConfigManager::GetSingleton()->Get().inventoryBagList;
		auto*      dl = ImGui::GetWindowDrawList();
		if (asList) {
			// rows: the items as the tab / search has them, the manual order's empty cells left out
			std::vector<const InvItem*> items;
			items.reserve(view_.size());
			for (const auto* it : view_) {
				if (it) items.push_back(it);
			}
			RenderItemList("##bagrows", items, Src::Bag, [this](const InvItem& a_it) { return InventoryModel::BagCount(a_it, viewShowWorn_); });
		} else {
			if (float c = std::round(cellSize_); const int r = GridWheel(c, 4.0f, 40.0f, 140.0f)) {
				if (r == 2 && inBlocks_) {
					bagReset_ = true;  // the layout drops its own size (RenderBlocks)
				} else {
					cellSize_ = r == 2 ? Core::PluginConfig{}.inventoryCellSize : c;
					bagWheeled_ = r == 1;  // a layout takes them as its own (RenderBlocks)
				}
				QueueCellSave();
			}
			const float gap = 3.0f;
			const float cell = std::round(cellSize_);
			const int   cols = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + gap) / (cell + gap)));
			bagCols_ = cols;
			const int   itemRows = static_cast<int>((view_.size() + cols - 1) / cols) + 1;  // always a free row to drop into
			const int   fillRows = static_cast<int>((ImGui::GetContentRegionAvail().y + gap) / (cell + gap));
			const int   rows = std::max(itemRows, fillRows);
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
			ImGuiListClipper clipper;
			clipper.Begin(rows, cell + gap);
			while (clipper.Step()) {
				for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
					for (int c = 0; c < cols; ++c) {
						const std::size_t idx = static_cast<std::size_t>(r) * cols + c;
						if (c > 0) ImGui::SameLine(0, gap);
						if (idx < view_.size() && view_[idx]) {
							DrawCell(*view_[idx], cell, InventoryModel::BagCount(*view_[idx], viewShowWorn_), Src::Bag);
							BagCellDropTarget(idx);
						} else {
							// empty slot, like a physical bag
							const ImVec2 p0 = ImGui::GetCursorScreenPos();
							ImGui::PushID(static_cast<int>(idx));
							ImGui::InvisibleButton("##empty", ImVec2(cell, cell));
							dl->AddRectFilled(p0, ImVec2(p0.x + cell, p0.y + cell), SkinDark(14, 13, 12, 255), 2.0f);
							dl->AddRect(p0, ImVec2(p0.x + cell, p0.y + cell), SkinDark(40, 37, 33, 255), 2.0f);
							BagCellDropTarget(idx);  // an empty cell: it goes exactly here
							ImGui::PopID();
						}
					}
				}
			}
			ImGui::PopStyleVar();
			MarqueeUpdate(Src::Bag);
		}
		{
			// the bag accepts what comes from a slot (unequip) or from the container (take)
			const ImVec2 wp = ImGui::GetWindowPos();
			const ImVec2 ws = ImGui::GetWindowSize();
			const auto*  drag = PeekAnyDrag();
			if (drag && static_cast<Src>(drag->src) != Src::Bag) {
				const bool over = ImGui::IsMouseHoveringRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
				dl->AddRect(ImVec2(wp.x + 1, wp.y + 1), ImVec2(wp.x + ws.x - 1, wp.y + ws.y - 1), Col(kCanDrop, over ? 0.95f : 0.45f), 3.0f, 0, over ? 2.5f : 1.5f);
				const ImRect r(wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
				if (ImGui::BeginDragDropTargetCustom(r, ImGui::GetID("##bagdrop"))) {
					if (const auto* pl = AcceptAnyDrag()) {
						if (pl->group) {
							if (static_cast<Src>(pl->src) == Src::Container) TakeGroup();
						} else if (static_cast<Src>(pl->src) == Src::Slot) {
							if (const auto* it = FindItem(pl->id)) {
								InventoryModel::GetSingleton()->Unequip(*it, pl->slot);
								RE::PlaySound("UIMenuFocus");
							}
						} else if (const auto* ci = FindContainerItem(pl->id)) {
							Take(*ci, ImGui::GetIO().KeyShift);
						}
					}
					ImGui::EndDragDropTarget();
				}
			}
			// a spell dragged out of a hand onto the bag: the hand lets go of it
			if (const auto* mp = ImGui::GetDragDropPayload(); mp && mp->IsDataType(kMagicPayload) && SpellDragHand(*mp) >= 0) {
				const bool over = ImGui::IsMouseHoveringRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
				dl->AddRect(ImVec2(wp.x + 1, wp.y + 1), ImVec2(wp.x + ws.x - 1, wp.y + ws.y - 1), Col(kCanDrop, over ? 0.95f : 0.45f), 3.0f, 0, over ? 2.5f : 1.5f);
				if (ImGui::BeginDragDropTargetCustom(ImRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y)), ImGui::GetID("##bagdropm"))) {
					if (const auto* acc = ImGui::AcceptDragDropPayload(kMagicPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect); acc && acc->DataSize == sizeof(RE::FormID)) {
						Game::MagicModel::GetSingleton()->RequestUnequip(*static_cast<const RE::FormID*>(acc->Data), SpellDragHand(*acc));
						RE::PlaySound("UIMenuFocus");
					}
					ImGui::EndDragDropTarget();
				}
			}
			// a quick slot dragged back onto the bag: the slot empties (a held stack comes back)
			if (const auto* qp = ImGui::GetDragDropPayload(); qp && qp->IsDataType(kQuickPayload)) {
				const bool over = ImGui::IsMouseHoveringRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
				dl->AddRect(ImVec2(wp.x + 1, wp.y + 1), ImVec2(wp.x + ws.x - 1, wp.y + ws.y - 1), Col(kCanDrop, over ? 0.95f : 0.45f), 3.0f, 0, over ? 2.5f : 1.5f);
				const ImRect r(wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
				if (ImGui::BeginDragDropTargetCustom(r, ImGui::GetID("##bagdropq"))) {
					if (const auto* q = ImGui::AcceptDragDropPayload(kQuickPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect); q && q->DataSize == sizeof(int)) {
						Game::QuickSlots::GetSingleton()->Set(*static_cast<const int*>(q->Data), 0);
						RE::PlaySound("UIMenuFocus");
					}
					ImGui::EndDragDropTarget();
				}
			}
		}
		if (std::ranges::none_of(view_, [](const InvItem* a_p) { return a_p != nullptr; }) && !search_.empty()) {
			const char*  msg = Tr("No items match the search.", "Ничего не найдено.");
			const ImVec2 wp = ImGui::GetWindowPos();
			const ImVec2 ws = ImGui::GetWindowSize();
			const ImVec2 ts = ImGui::CalcTextSize(msg);
			dl->AddText(ImVec2(wp.x + (ws.x - ts.x) * 0.5f, wp.y + 14), Col(Theme::kMuted), msg);
		}
		ImGui::EndChild();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
	}

	void InventoryWindow::RenderFooter(const Game::InvSnapshot& a_snap)
	{
		auto*       dl = ImGui::GetWindowDrawList();
		const float h = std::floor(26.0f * Big());
		const float is = std::floor(18.0f * Big()), iy = std::floor((h - is) * 0.5f);  // the pictures
		const ImVec2 f0 = ImGui::GetCursorScreenPos();
		const float  fw = ImGui::GetContentRegionAvail().x;
		dl->AddRectFilled(f0, ImVec2(f0.x + fw, f0.y + h), SkinDark(18, 17, 16, 255), 3.0f);
		Frame(dl, f0, ImVec2(f0.x + fw, f0.y + h), 0.7f);
		auto* icons = HUD::IconRenderer::GetSingleton();

		// gold
		float x = f0.x + 8;
		icons->DrawIcon(dl, HUD::IconId::Gold, ImVec2(x, f0.y + iy), ImVec2(x + is, f0.y + iy + is), Col(kGoldText));
		x += is + 6;
		const std::string gold = std::format("{}", a_snap.gold);
		dl->AddText(ImVec2(x, f0.y + (h - ImGui::GetFontSize()) * 0.5f), SkinCol(Theme::kText), gold.c_str());
		x += ImGui::CalcTextSize(gold.c_str()).x + 22;

		// carry weight
		icons->DrawIcon(dl, HUD::IconId::CarryWeight, ImVec2(x, f0.y + iy), ImVec2(x + is, f0.y + iy + is), Col(ImVec4(0.8f, 0.78f, 0.72f, 1)));
		x += is + 6;
		// the bar and the place to drop share what is left
		const float left = std::max(80.0f, f0.x + fw - x - 14.0f);
		const float dropW = std::min(170.0f * Big(), left * 0.55f);
		const float barW = std::min({ 220.0f * Big(), fw * 0.30f, left - dropW });
		const float frac = a_snap.carryMax > 0.0f ? std::clamp(a_snap.carry / a_snap.carryMax, 0.0f, 1.0f) : 0.0f;
		const bool  over = a_snap.carry > a_snap.carryMax;
		dl->AddRectFilled(ImVec2(x, f0.y + 6), ImVec2(x + barW, f0.y + h - 6), IM_COL32(8, 8, 8, 255), 3.0f);
		dl->AddRectFilled(ImVec2(x, f0.y + 6), ImVec2(x + barW * frac, f0.y + h - 6), Col(over ? Theme::kBad : (frac > 0.85f ? Theme::kAmber : kFrame), 0.95f), 3.0f);
		const std::string wt = std::format("{:.0f} / {:.0f}", a_snap.carry, a_snap.carryMax);
		const ImVec2      wts = ImGui::CalcTextSize(wt.c_str());
		if (wts.x > barW - 6.0f) TextFit(dl, ImVec2(x + 3, f0.y), barW - 6.0f, h, 0.5f, IM_COL32_WHITE, wt.c_str());
		else TextShadowed(dl, ImVec2(x + (barW - wts.x) * 0.5f, f0.y + (h - wts.y) * 0.5f), IM_COL32_WHITE, wt.c_str());

		// drop zone
		ImGui::SetCursorScreenPos(ImVec2(f0.x + fw - dropW - 3, f0.y + 3));
		const ImVec2 d0 = ImGui::GetCursorScreenPos();
		ImGui::InvisibleButton("##dropzone", ImVec2(dropW, h - 6));
		const auto* dropDrag = PeekAnyDrag();
		const bool  dragging = dropDrag && static_cast<Src>(dropDrag->src) != Src::Container;
		dl->AddRect(d0, ImVec2(d0.x + dropW, d0.y + h - 6), Col(dragging ? Theme::kBad : Theme::kMuted, dragging ? 0.9f : 0.3f), 3.0f, 0, dragging ? 2.0f : 1.0f);
		const char*  dlbl = Tr("Drop here to discard", "Сюда — выбросить");
		TextFit(dl, ImVec2(d0.x + 4, d0.y), dropW - 8, h - 6, 0.5f, Col(dragging ? Theme::kBad : Theme::kMuted), dlbl);
		if (ImGui::BeginDragDropTarget()) {
			if (const auto* pl = AcceptAnyDrag(); pl && static_cast<Src>(pl->src) != Src::Container) {
				if (pl->group) DropGroup();
				else if (const auto* it = FindItem(pl->id)) AskDrop(*it);
			}
			ImGui::EndDragDropTarget();
		}
		ImGui::SetCursorScreenPos(f0);
		ImGui::Dummy(ImVec2(fw, h));
	}
}
