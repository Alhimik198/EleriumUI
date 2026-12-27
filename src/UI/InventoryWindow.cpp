#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"

namespace Elerium::UI
{
	InventoryWindow* InventoryWindow::GetSingleton()
	{
		static InventoryWindow instance;
		return &instance;
	}

	void InventoryWindow::OnOpen()
	{
		ClearOffer();  // a deal not confirmed: nothing moved, everything is back
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		cellSize_ = cfg.inventoryCellSize;
		sort_ = static_cast<InvSort>(std::clamp(cfg.inventorySort, 0, static_cast<int>(InvSort::COUNT) - 1));
		sortDesc_ = cfg.inventorySortDesc;
		viewRev_ = 0;
		hoveredId_ = 0;
		ctxId_ = 0;
		openCtx_ = openDrop_ = openSettings_ = false;
		focusSearch_ = false;
		stageRect_ = ImVec4(0, 0, 0, 0);
		stageHole_ = false;
		stageReveal_ = 0.0f;
		qtyArmed_ = false;
		extraPage_ = 0;
		layoutEdit_ = false;  // an editor left open when the window closed is dropped
		gearShownAt_ = -1.0;
		layDrag_ = -1;
		blockTab_[0] = prevTab_[0] = prevTab_[1] = InvTab::Stats;
		blockTab_[1] = InvTab::Loot;
		wasTransfer_ = wasMagicPage_ = false;
	}

	// ------------------------------------------------------------------ manual order
	// Kept per item (plugin + local id, so it survives load order changes) in the save (see SaveOrder).

	namespace
	{
		std::filesystem::path OrderPath()
		{
			return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "inventory_order.json";
		}
	}

	std::string InventoryWindow::OrderKey(const InvItem& a_item)
	{
		const auto* obj = a_item.obj;
		const auto* file = obj ? obj->GetFile(0) : nullptr;
		if (!file || (a_item.formId >> 24) == 0xFF) return std::format("runtime:{:08x}:{:08x}", a_item.formId, a_item.sig);
		if (a_item.sig) return std::format("{}:{:06x}:{:08x}", FormUtils::ToLower(file->GetFilename()), obj->GetLocalFormID(), a_item.sig);
		return std::format("{}:{:06x}", FormUtils::ToLower(file->GetFilename()), obj->GetLocalFormID());
	}

	// The bag is a free grid, as in most RPGs: every item has a cell of its own (per tab), an item
	// dropped on an empty cell goes there, on another item the two swap. New items take the first
	// free cell. Kept per item in the save.
	std::string InventoryWindow::TabKey() const
	{
		return category_ == InvCategory::All ? std::string("all") : std::format("c{}", static_cast<int>(category_));
	}

	bool InventoryWindow::ParseManualOrder(const std::string& a_raw)
	{
		bagPos_.clear();
		junk_.clear();
		const auto j = nlohmann::json::parse(a_raw, nullptr, false, true);
		if (!j.is_object()) return false;
		if (j.contains("junk") && j["junk"].is_array()) {
			auto* dh = RE::TESDataHandler::GetSingleton();
			for (const auto& v : j["junk"]) {
				if (!v.is_string() || !dh) continue;
				const auto s = v.get<std::string>();
				const auto c = s.rfind(':');
				if (c == std::string::npos || c == 0) continue;
				const auto id = static_cast<RE::FormID>(std::strtoul(s.c_str() + c + 1, nullptr, 16));
				if (const auto* f = dh->LookupForm(id, s.substr(0, c))) junk_.insert(f->GetFormID());
			}
		}
		if (j.contains("tabs") && j["tabs"].is_object()) {
			for (auto t = j["tabs"].begin(); t != j["tabs"].end(); ++t) {
				if (!t.value().is_object()) continue;
				auto& m = bagPos_[t.key()];
				for (auto e = t.value().begin(); e != t.value().end(); ++e) {
					if (e.value().is_number_integer()) m[e.key()] = std::max(0, e.value().get<int>());
				}
			}
		} else if (j.contains("order") && j["order"].is_array()) {
			// 0.5.0 build 2: a plain order -> the first cells of "all"
			auto& m = bagPos_["all"];
			int   i = 0;
			for (const auto& v : j["order"]) {
				if (v.is_string()) m.emplace(v.get<std::string>(), i++);
			}
		}
		return true;
	}

	std::string InventoryWindow::ManualOrderJson() const
	{
		nlohmann::json j;
		j["version"] = 2;
		auto& tabs = j["tabs"] = nlohmann::json::object();
		for (const auto& [tab, m] : bagPos_) {
			auto& o = tabs[tab] = nlohmann::json::object();
			for (const auto& [k, v] : m) o[k] = v;
		}
		// junk by plugin + local id (runtime forms are left out: they are not the same after a load)
		auto& junk = j["junk"] = nlohmann::json::array();
		for (const auto id : junk_) {
			const auto* f = RE::TESForm::LookupByID(id);
			const auto* file = f ? f->GetFile(0) : nullptr;
			if (!file || (id >> 24) == 0xFF) continue;
			junk.push_back(std::format("{}:{:06x}", FormUtils::ToLower(file->GetFilename()), f->GetLocalFormID()));
		}
		return j.dump();
	}

	void InventoryWindow::SaveOrder(SKSE::SerializationInterface* a_intfc) const
	{
		const std::string text = ManualOrderJson();
		if (!a_intfc->OpenRecord(kOrderRecord, kOrderVersion)) return;
		const auto n = static_cast<std::uint32_t>(text.size());
		a_intfc->WriteRecordData(n);
		if (n) a_intfc->WriteRecordData(text.data(), n);
	}

	void InventoryWindow::LoadOrder(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version)
	{
		if (a_version == 0 || a_version > kOrderVersion) {
			logger::warn("[Inventory] bag order record v{} is not readable by this build (v{}); the bag starts unsorted.", a_version, kOrderVersion);
			orderFromSave_ = true;  // a newer build's save: don't mix in the old shared file
			return;
		}
		std::uint32_t n = 0;
		if (a_intfc->ReadRecordData(n) != sizeof(n) || n > (64u << 20)) return;
		std::string text(n, '\0');
		if (n && a_intfc->ReadRecordData(text.data(), n) != n) return;
		orderFromSave_ = true;
		ParseManualOrder(text);
		viewRev_ = 0;
		logger::info("[Inventory] bag order from the save: {} tab(s).", bagPos_.size());
	}

	void InventoryWindow::RevertOrder()
	{
		bagPos_.clear();
		junk_.clear();
		orderFromSave_ = false;
		viewRev_ = 0;
	}

	void InventoryWindow::OrderAfterLoad()
	{
		if (orderFromSave_) return;
		// a save from before the order lived in saves: the old shared file, as that build would have shown it
		std::ifstream in(OrderPath(), std::ios::binary);
		if (!in) return;
		const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		if (ParseManualOrder(raw)) {
			viewRev_ = 0;
			logger::info("[Inventory] bag order taken from the old inventory_order.json ({} tab(s)); it is kept in the save from now on.", bagPos_.size());
		}
	}

	// "Arrange by...": the tab's items packed from the first cell in that order.
	void InventoryWindow::ArrangeTab()
	{
		std::vector<const InvItem*> items;
		for (const auto* it : view_) {
			if (it) items.push_back(it);
		}
		InventoryModel::Sort(items, sort_ == InvSort::Manual ? InvSort::Default : sort_, sortDesc_);
		auto& pos = bagPos_[TabKey()];
		for (std::size_t i = 0; i < items.size(); ++i) pos[OrderKey(*items[i])] = static_cast<int>(i);
		viewRev_ = 0;
	}

	void InventoryWindow::MoveInOrder(Game::ItemKey a_what, std::size_t a_cell)
	{
		const auto* what = FindItem(a_what);
		if (!what || !search_.empty()) return;
		auto&       pos = bagPos_[TabKey()];
		const auto  key = OrderKey(*what);
		int         from = -1;
		for (std::size_t i = 0; i < view_.size(); ++i) {
			if (view_[i] == what) from = static_cast<int>(i);
		}
		if (from == static_cast<int>(a_cell)) return;
		// someone there: they swap
		if (a_cell < view_.size() && view_[a_cell] && from >= 0) pos[OrderKey(*view_[a_cell])] = from;
		pos[key] = static_cast<int>(a_cell);
		viewRev_ = 0;  // rebuild
		RE::PlaySound("UIMenuFocus");
	}

	bool InventoryWindow::TransferMode() const
	{
		return InventoryModel::GetSingleton()->ContainerRefId() != 0;
	}

	const InvItem* InventoryWindow::FindContainerItem(Game::ItemKey a_id) const
	{
		if (a_id == 0) return nullptr;
		for (const auto& it : InventoryModel::GetSingleton()->Container().items) {
			if (it.key == a_id) return &it;
		}
		return nullptr;
	}

	void InventoryWindow::OnClose()
	{
		sel_.clear();
		selPending_ = selAnchor_ = 0;
		marquee_ = false;
		groupSelected_.store(false, std::memory_order_release);
		settingsPanel_ = skinEditor_ = false;  // opened again, the window stands alone
		ClearOffer();  // a deal not confirmed: nothing moved, everything is back
		if (layCellDirty_) {  // the cells of a layout with its own size, changed from the bag's menu
			layCellDirty_ = false;
			auto* lays = InventoryLayouts::GetSingleton();
			if (const auto* l = lays->Active()) lays->Write(*l);
		}
		if (layoutEdit_) EndLayoutEdit(false);
		const float cell = cellSize_;
		const int   sort = static_cast<int>(sort_);
		const bool  desc = sortDesc_;
		Core::ConfigManager::GetSingleton()->Update([cell, sort, desc](Core::PluginConfig& c) {
			c.inventoryCellSize = cell;
			c.inventorySort = sort;
			c.inventorySortDesc = desc;
		});
		InventoryLayouts::GetSingleton()->FlushGrids();  // the grids' cells changed by the wheel
		cellSaveAt_ = 0.0;
		view_.clear();
		index_.clear();
		wantsText_ = false;
		popupOpen_ = false;  // closed with a menu up (F7): Esc / Tab would stay dead in the Tab and sleep panels
		InventoryModel::GetSingleton()->SetContainer(nullptr);
	}

	const InvItem* InventoryWindow::FindItem(Game::ItemKey a_id) const
	{
		if (a_id == 0) return nullptr;
		const auto& snap = InventoryModel::GetSingleton()->Get();
		if (const auto it = index_.find(a_id); it != index_.end() && it->second < snap.items.size()) {
			return &snap.items[it->second];
		}
		return nullptr;
	}

	void InventoryWindow::RebuildView(const Game::InvSnapshot& a_snap)
	{
		const std::string q = FormUtils::ToLower(FormUtils::Trim(search_));
		const bool        showWorn = Core::ConfigManager::GetSingleton()->Get().inventoryShowWornInBag;
		if (a_snap.revision == viewRev_ && category_ == viewCat_ && sort_ == viewSort_ && sortDesc_ == viewDesc_ && q == viewSearch_ &&
		    showWorn == viewShowWorn_) {
			return;
		}
		if (a_snap.revision != viewRev_) {
			index_.clear();
			for (std::size_t i = 0; i < a_snap.items.size(); ++i) index_[a_snap.items[i].key] = i;
		}
		viewRev_ = a_snap.revision;
		viewCat_ = category_;
		viewSort_ = sort_;
		viewDesc_ = sortDesc_;
		viewSearch_ = q;
		viewShowWorn_ = showWorn;
		std::vector<const InvItem*> vis;
		for (const auto& it : a_snap.items) {
			if (!InventoryModel::Matches(it, category_)) continue;
			if (InventoryModel::BagCount(it, showWorn) <= 0) continue;  // every copy sits in a slot (or a profile)
			if (!q.empty() && !it.nameLower.contains(q) && !FormUtils::ToLower(it.effectText).contains(q)) continue;
			vis.push_back(&it);
		}
		view_.clear();
		if (!q.empty()) {
			// a search shows the matches packed together
			InventoryModel::Sort(vis, sort_ == InvSort::Manual ? InvSort::Default : sort_, sortDesc_);
			view_ = std::move(vis);
			return;
		}
		// each item in its own cell; new ones fill the first free cells
		auto&                       pos = bagPos_[TabKey()];
		std::vector<const InvItem*> pending;
		for (const auto* it : vis) {
			if (const auto f = pos.find(OrderKey(*it)); f != pos.end()) {
				const auto idx = static_cast<std::size_t>(std::clamp(f->second, 0, 4095));
				if (idx >= view_.size()) view_.resize(idx + 1, nullptr);
				if (!view_[idx]) {
					view_[idx] = it;
					continue;
				}
			}
			pending.push_back(it);
		}
		if (!pending.empty()) {
			InventoryModel::Sort(pending, sort_ == InvSort::Manual ? InvSort::Default : sort_, sortDesc_);
			std::size_t cur = 0;
			for (const auto* it : pending) {
				while (cur < view_.size() && view_[cur]) ++cur;
				if (cur >= view_.size()) view_.push_back(nullptr);
				view_[cur] = it;
				pos[OrderKey(*it)] = static_cast<int>(cur);
			}
		}
		while (!view_.empty() && !view_.back()) view_.pop_back();
	}

	void InventoryWindow::DrawPanelBackground(ImVec2 a_pos, ImVec2 a_size)
	{
		auto*       bg = ImGui::GetBackgroundDrawList();
		auto*       dl = ImGui::GetWindowDrawList();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const auto  look = Core::ConfigManager::GetSingleton()->Get();
		const ImU32 panel = SkinCol(MS().panelBg, std::clamp(look.inventoryPanelOpacity, 0.3f, 1.0f));
		const ImVec2 p1(a_pos.x + a_size.x, a_pos.y + a_size.y);

		// dim the world beside the panel (stronger towards it) and around it
		const int   dimA = static_cast<int>(170 * std::clamp(look.inventoryWorldDimAround, 0.0f, 1.0f) / 0.67f);
		const ImU32 dimFull = IM_COL32(0, 0, 0, std::clamp(dimA, 0, 255));
		const ImU32 dimFar = IM_COL32(0, 0, 0, std::clamp(dimA / 4, 0, 255));
		bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(a_pos.x, disp.y), dimFar, dimFull, dimFull, dimFar);
		bg->AddRectFilled(ImVec2(a_pos.x, 0), ImVec2(p1.x, a_pos.y), dimFull);
		bg->AddRectFilled(ImVec2(a_pos.x, p1.y), ImVec2(p1.x, disp.y), dimFull);
		bg->AddRectFilledMultiColor(ImVec2(p1.x, 0), ImVec2(disp.x, disp.y), dimFull, dimFar, dimFar, dimFull);

		PanelWithHole(dl, a_pos, p1, panel, 4.0f);
		dl->AddRect(a_pos, p1, Col(kFrame, 0.55f), 4.0f, 0, 1.0f);
	}

	// A panel; the stage (where the character stands) is left open when it lies inside.
	void InventoryWindow::PanelWithHole(ImDrawList* a_dl, ImVec2 a_pos, ImVec2 p1, ImU32 a_col, float a_round)
	{
		const ImVec4 h = stageRect_;
		if (!stageHole_ || h.z <= h.x || h.x < a_pos.x || h.z > p1.x || h.y < a_pos.y || h.w > p1.y) {
			a_dl->AddRectFilled(a_pos, p1, a_col, a_round);
		} else {
			// panel with the stage left open: the character stands in the world behind it
			a_dl->AddRectFilled(a_pos, ImVec2(p1.x, h.y), a_col, a_round, ImDrawFlags_RoundCornersTop);
			a_dl->AddRectFilled(ImVec2(a_pos.x, h.w), p1, a_col, a_round, ImDrawFlags_RoundCornersBottom);
			a_dl->AddRectFilled(ImVec2(a_pos.x, h.y), ImVec2(h.x, h.w), a_col);
			a_dl->AddRectFilled(ImVec2(h.z, h.y), ImVec2(p1.x, h.w), a_col);
		}
	}

	// With the character view the camera stands in front of the player, so the world round the
	// panel is seen from there too and moves with it. Cover it (only the stage shows the world).
	void InventoryWindow::DimWorldAround(ImVec2 pos, ImVec2 a_size)
	{
		if (!Game::PlayerPreview::GetSingleton()->IsActive()) return;
		const float dim = std::clamp(Core::ConfigManager::GetSingleton()->Get().inventoryWorldDim, 0.0f, 1.0f);
		if (dim <= 0.01f) return;
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float  w = a_size.x, h = a_size.y;
		auto*        bg = ImGui::GetBackgroundDrawList();
		const ImU32  a = SkinCol(MS().worldDim, dim);
		const ImU32  b = SkinCol(MS().worldDimFar, dim);
		const ImVec2 p1(pos.x + w, pos.y + h);
		// for any side the panel stands on: lighter away from it on the left and the right
		if (pos.x > 0.5f) bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(pos.x, disp.y), b, a, a, b);         // left
		if (p1.x < disp.x - 0.5f) bg->AddRectFilledMultiColor(ImVec2(p1.x, 0), ImVec2(disp.x, disp.y), a, b, b, a);  // right
		bg->AddRectFilled(ImVec2(pos.x, 0), ImVec2(p1.x, pos.y), a);                                             // top
		bg->AddRectFilled(ImVec2(pos.x, p1.y), ImVec2(p1.x, disp.y), a);                                         // bottom
	}

	bool InventoryWindow::BenchLocksPage()
	{
		return Game::TemperModel::GetSingleton()->Active() || Game::AlchemyModel::GetSingleton()->Active() || Game::EnchantModel::GetSingleton()->Active();
	}

	void InventoryWindow::RenderPageSwitch(Page a_page)
	{
		const float bw = 130.0f * Big();
		auto tab = [&](Page a_p, const char* a_label) {
			const bool act = a_page == a_p;
			if (act) Theme::PushActiveButtonStyle();
			if (ImGui::Button(a_label, ImVec2(bw, 30.0f * Big()))) page_ = a_p;
			if (act) Theme::PopActiveButtonStyle();
			ImGui::SameLine(0, 6);
		};
		if ((Game::CraftModel::GetSingleton()->HasBench() || Game::TemperModel::GetSingleton()->Active() || Game::AlchemyModel::GetSingleton()->Active() || Game::EnchantModel::GetSingleton()->Active())) tab(Page::Craft, Tr("Crafting", "Крафт"));
		if (!BenchLocksPage()) {
			tab(Page::Items, Tr("Items", "Предметы"));
			tab(Page::Magic, Tr("Magic  (P)", "Магия  (P)"));
		}
		ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 34.0f * Big());
		if (ImGui::Button("✕##magclose", ImVec2(34.0f * Big(), 30.0f * Big()))) InventoryMenu::RequestClose();
		ImGui::Spacing();
	}

	void InventoryWindow::RenderPopups()
	{
		auto* model = InventoryModel::GetSingleton();
		if (openCtx_) {
			ImGui::OpenPopup("##invctx");
			openCtx_ = false;
		}
		if (ImGui::BeginPopup("##invctx")) {
			if (const auto* it = FindItem(ctxId_)) {
				ImGui::TextColored(RarityColor(*it), "%s", it->name.c_str());
				ImGui::Separator();
				const bool consumable = it->category == InvCategory::Potions || it->category == InvCategory::Food ||
				                        it->category == InvCategory::Ingredients || it->category == InvCategory::Scrolls;
				if (it->category == InvCategory::Weapons) {
					if (ImGui::MenuItem(it->worn ? Tr("Unequip (right hand)", "Снять (правая рука)") : Tr("Equip in right hand", "Взять в правую руку"), "E")) model->Use(*it, false);
					if (!it->twoHanded && ImGui::MenuItem(it->wornLeft ? Tr("Unequip (left hand)", "Снять (левая рука)") : Tr("Equip in left hand", "Взять в левую руку"), "Q")) model->Use(*it, true);
				} else if (it->category == InvCategory::Books) {
					if (ImGui::MenuItem(Tr("Read", "Читать"), "E")) model->Use(*it, false);
				} else if (consumable) {
					if (ImGui::MenuItem(Tr("Use", "Использовать"), "E")) model->Use(*it, false);
				} else if (it->slot != EquipSlotKind::None || it->extraSlot) {
					if (ImGui::MenuItem((it->worn || it->wornLeft) ? Tr("Unequip", "Снять") : Tr("Equip", "Надеть"), "E")) model->Use(*it, false);
				}
				if (TransferMode() && !it->quest && model->IsBarter()) {
					const char* why = model->BarterBlock(*it, 1, false);
					ImGui::BeginDisabled(why != nullptr);
					if (ImGui::MenuItem(std::format("{}  ({})", Tr("Sell", "Продать"), it->price).c_str(), "T")) Store(*it, false);
					if (InventoryModel::BagCount(*it, false) > 1 && ImGui::MenuItem(Tr("Sell...", "Продать..."))) Store(*it, true);
					ImGui::EndDisabled();
					if (why) ImGui::TextColored(kStolen, "%s", why);
				} else if (TransferMode() && !it->quest) {
					if (ImGui::MenuItem(Tr("Store in the container", "Положить в контейнер"), "T")) Store(*it, false);
					if (InventoryModel::BagCount(*it, false) > 1 && ImGui::MenuItem(Tr("Store...", "Положить..."))) Store(*it, true);
				}
				if (ImGui::MenuItem(it->favorite ? Tr("Remove from favorites", "Убрать из избранного") : Tr("Add to favorites", "В избранное"), "F")) model->ToggleFavorite(*it);
				if (!it->quest && ImGui::MenuItem(IsJunk(*it) ? Tr("Not junk", "Не хлам") : Tr("Mark as junk", "Пометить как хлам"), "J")) ToggleJunk(*it);
				ImGui::BeginDisabled(it->quest);
				if (ImGui::MenuItem(Tr("Drop...", "Выбросить..."), "R")) AskDrop(*it);
				if (InventoryModel::BagCount(*it, false) > 1 && ImGui::MenuItem(Tr("Drop all", "Выбросить всё"))) model->Drop(*it, InventoryModel::BagCount(*it, false));
				ImGui::EndDisabled();
				if (ctxCell_ >= 0 && ctxCell_ < static_cast<int>(DollLayout::GetSingleton()->Cells().size())) {
					ImGui::Separator();
					if (ImGui::MenuItem(Tr("Edit the cell...", "Настроить ячейку..."))) {
						editIdx_ = ctxCell_;
						openCellMenu_ = true;
					}
				}
			} else {
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}

		if (openDrop_) {
			ImGui::OpenPopup("##invdrop");
			openDrop_ = false;
		}
		RenderQuantityPopup();
		RenderSettingsPopup();
	}

	// How many to take / store / drop: a small card in the inventory's own look (dark warm panel,
	// brass frame, the item's picture), centred over the panel. The modal dims the screen dark;
	// ImGui would otherwise draw a modal with WindowBg, which the inventory sets transparent.
	void InventoryWindow::RenderQuantityPopup()
	{
		auto* model = InventoryModel::GetSingleton();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowPos(ImVec2(panelPos_.x + panelSize_.x * 0.5f, panelPos_.y + panelSize_.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(std::min(420.0f * Big(), disp.x * 0.9f), 0.0f), ImGuiCond_Always);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.0f, 0.0f, 0.0f, 0.50f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		const bool open = ImGui::BeginPopupModal("##invdrop", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		                                                                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(3);
		if (!open) return;

		const bool     offer = qtyMode_ == QtyMode::OfferBuy || qtyMode_ == QtyMode::OfferSell;
		const InvItem* it = (qtyMode_ == QtyMode::Take || qtyMode_ == QtyMode::OfferBuy) ? FindContainerItem(dropId_) : FindItem(dropId_);
		if (!it) {
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}
		// Keys only count once every one of them was let go after the dialog opened: the E or Enter
		// that opened it (Shift+E, a drag released with a key held) must not confirm it at once.
		if (!qtyArmed_) {
			qtyArmed_ = !ImGui::IsKeyDown(ImGuiKey_E) && !ImGui::IsKeyDown(ImGuiKey_Enter) && !ImGui::IsKeyDown(ImGuiKey_KeypadEnter) &&
			            !ImGui::IsKeyDown(ImGuiKey_Escape) && !ImGui::IsKeyDown(ImGuiKey_Tab) && !ImGui::IsMouseDown(ImGuiMouseButton_Left);
		}
		const bool keys = qtyArmed_;
		auto*        dl = ImGui::GetWindowDrawList();
		const ImVec2 wp = ImGui::GetWindowPos();
		const ImVec2 ws = ImGui::GetWindowSize();
		// panel: the inventory's gradient, a brass frame and an inner shadow line
		dl->AddRectFilledMultiColor(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), SkinCol(MS().popupTop), SkinCol(MS().popupTop), SkinCol(MS().popupBottom), SkinCol(MS().popupBottom));
		dl->AddRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), Col(kFrame, 0.85f), 4.0f, 0, 1.2f);
		dl->AddRect(ImVec2(wp.x + 3, wp.y + 3), ImVec2(wp.x + ws.x - 3, wp.y + ws.y - 3), IM_COL32(0, 0, 0, 120), 3.0f);

		const int   maxN = std::max(1, std::min(dropMax_, it->count));
		const bool  barter = model->IsBarter() && qtyMode_ != QtyMode::Drop && !offer;
		const char* verb = offer ? Tr("Into the deal", "В сделку") : barter ? (qtyMode_ == QtyMode::Take ? Tr("Buy", "Купить") : Tr("Sell", "Продать"))
		                   : qtyMode_ == QtyMode::Take ? Tr("Take", "Взять") : qtyMode_ == QtyMode::Store ? Tr("Store", "Положить") : Tr("Drop", "Выбросить");
		dropCount_ = std::clamp(dropCount_, 1, maxN);

		// header: picture, verb, name, weight/value of the chosen amount
		const float  pic = 64.0f;
		const ImVec2 c0 = ImGui::GetCursorScreenPos();
		dl->AddRectFilledMultiColor(c0, ImVec2(c0.x + pic, c0.y + pic), SkinCol(MS().cellTop), SkinCol(MS().cellTop), SkinBottom(MS().cellTop, MS().cellBottom), SkinBottom(MS().cellTop, MS().cellBottom));
		dl->AddRect(c0, ImVec2(c0.x + pic, c0.y + pic), it->enchanted || it->quest ? Col(RarityColor(*it), 0.9f) : Col(kFrame, 0.7f), 3.0f);
		DrawItemImage(dl, *it, ImVec2(c0.x + 4, c0.y + 4), ImVec2(c0.x + pic - 4, c0.y + pic - 4), 1.0f, false);
		ImGui::Dummy(ImVec2(pic, pic));
		ImGui::SameLine(0, 12);
		ImGui::BeginGroup();
		ImGui::TextColored(kGoldText, "%s", verb);
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ws.x - pic - 50.0f);
		ImGui::TextColored(it->enchanted || it->quest ? RarityColor(*it) : Theme::kText, "%s", it->name.c_str());
		ImGui::PopTextWrapPos();
		ImGui::TextColored(Theme::kMuted, "%s %.1f   %s %d", Tr("Weight", "Вес"), it->weight * dropCount_, Tr("Value", "Цена"), it->value * dropCount_);
		const char* barterWhy = barter ? model->BarterBlock(*it, dropCount_, qtyMode_ == QtyMode::Take) : nullptr;
		if (barter) {
			const std::int32_t total = qtyMode_ == QtyMode::Take ? InventoryModel::BuyTotal(*it, dropCount_) : InventoryModel::SellTotal(*it, dropCount_);
			ImGui::TextColored(barterWhy ? kStolen : kGoldText, "%s: %d", qtyMode_ == QtyMode::Take ? Tr("You pay", "Вы платите") : Tr("You get", "Вы получаете"), total);
			if (barterWhy) ImGui::TextColored(kStolen, "%s", barterWhy);
		}
		ImGui::EndGroup();
		ImGui::Dummy(ImVec2(0, 6));

		// amount: - [slider] +, big number, quick picks
		const float bw = 32.0f * Big();
		const float sw = ImGui::GetContentRegionAvail().x - (bw + ImGui::GetStyle().ItemSpacing.x) * 2.0f;
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.09f, 0.08f, 0.07f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_SliderGrab, kGoldText);
		ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(1.0f, 0.86f, 0.56f, 1.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.0f);
		if (ImGui::Button("-##qtym", ImVec2(bw, 0)) || (keys && (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_A)))) dropCount_ = std::max(1, dropCount_ - (ImGui::GetIO().KeyShift ? 10 : 1));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(sw);
		{
			// an integer slider makes its handle as wide as one step (nearly the whole bar for a few):
			// a float slider keeps the handle thin
			float v = static_cast<float>(dropCount_);
			ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 8.0f);
			if (ImGui::SliderFloat("##dropcnt", &v, 1.0f, static_cast<float>(std::max(2, maxN)), "%.0f")) dropCount_ = std::clamp(static_cast<int>(std::lround(v)), 1, maxN);
			ImGui::PopStyleVar();
		}
		if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) dropCount_ = std::clamp(dropCount_ + static_cast<int>(ImGui::GetIO().MouseWheel), 1, maxN);
		ImGui::SameLine();
		if (ImGui::Button("+##qtyp", ImVec2(bw, 0)) || (keys && (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_D)))) dropCount_ = std::min(maxN, dropCount_ + (ImGui::GetIO().KeyShift ? 10 : 1));
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(3);
		dropCount_ = std::clamp(dropCount_, 1, maxN);

		{
			const float  third = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f;
			const struct { const char* label; int n; } picks[] = { { "1", 1 }, { Tr("Half", "Половина"), std::max(1, maxN / 2) }, { Tr("All", "Все"), maxN } };
			for (int i = 0; i < 3; ++i) {
				if (i) ImGui::SameLine();
				const bool on = dropCount_ == picks[i].n;
				if (on) Theme::PushActiveButtonStyle();
				if (ImGui::Button(std::format("{}##qpick{}", picks[i].label, i).c_str(), ImVec2(third, 0))) dropCount_ = picks[i].n;
				if (on) Theme::PopActiveButtonStyle();
			}
		}
		ImGui::Dummy(ImVec2(0, 4));
		dl->AddLine(ImVec2(wp.x + 12, ImGui::GetCursorScreenPos().y), ImVec2(wp.x + ws.x - 12, ImGui::GetCursorScreenPos().y), Col(kFrame, 0.40f));
		ImGui::Dummy(ImVec2(0, 4));

		const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		ImGui::PushStyleColor(ImGuiCol_Button, kTabActive);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::kSelectHover);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::kSelect);
		ImGui::BeginDisabled(barterWhy != nullptr);
		const bool confirm = (ImGui::Button(std::format("{} ({})##qok", verb, dropCount_).c_str(), ImVec2(half, 30.0f * Big())) ||
		                      (keys && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) || ImGui::IsKeyPressed(ImGuiKey_E, false)))) &&
		                     barterWhy == nullptr;
		ImGui::EndDisabled();
		ImGui::PopStyleColor(3);
		ImGui::SameLine();
		const bool cancel = ImGui::Button(std::format("{}##qcancel", Tr("Cancel", "Отмена")).c_str(), ImVec2(half, 30.0f * Big())) ||
		                    (keys && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_Tab, false)));
		if (confirm) {
			if (qtyMode_ == QtyMode::OfferBuy) AddToOffer(*it, Src::Container, dropCount_);
			else if (qtyMode_ == QtyMode::OfferSell) AddToOffer(*it, Src::Bag, dropCount_);
			else if (qtyMode_ == QtyMode::Take) model->TakeFromContainer(*it, dropCount_);
			else if (qtyMode_ == QtyMode::Store) model->StoreInContainer(*it, dropCount_);
			else {
				model->Drop(*it, dropCount_);
				RE::PlaySound("ITMGenericDown");
			}
			ImGui::CloseCurrentPopup();
		} else if (cancel) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	InventoryWindow::BagCols InventoryWindow::BagColumns(float a_availW) const
	{
		BagCols c;
		c.side = std::floor(std::clamp(a_availW * 0.24f, 200.0f, 320.0f));
		c.bag = std::floor(a_availW * 0.40f);
		c.doll = std::floor(a_availW - c.side - c.bag - 24.0f);
		const float cell = std::round(cellSize_);
		c.fits = c.bag >= 4.0f * (cell + 3.0f) + 24.0f && c.doll >= 260.0f;
		return c;
	}

	void InventoryWindow::RenderInventorySide(const Game::InvSnapshot& a_snap, const InvItem* a_focus, bool a_withContainer, float a_dt)
	{
		const float availW = ImGui::GetContentRegionAvail().x;
		const float availH = ImGui::GetContentRegionAvail().y;
		const float sp = ImGui::GetStyle().ItemSpacing.y;

		if (bagLayout_ != 0) {
			// the bag as a column beside the character: stats | doll | bag, or bag | doll | stats
			const auto  cols = BagColumns(availW);
			const bool  bagLeft = bagLayout_ == 2;
			auto        side = [&]() {
				if (a_withContainer) RenderContainerColumn(cols.side, availH);
				else RenderCharacterColumn(a_snap, a_focus, cols.side, availH);
			};
			auto bag = [&]() {
				ImGui::BeginChild("##invbag", ImVec2(cols.bag, availH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
				RenderTabs(a_snap, true);
				const float footerH = std::floor(26.0f * Big());
				const float gridH = ImGui::GetContentRegionAvail().y - footerH - sp;
				RenderGrid(std::max(gridH + (MS().showFooter ? 0.0f : footerH), 60.0f));
				if (MS().showFooter) RenderFooter(a_snap);
				ImGui::EndChild();
			};
			auto rec = [&](InvBlock a_b) {
				const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
				autoRects_[static_cast<int>(a_b)] = ImVec4(mn.x, mn.y, mx.x, mx.y);
			};
			dollTall_ = true;
			if (bagLeft) { bag(); rec(InvBlock::Bag); } else { side(); rec(InvBlock::Stats); }
			ImGui::SameLine(0, 12);
			RenderPaperDoll(a_focus, cols.doll, availH, a_dt);
			rec(InvBlock::Doll);
			ImGui::SameLine(0, 12);
			if (bagLeft) { side(); rec(InvBlock::Stats); } else { bag(); rec(InvBlock::Bag); }
			dollTall_ = false;
			return;
		}

		const float topH = std::floor(availH * 0.54f);
		const float colW = std::floor(std::clamp(availW * 0.31f, 200.0f, 330.0f * Big()));

		auto rec = [&](InvBlock a_b) {
			const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
			autoRects_[static_cast<int>(a_b)] = ImVec4(mn.x, mn.y, mx.x, mx.y);
		};
		if (a_withContainer) {
			// the container is rescanned on the game thread (InventoryMenu::AdvanceMovie), not while drawing
			RenderContainerColumn(colW, topH);
		} else {
			RenderCharacterColumn(a_snap, a_focus, colW, topH);
		}
		rec(InvBlock::Stats);
		ImGui::SameLine(0, 12);
		RenderPaperDoll(a_focus, 0.0f, topH, a_dt);
		rec(InvBlock::Doll);

		{
			auto*        dl = ImGui::GetWindowDrawList();
			const ImVec2 p = ImGui::GetCursorScreenPos();
			HLine(dl, p.x, p.x + availW, p.y + 2);
			ImGui::Dummy(ImVec2(availW, 6));
		}
		const ImVec2 bag0 = ImGui::GetCursorScreenPos();
		RenderTabs(a_snap);
		const float footerH = std::floor(26.0f * Big());
		const float gridH = ImGui::GetContentRegionAvail().y - footerH - sp;
		RenderGrid(std::max(gridH + (MS().showFooter ? 0.0f : footerH), 60.0f));
		if (MS().showFooter) RenderFooter(a_snap);
		autoRects_[static_cast<int>(InvBlock::Bag)] = ImVec4(bag0.x, bag0.y, bag0.x + availW, ImGui::GetCursorScreenPos().y);
	}

	void InventoryWindow::Render(float a_dt)
	{
		const SkinScope colours;
		pulse_ += a_dt;
		{
			// the grids' cells: the layout in use, else [Inventory]; Ctrl + the wheel changed them a moment ago: saved now
			auto* lays = InventoryLayouts::GetSingleton();
			contCellCfg_ = lays->GridSize(InvGrid::Container);
			quickCellCfg_ = lays->GridSize(InvGrid::Quick);
			dollCellCfg_ = std::clamp(lays->GridSize(InvGrid::Doll), 0.6f, 1.0f);
			if (cellSaveAt_ > 0.0 && ImGui::GetTime() >= cellSaveAt_) FlushCellSizes();
			bagWheeled_ = false;
		}
		auto*       model = InventoryModel::GetSingleton();
		const auto& snap = model->Get();
		RebuildView(snap);
		lastHoveredId_ = hoveredId_;
		hoveredId_ = 0;
		BeginSelectionFrame();

		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		if (const Page now = page_.load(); now != lastPage_) {
			lastPage_ = now;
			API::EmitUiEvent(EleriumAPI::UiEventType::PageChanged, 0, -1, static_cast<std::int32_t>(now));
		}
		if (page_.load() == Page::Tween || page_.load() == Page::SleepWait) {
			// these panels have no fields or menus of their own: Esc / Tab / I always close them
			wantsText_ = false;
			popupOpen_ = false;
			if (page_.load() == Page::Tween) TweenWindow::GetSingleton()->Render(a_dt);
			else SleepWaitWindow::GetSingleton()->Render(a_dt);
			return;
		}
		if (page_.load() == Page::Favorites && !TransferMode()) {
			RenderFavorites();
			return;
		}
		if (TradeDeal()) {
			RenderTrade(a_dt);
			return;
		}

		// A tall character sheet docked to the right edge of the screen. In the loot window the
		// container gets its own pane on the left of the same panel.
		Page pg = TransferMode() ? Page::Items : page_.load();
		if (pg == Page::Craft && !(Game::CraftModel::GetSingleton()->HasBench() || Game::TemperModel::GetSingleton()->Active() || Game::AlchemyModel::GetSingleton()->Active() || Game::EnchantModel::GetSingleton()->Active())) pg = Page::Items;
		// over a hidden vanilla tempering / alchemy menu the crafting page is the only one: that menu holds the
		// player's inventory entries by pointer, and an item dropped, eaten or equipped from the bag meanwhile
		// left it pointing at freed memory (a crash on its next refresh or on Improve / Create)
		if (BenchLocksPage()) {
			pg = Page::Craft;
			if (page_.load() != Page::Craft) page_ = Page::Craft;
		}
		if (startLayoutEdit_) {
			startLayoutEdit_ = false;
			StartLayoutEdit();
		}
		if (const InvLayout* lay = layoutEdit_ ? &editLayout_ : InventoryLayouts::GetSingleton()->Active(); lay && pg != Page::Craft) {
			RenderBlocks(snap, pg, a_dt, *lay);
			if (layoutEdit_) RenderLayoutEditor();
			else RenderTopMenu();
			// the editor's fields and menus come after the blocks: typing a name there must not close the window
			wantsText_ = wantsText_ || ImGui::GetIO().WantTextInput;
			popupOpen_ = popupOpen_ || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
			return;
		}
		if (layoutEdit_) EndLayoutEdit(false);  // a page without blocks (crafting) came up
		// magic stands where a container's pane stands, on the left of the bag
		const bool   magicPane = pg == Page::Magic;
		const bool   split = (TransferMode() && Core::ConfigManager::GetSingleton()->Get().lootSplitWindow) || magicPane;
		const auto   look = Core::ConfigManager::GetSingleton()->Get();
		const float  h = std::floor(disp.y * std::clamp(look.inventoryPanelHeight, 0.6f, 1.0f));
		const float  widthK = std::clamp(look.inventoryPanelWidth, 0.7f, 1.4f);
		float        invW = std::floor(std::clamp(h * 0.88f * widthK, std::min(560.0f, disp.x * 0.96f), disp.x * 0.80f));
		const float  margin = std::floor(disp.x * 0.025f);
		float        lootW = 0.0f;
		if (split) lootW = std::floor(std::clamp(disp.x * std::clamp(look.inventorySidePane, 0.18f, 0.40f), 300.0f, 760.0f));
		// the bag as a column beside the character makes the panel wider; with the loot / magic pane the
		// columns squeeze into what is left. Too narrow for a bag of four cells: the bag goes below again.
		bagLayout_ = std::clamp(look.inventoryBagLayout, 0, 2);
		if (bagLayout_ != 0) {
			const float roomW = disp.x - margin * 2.0f - (lootW > 0.0f ? lootW + 28.0f : 0.0f);
			const float tallW = std::floor(std::min(h * 1.5f * widthK, roomW));
			if (BagColumns(tallW - 28.0f).fits) invW = tallW;
			else bagLayout_ = 0;
		}
		if (split) {
			lootW = std::min(lootW, disp.x - invW - margin * 2.0f - 28.0f);
			if (lootW < 240.0f) lootW = 0.0f;  // screen too narrow: fall back to the compact column
		}
		const float  w = invW + (lootW > 0.0f ? lootW + 28.0f : 0.0f);
		const float  px = look.inventoryPanelSide == 2 ? margin : look.inventoryPanelSide == 1 ? std::floor((disp.x - w) * 0.5f) : disp.x - w - margin;
		const ImVec2 pos(px, std::floor((disp.y - h) * 0.5f));
		ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
		// The panel background is drawn by DrawPanelBackground (it can leave the stage open).
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(kFrame.x, kFrame.y, kFrame.z, 0.55f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 3.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 14));
		constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		                                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
		                                    ImGuiWindowFlags_NoScrollWithMouse;
		panelPos_ = pos;
		panelSize_ = ImVec2(w, h);
		panelRects_.assign(1, ImVec4(pos.x, pos.y, pos.x + w, pos.y + h));
		autoRects_[static_cast<int>(InvBlock::Side)] = ImVec4(0, 0, 0, 0);
		DimWorldAround(pos, ImVec2(w, h));
		const bool magic = pg == Page::Craft;  // a page that covers the whole panel
		if (magic) stageHole_ = false;  // the page covers the stage
		const bool began = ImGui::Begin("##EleriumInventory", nullptr, kFlags);
		const float fontScale = std::clamp(look.inventoryFontScale, 0.8f, 1.3f);
		const bool  scaled = began && std::abs(fontScale - 1.0f) > 0.01f;
		if (scaled) ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * fontScale);
		if (began) {
			DrawPanelBackground(pos, ImVec2(w, h));
			// P flips between the bag and magic (not while typing)
			if (!ImGui::GetIO().WantTextInput && !TransferMode() && !BenchLocksPage() && ImGui::IsKeyPressed(ImGuiKey_P, false)) {
				page_ = pg == Page::Magic ? Page::Items : Page::Magic;
			}
		}
		if (began && magic) {
			RenderPageSwitch(pg);
			CraftWindow::GetSingleton()->RenderPage(a_dt);
			RenderPopups();
			wantsText_ = ImGui::GetIO().WantTextInput;
			popupOpen_ = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
			if (scaled) ImGui::PopFont();
			ImGui::End();
			ImGui::PopStyleVar(4);
			ImGui::PopStyleColor(3);
			return;
		}
		if (began) {
			if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) focusSearch_ = true;
			const InvItem* focus = ResolveFocus(a_dt);

			if (lootW > 0.0f) {
				const float  availH = ImGui::GetContentRegionAvail().y;
				const ImVec2 side0 = ImGui::GetCursorScreenPos();
				autoRects_[static_cast<int>(InvBlock::Side)] = ImVec4(side0.x, side0.y, side0.x + lootW, side0.y + availH);
				if (magicPane) {
					bool close = false;
					MagicWindow::GetSingleton()->RenderPane(lootW, availH, close);
					if (close) page_ = Page::Items;
				} else {
					RenderContainerColumn(lootW, availH, true);
				}
				ImGui::SameLine(0, 14);
				{
					auto*        dl = ImGui::GetWindowDrawList();
					const ImVec2 p = ImGui::GetCursorScreenPos();
					dl->AddLine(ImVec2(p.x - 7, p.y + 4), ImVec2(p.x - 7, p.y + availH - 4), Col(kFrame, 0.45f), 1.0f);
				}
				constexpr ImGuiWindowFlags kSide = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
				ImGui::BeginChild("##invside", ImVec2(0, availH), ImGuiChildFlags_None, kSide);
				RenderInventorySide(snap, focus, false, a_dt);
				ImGui::EndChild();
			} else {
				RenderInventorySide(snap, focus, TransferMode(), a_dt);
			}
			RenderPopups();
			wantsText_ = ImGui::GetIO().WantTextInput;
			popupOpen_ = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		}
		if (scaled) ImGui::PopFont();
		ImGui::End();
		ImGui::PopStyleVar(4);
		ImGui::PopStyleColor(3);
		HandleDropOutside(pos, ImVec2(w, h));
		if (skinEditor_) {
			RenderSkinEditor();
			wantsText_ = wantsText_ || ImGui::GetIO().WantTextInput;
			popupOpen_ = popupOpen_ || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		}
		RenderTopMenu();
	}

	void InventoryWindow::RenderSkinEditor()
	{
		// beside the panel, on the side with room, so the window stays in view while it changes
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float  ew = std::min(420.0f, std::max(300.0f, disp.x * 0.24f));
		const bool   left = panelPos_.x > disp.x - (panelPos_.x + panelSize_.x);
		const float  ex = left ? std::max(8.0f, panelPos_.x - ew - 12.0f) : std::min(disp.x - ew - 8.0f, panelPos_.x + panelSize_.x + 12.0f);
		ImGui::SetNextWindowPos(ImVec2(ex, panelPos_.y), ImGuiCond_Appearing);
		ImGui::SetNextWindowSize(ImVec2(ew, panelSize_.y), ImGuiCond_Appearing);
		bool open = true;
		if (ImGui::Begin(Tr("Window skin###EleriumMenuSkin", "Скин окна###EleriumMenuSkin"), &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
			MenuSkinManager::GetSingleton()->DrawEditor();
		}
		ImGui::End();
		if (!open) skinEditor_ = false;
	}

	// Let go of a dragged item outside the panel: it is thrown out into the world, as in STALKER.
	// Several copies ask how many. Items dragged out of a container just go back.
	void InventoryWindow::HandleDropOutside(ImVec2 a_pos, ImVec2 a_size)
	{
		const auto* drag = PeekDrag();
		if (!drag) return;
		const ImVec2 m = ImGui::GetIO().MousePos;
		bool         outside = m.x < a_pos.x || m.y < a_pos.y || m.x > a_pos.x + a_size.x || m.y > a_pos.y + a_size.y;
		if (!panelRects_.empty()) {  // the blocks of a hand-made layout: outside all of them
			bool inAny = false;
			for (const auto& r : panelRects_) inAny |= m.x >= r.x && m.y >= r.y && m.x <= r.z && m.y <= r.w;
			outside = !inAny;
		}
		const Src    src = static_cast<Src>(drag->src);
		if (!outside || src == Src::Container) return;
		const InvItem* it = FindItem(drag->id);
		if (!it) return;

		// a hint by the cursor while it is out there
		auto*        fg = ImGui::GetForegroundDrawList();
		const char*  lbl = it->quest ? Tr("Quest item: can't be dropped", "Квестовый предмет: нельзя выбросить") : Tr("Release to drop", "Отпустите - выбросить");
		const ImVec2 ts = ImGui::CalcTextSize(lbl);
		const ImVec2 p(m.x + 18, m.y + 22);
		fg->AddRectFilled(ImVec2(p.x - 8, p.y - 5), ImVec2(p.x + ts.x + 8, p.y + ts.y + 5), SkinDark(16, 12, 10, 230), 3.0f);
		fg->AddRect(ImVec2(p.x - 8, p.y - 5), ImVec2(p.x + ts.x + 8, p.y + ts.y + 5), Col(it->quest ? Theme::kMuted : Theme::kBad, 0.9f), 3.0f, 0, 1.2f);
		fg->AddText(p, Col(it->quest ? Theme::kMuted : Theme::kBad), lbl);

		if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !it->quest) {
			const InvItem copy = *it;
			ImGui::ClearDragDrop();
			AskDrop(copy);
		}
	}
}
