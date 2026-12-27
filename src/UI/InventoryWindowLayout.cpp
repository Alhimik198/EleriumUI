#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"

namespace Elerium::UI
{
	// ------------------------------------------------------------------ the window as blocks
	// A hand-made layout (InventoryLayouts/<name>.json): the stats, the character, the bag and the loot /
	// magic pane each in a window of its own where the layout puts it. The panels are drawn behind them
	// (one round them all, or one each); the stage stays open for the character.
	void InventoryWindow::RenderBlocks(const Game::InvSnapshot& a_snap, Page a_pg, float a_dt, const InvLayout& a_l)
	{
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const bool   transfer = TransferMode();
		const bool   magicPage = a_pg == Page::Magic;
		auto         px = [&](const InvBlockRect& r) {
			return ImVec4(std::floor(r.x * disp.x), std::floor(r.y * disp.y), std::floor((r.x + r.w) * disp.x), std::floor((r.y + r.h) * disp.y));
		};
		// --- the panels' tabs: what each holds, which one shows
		const std::uint8_t tb[2] = { a_l.Tabs(0), a_l.Tabs(1) };
		const bool         onDemand = a_l.sideOnDemand;
		auto holder = [&](InvTab t) { return (tb[0] & TabBit(t)) ? 0 : (tb[1] & TabBit(t)) ? 1 : -1; };
		auto avail = [&](int b, InvTab t) {
			if (!(tb[b] & TabBit(t))) return false;
			if (t == InvTab::Loot) return transfer;
			if (t == InvTab::Souls && !SoulsAvailable()) return false;
			if (b == 1 && onDemand) return t == InvTab::Magic && magicPage;  // only while called
			return true;
		};
		auto firstAvail = [&](int b) {
			for (int i = 0; i < static_cast<int>(InvTab::COUNT); ++i) {
				if (avail(b, static_cast<InvTab>(i))) return static_cast<InvTab>(i);
			}
			return InvTab::COUNT;
		};
		if (transfer != wasTransfer_) {  // looting starts: its tab comes up; ends: the one before
			if (const int h = holder(InvTab::Loot); h >= 0) {
				if (transfer) {
					if (blockTab_[h] != InvTab::Loot) prevTab_[h] = blockTab_[h];
					blockTab_[h] = InvTab::Loot;
				} else if (blockTab_[h] == InvTab::Loot) {
					blockTab_[h] = prevTab_[h];
				}
			}
			wasTransfer_ = transfer;
		}
		if (magicPage != wasMagicPage_) {  // P or the bag's magic button
			if (const int h = holder(InvTab::Magic); h >= 0) {
				if (magicPage) {
					if (blockTab_[h] != InvTab::Magic) prevTab_[h] = blockTab_[h];
					blockTab_[h] = InvTab::Magic;
				} else if (blockTab_[h] == InvTab::Magic) {
					blockTab_[h] = prevTab_[h];
				}
			}
			wasMagicPage_ = magicPage;
		}
		std::uint8_t shownTabs[2]{ 0, 0 };
		for (int b = 0; b < 2; ++b) {
			for (int i = 0; i < static_cast<int>(InvTab::COUNT); ++i) {
				if (avail(b, static_cast<InvTab>(i))) shownTabs[b] |= TabBit(static_cast<InvTab>(i));
			}
			if (!avail(b, blockTab_[b])) {
				const InvTab f = firstAvail(b);
				if (f != InvTab::COUNT) blockTab_[b] = f;
			}
		}

		struct Placed
		{
			InvBlock b;
			ImVec4   r;
		};
		std::vector<Placed> blocks;
		const auto&         st = a_l.At(InvBlock::Stats);
		if (st.visible && shownTabs[0]) blocks.push_back({ InvBlock::Stats, px(st) });
		blocks.push_back({ InvBlock::Doll, px(a_l.At(InvBlock::Doll)) });
		blocks.push_back({ InvBlock::Bag, px(a_l.At(InvBlock::Bag)) });
		if (shownTabs[1]) blocks.push_back({ InvBlock::Side, px(a_l.At(InvBlock::Side)) });

		ImVec4 bb(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
		panelRects_.clear();
		for (const auto& p : blocks) {
			bb = ImVec4(std::min(bb.x, p.r.x), std::min(bb.y, p.r.y), std::max(bb.z, p.r.z), std::max(bb.w, p.r.w));
			panelRects_.push_back(p.r);
		}
		panelPos_ = ImVec2(bb.x, bb.y);
		panelSize_ = ImVec2(bb.z - bb.x, bb.w - bb.y);
		DimWorldAround(panelPos_, panelSize_);

		// the panels, behind every block's window
		{
			const auto  look = Core::ConfigManager::GetSingleton()->Get();
			auto*       bg = ImGui::GetBackgroundDrawList();
			const ImU32 panel = SkinCol(MS().panelBg, std::clamp(look.inventoryPanelOpacity, 0.3f, 1.0f));
			const int   dimA = static_cast<int>(170 * std::clamp(look.inventoryWorldDimAround, 0.0f, 1.0f) / 0.67f);
			const ImU32 dimFull = IM_COL32(0, 0, 0, std::clamp(dimA, 0, 255));
			const ImU32 dimFar = IM_COL32(0, 0, 0, std::clamp(dimA / 4, 0, 255));
			const ImVec2 p0(bb.x, bb.y), p1(bb.z, bb.w);
			bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(p0.x, disp.y), dimFar, dimFull, dimFull, dimFar);
			bg->AddRectFilled(ImVec2(p0.x, 0), ImVec2(p1.x, p0.y), dimFull);
			bg->AddRectFilled(ImVec2(p0.x, p1.y), ImVec2(p1.x, disp.y), dimFull);
			bg->AddRectFilledMultiColor(ImVec2(p1.x, 0), ImVec2(disp.x, disp.y), dimFull, dimFar, dimFar, dimFull);
			if (a_l.joined) {
				PanelWithHole(bg, p0, p1, panel, 4.0f);
				bg->AddRect(p0, p1, Col(kFrame, 0.55f), 4.0f, 0, 1.0f);
			} else {
				PanelWithHole(bg, p0, p1, dimFull, 0.0f);  // between the blocks
				for (const auto& p : blocks) {
					const ImVec2 a(p.r.x, p.r.y), b(p.r.z, p.r.w);
					PanelWithHole(bg, a, b, panel, 4.0f);
					bg->AddRect(a, b, Col(kFrame, 0.55f), 4.0f, 0, 1.0f);
				}
			}
		}

		const auto  look = Core::ConfigManager::GetSingleton()->Get();
		const float fontScale = a_l.font > 0.0f ? std::clamp(a_l.font, 0.7f, 1.4f) : std::clamp(look.inventoryFontScale, 0.8f, 1.3f);
		const bool  scaled = std::abs(fontScale - 1.0f) > 0.01f;
		// a layout with cells of its own: the bag draws with them this frame (the bag's menu changes them)
		const float layCell = a_l.cell;
		const float ownCell = cellSize_;
		inBlocks_ = true;
		if (layCell > 0.0f) cellSize_ = layCell;
		ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
		                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
		                         ImGuiWindowFlags_NoBackground;
		if (layoutEdit_) flags |= ImGuiWindowFlags_NoInputs;  // the editor takes the mouse
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 3.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 12));

		if (!ImGui::GetIO().WantTextInput && !TransferMode() && !layoutEdit_ && ImGui::IsKeyPressed(ImGuiKey_P, false)) {
			page_ = a_pg == Page::Magic ? Page::Items : Page::Magic;
		}
		if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) focusSearch_ = true;
		const InvItem* focus = ResolveFocus(a_dt);
		bool           wantText = false, popup = false;
		for (const auto& p : blocks) {
			ImGui::SetNextWindowPos(ImVec2(p.r.x, p.r.y), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(p.r.z - p.r.x, p.r.w - p.r.y), ImGuiCond_Always);
			char id[48];
			std::snprintf(id, sizeof(id), "##EleriumInvBlock%d", static_cast<int>(p.b));
			if (ImGui::Begin(id, nullptr, flags)) {
				if (scaled) ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * fontScale);
				const float aw = ImGui::GetContentRegionAvail().x;
				const float ah = ImGui::GetContentRegionAvail().y;
				switch (p.b) {
				case InvBlock::Stats:
				case InvBlock::Side:
					{
						const int    bi = p.b == InvBlock::Stats ? 0 : 1;
						const float  th = RenderPanelTabs(bi, shownTabs[bi], aw);
						const float  ch = std::max(40.0f, ah - th);
						switch (blockTab_[bi]) {
						case InvTab::Magic:
							{
								bool close = false;
								MagicWindow::GetSingleton()->RenderPane(aw, ch, close);
								if (close) page_ = Page::Items;
							}
							break;
						case InvTab::Effects:
							MagicWindow::GetSingleton()->RenderEffectsPane(ch);
							break;
						case InvTab::Loadouts:
							RenderLoadoutsPane(aw, ch);
							break;
						case InvTab::Loot:
							RenderContainerColumn(aw, ch, true);
							break;
						case InvTab::Souls:
							RenderSoulsPane(aw, ch);
							break;
						default:
							RenderCharacterColumn(a_snap, focus, aw, ch);
							break;
						}
						popup = popup || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
					}
					break;
				case InvBlock::Doll:
					dollTall_ = true;
					RenderPaperDoll(focus, aw, ah, a_dt);
					dollTall_ = false;
					break;
				case InvBlock::Bag:
					{
						const float sp = ImGui::GetStyle().ItemSpacing.y;
						RenderTabs(a_snap, aw < 700.0f * Big());
						const float footerH = std::floor(26.0f * Big());
						const float gridH = ImGui::GetContentRegionAvail().y - footerH - sp;
						RenderGrid(std::max(gridH + (MS().showFooter ? 0.0f : footerH), 60.0f));
						if (MS().showFooter) RenderFooter(a_snap);
						RenderPopups();
						popup = popup || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
					}
					break;
				default:
					break;
				}
				wantText = wantText || ImGui::GetIO().WantTextInput;
				if (scaled) ImGui::PopFont();
			}
			ImGui::End();
		}
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor();
		inBlocks_ = false;
		if (bagReset_) {  // Ctrl + the middle button over the bag: the layout's own size dropped
			InvLayout c = a_l;
			c.cell = c.cellDef;  // as the layout came
			InventoryLayouts::GetSingleton()->SetActiveCopy(c);
			layCellDirty_ = true;
			bagReset_ = bagWheeled_ = false;
			cellSize_ = ownCell;
		}
		// the bag's cells changed in a layout (the wheel, the sort menu): the layout keeps them as its own
		else if (layCell > 0.0f || bagWheeled_) {
			if (!layoutEdit_ && std::abs(cellSize_ - (layCell > 0.0f ? layCell : ownCell)) > 0.01f) {
				InvLayout c = a_l;  // a_l may be the cached copy itself
				c.cell = std::round(cellSize_);
				InventoryLayouts::GetSingleton()->SetActiveCopy(c);
				layCellDirty_ = true;
				QueueCellSave();
			}
			cellSize_ = ownCell;
		}
		bagWheeled_ = false;
		wantsText_ = wantText;
		popupOpen_ = popup;
		if (!layoutEdit_) HandleDropOutside(panelPos_, panelSize_);
		if (skinEditor_) {
			RenderSkinEditor();
			wantsText_ = wantsText_ || ImGui::GetIO().WantTextInput;
			popupOpen_ = popupOpen_ || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		}
	}

	// The tab strip on top of a panel block: one tab per page it shows (none when it shows one).
	float InventoryWindow::RenderPanelTabs(int a_block, std::uint8_t a_shown, float a_width)
	{
		int n = 0;
		for (int i = 0; i < static_cast<int>(InvTab::COUNT); ++i) n += (a_shown & TabBit(static_cast<InvTab>(i))) ? 1 : 0;
		if (n <= 1) return 0.0f;
		auto*        dl = ImGui::GetWindowDrawList();
		const float  h = std::round(ImGui::GetFontSize() + 14.0f);
		const ImVec2 o = ImGui::GetCursorScreenPos();
		const float  w = std::floor(a_width / static_cast<float>(n));
		int          k = 0;
		for (int i = 0; i < static_cast<int>(InvTab::COUNT); ++i) {
			const auto t = static_cast<InvTab>(i);
			if (!(a_shown & TabBit(t))) continue;
			const ImVec2 p0(o.x + w * static_cast<float>(k), o.y);
			const ImVec2 p1(k == n - 1 ? o.x + a_width : p0.x + w, o.y + h);
			++k;
			ImGui::SetCursorScreenPos(p0);
			ImGui::PushID(a_block * 16 + i);
			const bool clicked = ImGui::InvisibleButton("##ptab", ImVec2(p1.x - p0.x, h));
			const bool hov = ImGui::IsItemHovered();
			ImGui::PopID();
			const bool act = blockTab_[a_block] == t;
			dl->AddRectFilled(ImVec2(p0.x + 1, p0.y), ImVec2(p1.x - 1, p1.y), Col(MS().tabEdge, act ? 0.20f : hov ? 0.10f : 0.04f), 3.0f, ImDrawFlags_RoundCornersTop);
			if (act) dl->AddLine(ImVec2(p0.x + 4, p1.y - 1), ImVec2(p1.x - 4, p1.y - 1), Col(MS().tabEdge, 0.95f), 2.0f);
			const char*  lbl = InventoryLayouts::TabName(t);
			const ImVec2 ts = ImGui::CalcTextSize(lbl);
			dl->PushClipRect(p0, p1, true);
			dl->AddText(ImVec2(std::floor((p0.x + p1.x - ts.x) * 0.5f), std::floor((p0.y + p1.y - ts.y) * 0.5f)),
				act ? Col(kGoldText) : SkinCol(MS().label, hov ? 1.0f : 0.8f), lbl);
			dl->PopClipRect();
			if (t == InvTab::Souls && !act && SoulsNewCount() > 0) {  // a new soul in the bestiary
				dl->AddCircleFilled(ImVec2(std::floor((p0.x + p1.x + ts.x) * 0.5f) + 7.0f, p0.y + 7.0f), 3.5f, Col(kGoldText));
			}
			if (t == InvTab::Magic && hov) ImGui::SetTooltip("%s", Tr("Magic  (P)", "Магия  (P)"));
			if (clicked && !act) {
				const InvTab old = blockTab_[a_block];
				blockTab_[a_block] = t;
				if (t == InvTab::Magic) {
					page_ = Page::Magic;
					wasMagicPage_ = true;
				} else if (old == InvTab::Magic) {
					page_ = Page::Items;
					wasMagicPage_ = false;
				}
			}
		}
		dl->AddLine(ImVec2(o.x, o.y + h), ImVec2(o.x + a_width, o.y + h), Col(kFrame, 0.5f), 1.0f);
		ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + h + 6.0f));
		return h + 6.0f;
	}

	std::vector<InvTab> InventoryWindow::ShownTabs() const
	{
		std::vector<InvTab> out;
		const auto*         l = InventoryLayouts::GetSingleton()->Active();
		if (!l || page_.load() > Page::Magic) return out;
		for (int b = 0; b < 2; ++b) {
			const bool there = b == 0 ? l->At(InvBlock::Stats).visible : !l->sideOnDemand || TransferMode() || page_.load() == Page::Magic;
			if (there && (l->Tabs(b) & TabBit(blockTab_[b]))) out.push_back(blockTab_[b]);
		}
		return out;
	}

	bool InventoryWindow::ShowTab(InvTab a_t)
	{
		const auto* l = InventoryLayouts::GetSingleton()->Active();
		if (!l || (a_t == InvTab::Loot && !TransferMode()) || (a_t == InvTab::Souls && !SoulsAvailable())) return false;
		for (int b = 0; b < 2; ++b) {
			if (!(l->Tabs(b) & TabBit(a_t))) continue;
			if (b == 0 && !l->At(InvBlock::Stats).visible) continue;
			if (b == 1 && l->sideOnDemand && a_t != InvTab::Magic && a_t != InvTab::Loot) return false;  // that block is not there now
			// as a click on the tab
			const InvTab old = std::exchange(blockTab_[b], a_t);
			if (a_t == InvTab::Magic) {
				page_ = Page::Magic;
				wasMagicPage_ = true;
			} else if (old == InvTab::Magic) {
				page_ = Page::Items;
				wasMagicPage_ = false;
			}
			return true;
		}
		return false;
	}

	void InventoryWindow::ShowSettings(bool a_on)
	{
		settingsPanel_ = a_on;
		openSettings_ = false;
		pendingPage_ = -1;
	}

	// Outfit and weapon sets (Game::Loadouts) as a pane: the profiles of each row, what the chosen one holds.
	void InventoryWindow::RenderLoadoutsPane(float a_width, float a_height)
	{
		ImGui::BeginChild("##invsets", ImVec2(a_width, a_height), ImGuiChildFlags_None);
		auto*       lo = Game::Loadouts::GetSingleton();
		auto*       dl = ImGui::GetWindowDrawList();
		const float w = ImGui::GetContentRegionAvail().x;
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
		ImGui::TextColored(Theme::kMuted, "%s", Tr("Whatever is worn while a set is chosen is that set. Another set takes the row's gear off and puts its own on.",
			"Всё, что надето, пока выбран комплект, и есть этот комплект. Другой комплект снимает вещи ряда и надевает свои."));
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		for (int row = 0; row < 2; ++row) {
			const auto r = static_cast<Game::LoadoutRow>(row);
			const int  N = Game::Loadouts::Profiles(r);
			const int  active = lo->Active(r);
			const int  base = row == 0 ? 4 : 9;  // Config::LoadoutKey: the keys of the sets
			const int  cyc = row == 0 ? 0 : 2;   // ... and previous / next
			ImGui::PushID(row);
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(kGoldText, "%s", row == 0 ? Tr("Outfit", "Одежда") : Tr("Weapons", "Оружие"));
			ImGui::SameLine(w - ImGui::GetFrameHeight() * 2.0f - 6.0f);
			if (ImGui::ArrowButton("##prev", ImGuiDir_Left)) lo->RequestCycle(r, -1);
			ImGui::SameLine(0, 4);
			if (ImGui::ArrowButton("##next", ImGuiDir_Right)) lo->RequestCycle(r, 1);
			const int   cols = 5;
			const float gap = 4.0f;
			const float bw = std::floor((w - gap * (cols - 1)) / cols);
			for (int k = 0; k < N; ++k) {
				if (k % cols) ImGui::SameLine(0, gap);
				const bool on = k == active;
				const bool empty = lo->IsEmpty(r, k);
				if (on) Theme::PushActiveButtonStyle();
				if (ImGui::Button(std::format("{}##set{}", k + 1, k).c_str(), ImVec2(bw, 30.0f * Big())) && !on) lo->RequestSelect(r, k);
				if (on) Theme::PopActiveButtonStyle();
				if (empty && !on) {
					const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
					dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 90), 3.0f);
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::OpenPopup("##setkeys");
				if (ImGui::IsItemHovered()) {
					std::string tip;
					for (const auto& n : lo->Describe(r, k)) tip += n + "\n";
					if (tip.empty()) tip = std::string(Tr("(empty)", "(пусто)")) + "\n";
					const std::uint32_t key = Core::ConfigManager::GetSingleton()->Get().LoadoutKey(base + k);
					if (key) tip += std::format("{}: {}\n", Tr("Key", "Клавиша"), Utils::KeyCodes::FormatKeyBadge(static_cast<int>(key)));
					tip += Tr("RMB: set the keys", "ПКМ: назначить клавиши");
					ImGui::SetTooltip("%s", tip.c_str());
				}
			}
			// the keys of this row: one per set, previous / next
			if (ImGui::BeginPopup("##setkeys")) {
				ImGui::TextColored(kGoldText, "%s", row == 0 ? Tr("Outfit", "Одежда") : Tr("Weapons", "Оружие"));
				ImGui::Separator();
				for (int k = 0; k < N; ++k) {
					ImGui::AlignTextToFramePadding();
					ImGui::Text("%s %d", Tr("Set", "Комплект"), k + 1);
					ImGui::SameLine(110.0f * Big());
					LoadoutKeyButton(base + k, 160.0f * Big());
				}
				ImGui::Separator();
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Previous / next:", "Пред. / след.:"));
				LoadoutKeyButton(cyc + 1, 130.0f * Big());
				ImGui::SameLine();
				LoadoutKeyButton(cyc, 130.0f * Big());
				ImGui::EndPopup();
			} else {
				const int capt = capturingProfileKey_.load();
				// the doll's switchers have the same keys in a popup of their own: only with no popup up
				if (((capt >= base && capt < base + N) || capt == cyc || capt == cyc + 1) &&
				    !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
					capturingProfileKey_ = -1;  // the menu closed while waiting for a key
					HotkeyManager::GetSingleton()->ClearCaptureCallback();
				}
			}
			// what the chosen set holds
			const auto items = lo->Describe(r, active);
			if (items.empty()) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("(nothing worn in this set)", "(в этом комплекте ничего не надето)"));
			} else {
				for (const auto& n : items) ImGui::BulletText("%s", n.c_str());
			}
			ImGui::PopID();
			ImGui::Spacing();
			HLine(dl, ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().x + w, ImGui::GetCursorScreenPos().y);
			ImGui::Dummy(ImVec2(w, 8));
		}
		ImGui::EndChild();
	}

	namespace
	{
		// ready-made arrangements the editor offers (fractions of the screen)
		void LayoutPreset(InvLayout& a_l, int a_which)
		{
			auto set = [&](InvBlock b, float x, float y, float w, float h) {
				auto& r = a_l.At(b);
				r.x = x, r.y = y, r.w = w, r.h = h;
			};
			a_l.At(InvBlock::Stats).visible = true;
			a_l.tabs[0] = kAllTabs;
			a_l.tabs[1] = 0;
			a_l.sideOnDemand = true;
			a_l.cell = a_l.font = 0.0f;
			switch (a_which) {
			case 3:  // compact: no stats, a narrow character and a small-celled bag at the right edge
				a_l.joined = true;
				a_l.tabs[0] = TabBit(InvTab::Stats);
				a_l.tabs[1] = TabBit(InvTab::Magic) | TabBit(InvTab::Loot);
				a_l.cell = 52.0f;
				a_l.font = 0.9f;
				set(InvBlock::Doll, 0.55f, 0.08f, 0.17f, 0.84f);
				set(InvBlock::Bag, 0.725f, 0.08f, 0.26f, 0.84f);
				set(InvBlock::Side, 0.375f, 0.08f, 0.17f, 0.84f);
				set(InvBlock::Stats, 0.375f, 0.08f, 0.17f, 0.84f);
				a_l.At(InvBlock::Stats).visible = false;
				return;
			case 0:  // columns: stats | character | bag
				a_l.joined = true;
				set(InvBlock::Stats, 0.05f, 0.04f, 0.20f, 0.92f);
				set(InvBlock::Doll, 0.255f, 0.04f, 0.30f, 0.92f);
				set(InvBlock::Bag, 0.56f, 0.04f, 0.39f, 0.92f);
				break;
			case 1:  // separate panels round a large character
				a_l.joined = false;
				set(InvBlock::Stats, 0.02f, 0.10f, 0.19f, 0.80f);
				set(InvBlock::Doll, 0.30f, 0.03f, 0.37f, 0.94f);
				set(InvBlock::Bag, 0.70f, 0.10f, 0.28f, 0.80f);
				break;
			default:  // the classic sheet on the right: stats and character on top, the bag below
				a_l.joined = true;
				set(InvBlock::Stats, 0.52f, 0.03f, 0.14f, 0.51f);
				set(InvBlock::Doll, 0.665f, 0.03f, 0.31f, 0.51f);
				set(InvBlock::Bag, 0.52f, 0.55f, 0.455f, 0.42f);
				break;
			}
			a_l.At(InvBlock::Side) = a_l.At(InvBlock::Stats);
		}
	}

	void InventoryWindow::StartLayoutEdit()
	{
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		auto*        lays = InventoryLayouts::GetSingleton();
		editPrevName_ = Core::ConfigManager::GetSingleton()->Get().inventoryLayout;
		if (const auto* cur = lays->Active()) {
			editLayout_ = *cur;
		} else {
			// from the automatic window as it stands now
			editLayout_ = InvLayout{};
			LayoutPreset(editLayout_, 0);
			editLayout_.joined = true;
			for (int i = 0; i < static_cast<int>(InvBlock::COUNT); ++i) {
				const ImVec4 r = autoRects_[i];
				if (r.z - r.x < 20.0f || r.w - r.y < 20.0f || disp.x < 1.0f || disp.y < 1.0f) continue;
				auto& b = editLayout_.blocks[i];
				b.x = r.x / disp.x, b.y = r.y / disp.y, b.w = (r.z - r.x) / disp.x, b.h = (r.w - r.y) / disp.y;
			}
			const ImVec4 side = autoRects_[static_cast<int>(InvBlock::Side)];
			if (side.z - side.x < 20.0f) {
				editLayout_.At(InvBlock::Side) = editLayout_.At(InvBlock::Stats);
			} else {  // the pane had a place of its own
				editLayout_.tabs[0] = TabBit(InvTab::Stats) | TabBit(InvTab::Effects) | TabBit(InvTab::Loadouts);
				editLayout_.tabs[1] = TabBit(InvTab::Magic) | TabBit(InvTab::Loot);
			}
			editLayout_.name = lays->FreeName("My layout");
		}
		std::snprintf(layName_, sizeof(layName_), "%s", editLayout_.name.c_str());
		layoutEdit_ = true;
		layDrag_ = -2;
		settingsPanel_ = false;
	}

	void InventoryWindow::EndLayoutEdit(bool a_keep)
	{
		layoutEdit_ = false;
		layDrag_ = -1;
		if (!a_keep) return;
		auto* lays = InventoryLayouts::GetSingleton();
		std::string name = FormUtils::SanitizeFilename(layName_);
		if (name.empty()) name = lays->FreeName("My layout");
		editLayout_.name = name;
		editLayout_.KeepSizesAsDefault();  // the sizes set in the editor are what "default" puts back
		if (!lays->Write(editLayout_)) {
			RE::PlaySound("UIMenuCancel");  // written to the log by Write()
			return;
		}
		Core::ConfigManager::GetSingleton()->Update([name](Core::PluginConfig& c) { c.inventoryLayout = name; });
	}

	// Drag a block to move it, its edges or corners to resize it; edges snap to the grid, to the screen
	// and to the other blocks' edges (or a gap away from them).
	void InventoryWindow::RenderLayoutEditor()
	{
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		if (disp.x < 1.0f || disp.y < 1.0f) return;
		auto&        L = editLayout_;
		const ImVec2 m = ImGui::GetIO().MousePos;
		constexpr int kN = static_cast<int>(InvBlock::COUNT);
		const bool   statsOn = L.At(InvBlock::Stats).visible;
		auto editable = [&](int i) {
			if (i == static_cast<int>(InvBlock::Stats)) return statsOn;
			if (i == static_cast<int>(InvBlock::Side)) return L.Tabs(1) != 0;
			return true;
		};
		auto toPx = [&](const InvBlockRect& r) { return ImVec4(r.x * disp.x, r.y * disp.y, (r.x + r.w) * disp.x, (r.y + r.h) * disp.y); };
		constexpr float kEdge = 9.0f, kSnap = 8.0f, kGrid = 8.0f, kGap = 12.0f, kMin = 120.0f;

		// Snapping: the pull grows with the screen; Shift places freely; Alt leaves glued neighbours behind.
		const float kSnapPx = std::max(kSnap, disp.y / 1080.0f * 14.0f);
		const bool  freeMove = ImGui::GetIO().KeyShift;

		// --- the toolbar (its own window, always in front of the frames) ---
		bool done = false, cancel = false, toAuto = false;
		ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, 10.0f), ImGuiCond_Appearing, ImVec2(0.5f, 0.0f));
		if (layDrag_ == -2) {  // just opened: the bar in front
			ImGui::SetNextWindowFocus();
			layDrag_ = -1;
		}
		// the bar fades while a dragged block passes under it
		bool barFade = false;
		if (layDrag_ >= 0) {
			const ImVec4 r = toPx(L.blocks[layDrag_]);
			barFade = r.x < layBarRect_.z && r.z > layBarRect_.x && r.y < layBarRect_.w && r.w > layBarRect_.y;
		}
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, barFade ? 0.3f : 1.0f);
		ImGuiWindow* barWin = nullptr;
		if (ImGui::Begin(Tr("Inventory layout###EleriumInvLayoutBar", "Макет инвентаря###EleriumInvLayoutBar"), nullptr,
				ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
			barWin = ImGui::GetCurrentWindow();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Drag a block to move it, its edges or corners to resize it. Edges stick to the screen, the other blocks and the grid.",
				"Тащите блок, чтобы переместить, за края и углы - чтобы изменить размер. Края липнут к экрану, соседним блокам и сетке."));
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Touching blocks resize together.  Shift - no snapping   Alt - unglue   Ctrl+drag - move the whole layout",
				"Соприкасающиеся блоки меняют размер вместе.  Shift - без прилипания   Alt - отлепить   Ctrl+тащить - весь макет"));
			ImGui::SetNextItemWidth(220.0f * Big());
			ImGui::InputText(Tr("Name", "Название"), layName_, sizeof(layName_));
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Saved as InventoryLayouts/<name>.json", "Сохраняется как InventoryLayouts/<имя>.json"));
			ImGui::Checkbox(Tr("Stats", "Характеристики"), &L.At(InvBlock::Stats).visible);
			ImGui::SameLine(0, 16);
			ImGui::Checkbox(Tr("One panel behind all blocks", "Одна панель под всеми блоками"), &L.joined);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Off: every block is a panel of its own and the world shows between them (dimmed).",
				"Выкл: каждый блок - отдельная панель, между ними виден (затемнённый) мир."));
			// the tabs: which panel shows which page
			if (ImGui::TreeNodeEx(Tr("Tabs of the panels", "Вкладки панелей"), ImGuiTreeNodeFlags_DefaultOpen)) {
				const bool hadSide = L.tabs[1] != 0;
				const float c1 = 170.0f, c2 = 270.0f, c3 = 390.0f;
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Tab", "Вкладка"));
				ImGui::SameLine(c1);
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Panel", "Панель"));
				ImGui::SameLine(c2);
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Second panel", "Вторая панель"));
				ImGui::SameLine(c3);
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Nowhere", "Нигде"));
				for (int i = 0; i < static_cast<int>(InvTab::COUNT); ++i) {
					const auto   t = static_cast<InvTab>(i);
					const auto   bit = TabBit(t);
					const bool   must = t == InvTab::Magic || t == InvTab::Loot;
					int          where = (L.tabs[0] & bit) ? 0 : (L.tabs[1] & bit) ? 1 : 2;
					const int    was = where;
					ImGui::PushID(i);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted(InventoryLayouts::TabName(t));
					ImGui::SameLine(c1);
					ImGui::RadioButton("##w0", &where, 0);
					ImGui::SameLine(c2);
					ImGui::RadioButton("##w1", &where, 1);
					if (!must) {
						ImGui::SameLine(c3);
						ImGui::RadioButton("##w2", &where, 2);
					}
					ImGui::PopID();
					if (where != was) {
						L.tabs[0] &= static_cast<std::uint8_t>(~bit);
						L.tabs[1] &= static_cast<std::uint8_t>(~bit);
						if (where < 2) L.tabs[where] |= bit;
					}
				}
				L.Normalize();
				if (!hadSide && L.tabs[1]) {  // the second panel appears: where the first one is, to be moved
					auto& sd = L.At(InvBlock::Side);
					sd = L.At(InvBlock::Stats);
					sd.visible = true;
				}
				ImGui::Checkbox(Tr("The second panel only when called", "Вторая панель - только по вызову"), &L.sideOnDemand);
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("It shows only while looting (the Container tab) or with magic called by P; its other tabs are not shown then.",
					"Видна только при обыске (вкладка «Контейнер») или когда магия вызвана клавишей P; другие её вкладки тогда не показываются."));
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Looting brings up the Container tab, P the Magic tab, wherever they are.",
					"Обыск сам открывает вкладку «Контейнер», клавиша P - «Магию», где бы они ни были."));
				ImGui::TreePop();
			}
			// the size of things: cells and text for this layout only
			bool ownCell = L.cell > 0.0f;
			if (ImGui::Checkbox(Tr("Own cell size", "Свой размер ячеек"), &ownCell)) L.cell = ownCell ? std::clamp(std::round(cellSize_), 40.0f, 120.0f) : 0.0f;
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Off: the cells of the bag's menu (the same in every layout).", "Выкл: ячейки из меню сумки (одни на все макеты)."));
			if (ownCell) {
				ImGui::SameLine();
				ImGui::SetNextItemWidth(150.0f * Big());
				ImGui::SliderFloat("##laycell", &L.cell, 40.0f, 120.0f, Tr("%.0f px", "%.0f пикс"));
			}
			ImGui::SameLine(0, 16);
			bool ownFont = L.font > 0.0f;
			if (ImGui::Checkbox(Tr("Own text size", "Свой размер текста"), &ownFont)) L.font = ownFont ? 1.0f : 0.0f;
			if (ownFont) {
				ImGui::SameLine();
				ImGui::SetNextItemWidth(120.0f * Big());
				ImGui::SliderFloat("##layfont", &L.font, 0.7f, 1.4f, "x%.2f");
			}
			ImGui::TextUnformatted(Tr("Start from:", "Взять за основу:"));
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Columns", "Колонки"))) LayoutPreset(L, 0);
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Separate panels", "Отдельные панели"))) LayoutPreset(L, 1);
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Classic", "Классика"))) LayoutPreset(L, 2);
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Compact", "Компактный"))) LayoutPreset(L, 3);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("No stats, a narrow character and a bag of small cells at the right edge.",
				"Без характеристик, узкий персонаж и сумка с мелкими ячейками у правого края."));
			ImGui::Separator();
			if (ImGui::Button(Tr("Save", "Сохранить"), ImVec2(120.0f * Big(), 0))) done = true;
			ImGui::SameLine();
			if (ImGui::Button(Tr("Cancel", "Отмена"), ImVec2(120.0f * Big(), 0))) cancel = true;
			ImGui::SameLine(0, 24);
			if (ImGui::Button(Tr("Automatic window", "Автоматическое окно"))) toAuto = true;
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Back to the window laid out by the settings (position, width, where the bag stands). Saved layouts stay in InventoryLayouts/.",
				"Вернуть окно, которое раскладывается настройками (положение, ширина, где сумка). Сохранённые макеты остаются в InventoryLayouts/."));
			const ImVec2 bp = ImGui::GetWindowPos(), bs = ImGui::GetWindowSize();
			layBarRect_ = ImVec4(bp.x, bp.y, bp.x + bs.x, bp.y + bs.y);
		}
		ImGui::End();
		ImGui::PopStyleVar();
		if (done || cancel || toAuto) {
			EndLayoutEdit(done);
			if (toAuto) Core::ConfigManager::GetSingleton()->Update([](Core::PluginConfig& c) { c.inventoryLayout.clear(); });
			return;
		}

		// --- the blocks: hover, drag, snap ---
		const bool overUi = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow);
		int        hovB = -1, hovZ = 0;
		if (layDrag_ < 0 && !overUi) {
			for (int i = kN - 1; i >= 0; --i) {
				if (!editable(i)) continue;
				const ImVec4 r = toPx(L.blocks[i]);
				if (m.x < r.x - kEdge * 0.5f || m.y < r.y - kEdge * 0.5f || m.x > r.z + kEdge * 0.5f || m.y > r.w + kEdge * 0.5f) continue;
				int z = (m.x < r.x + kEdge ? 1 : 0) | (m.x > r.z - kEdge ? 2 : 0) | (m.y < r.y + kEdge ? 4 : 0) | (m.y > r.w - kEdge ? 8 : 0);
				hovB = i;
				hovZ = z ? z : 15;
				break;
			}
			if (hovB >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				layDrag_ = hovB;
				layZone_ = hovZ;
				layMouse0_ = m;
				layRect0_ = L.blocks[hovB];
				layGroup_ = hovZ == 15 && ImGui::GetIO().KeyCtrl;
				for (int i = 0; i < kN; ++i) {
					layRects0_[i] = L.blocks[i];
					layFollow_[i] = 0;
				}
				// glue: a neighbour whose edge touches the dragged edge (or stands a gap away) follows it
				if (hovZ != 15) {
					const ImVec4 r = toPx(layRect0_);
					auto touch = [](float a, float b) { return std::abs(a - b) <= 2.0f; };
					for (int i = 0; i < kN; ++i) {
						if (i == hovB || !editable(i)) continue;
						const ImVec4 o = toPx(L.blocks[i]);
						const bool ovY = o.y < r.w - 1.0f && o.w > r.y + 1.0f;
						const bool ovX = o.x < r.z - 1.0f && o.z > r.x + 1.0f;
						int f = 0;
						if ((hovZ & 2) && ovY && (touch(o.x, r.z) || touch(o.x, r.z + kGap))) f |= 1;
						if ((hovZ & 1) && ovY && (touch(o.z, r.x) || touch(o.z, r.x - kGap))) f |= 2;
						if ((hovZ & 8) && ovX && (touch(o.y, r.w) || touch(o.y, r.w + kGap))) f |= 4;
						if ((hovZ & 4) && ovX && (touch(o.w, r.y) || touch(o.w, r.y - kGap))) f |= 8;
						layFollow_[i] = f;
					}
				}
			}
		}
		const int zone = layDrag_ >= 0 ? layZone_ : hovZ;
		if (zone == 15) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		else if (zone == 5 || zone == 10) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
		else if (zone == 6 || zone == 9) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW);
		else if (zone & 3) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
		else if (zone & 12) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);

		float guideX = -1.0f, guideY = -1.0f;  // the line an edge stuck to this frame (drawn across the screen)
		if (layDrag_ >= 0) {
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				layDrag_ = -1;
				layGroup_ = false;
			} else {
				const bool unglue = ImGui::GetIO().KeyAlt;
				// the lines an edge snaps to: the screen, the other blocks' edges and a gap beside them
				std::vector<float> tx{ 0.0f, disp.x, std::floor(disp.x * 0.5f) }, ty{ 0.0f, disp.y, std::floor(disp.y * 0.5f) };
				for (int i = 0; i < kN && !layGroup_; ++i) {
					if (i == layDrag_ || !editable(i) || (layFollow_[i] && !unglue)) continue;
					const ImVec4 r = toPx(layRects0_[i]);
					tx.insert(tx.end(), { r.x, r.z, r.x - kGap, r.z + kGap });
					ty.insert(ty.end(), { r.y, r.w, r.y - kGap, r.w + kGap });
				}
				// the nearest line within reach: the distance to it, or none
				auto snapOne = [&](float v, const std::vector<float>& t, float& best, float& line) {
					best = kSnapPx + 1.0f;
					for (float x : t) {
						if (std::abs(x - v) < std::abs(best)) best = x - v, line = x;
					}
					return !freeMove && std::abs(best) <= kSnapPx;
				};
				auto snap = [&](float v, const std::vector<float>& t, float& guide) {
					float d = 0.0f, line = 0.0f;
					if (snapOne(v, t, d, line)) {
						guide = line;
						return v + d;
					}
					return freeMove ? std::round(v) : std::round(v / kGrid) * kGrid;
				};
				// a move: whichever of the two edges is nearer a line wins
				auto snapPair = [&](float lo, float size, const std::vector<float>& t, float& guide) {
					float da = 0, db = 0, la = 0, lb = 0;
					const bool sa = snapOne(lo, t, da, la), sb = snapOne(lo + size, t, db, lb);
					if (sa && (!sb || std::abs(da) <= std::abs(db))) return guide = la, lo + da;
					if (sb) return guide = lb, lo + db;
					return freeMove ? std::round(lo) : std::round(lo / kGrid) * kGrid;
				};
				const ImVec2 d(m.x - layMouse0_.x, m.y - layMouse0_.y);
				if (layGroup_) {
					// the whole layout: its outline snaps to the screen
					ImVec4 bb(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
					for (int i = 0; i < kN; ++i) {
						if (!editable(i)) continue;
						const ImVec4 r = toPx(layRects0_[i]);
						bb = ImVec4(std::min(bb.x, r.x), std::min(bb.y, r.y), std::max(bb.z, r.z), std::max(bb.w, r.w));
					}
					float nx = snapPair(bb.x + d.x, bb.z - bb.x, tx, guideX);
					float ny = snapPair(bb.y + d.y, bb.w - bb.y, ty, guideY);
					nx = std::clamp(nx, -(bb.z - bb.x) * 0.5f, disp.x - (bb.z - bb.x) * 0.5f);
					ny = std::clamp(ny, 0.0f, disp.y - kMin * 0.5f);
					const float ox = (nx - bb.x) / disp.x, oy = (ny - bb.y) / disp.y;
					for (int i = 0; i < kN; ++i) {
						L.blocks[i].x = layRects0_[i].x + ox;
						L.blocks[i].y = layRects0_[i].y + oy;
					}
				} else {
					const ImVec4 r0 = toPx(layRect0_);
					float x0 = r0.x, y0 = r0.y, x1 = r0.z, y1 = r0.w;
					if (layZone_ == 15) {
						const float w = x1 - x0, h = y1 - y0;
						x0 = snapPair(x0 + d.x, w, tx, guideX);
						y0 = snapPair(y0 + d.y, h, ty, guideY);
						x0 = std::clamp(x0, -w * 0.5f, disp.x - w * 0.5f);
						y0 = std::clamp(y0, 0.0f, disp.y - kMin * 0.5f);
						x1 = x0 + w, y1 = y0 + h;
					} else {
						// how far a glued neighbour lets the edge go (it keeps its least size)
						float maxR = FLT_MAX, minL = -FLT_MAX, maxB = FLT_MAX, minT = -FLT_MAX;
						for (int i = 0; i < kN && !unglue; ++i) {
							if (!layFollow_[i]) continue;
							const ImVec4 o = toPx(layRects0_[i]);
							if (layFollow_[i] & 1) maxR = std::min(maxR, r0.z + (o.z - o.x - kMin));
							if (layFollow_[i] & 2) minL = std::max(minL, r0.x - (o.z - o.x - kMin));
							if (layFollow_[i] & 4) maxB = std::min(maxB, r0.w + (o.w - o.y - kMin));
							if (layFollow_[i] & 8) minT = std::max(minT, r0.y - (o.w - o.y - kMin));
						}
						if (layZone_ & 1) x0 = std::max(std::min(snap(x0 + d.x, tx, guideX), x1 - kMin), minL);
						if (layZone_ & 2) x1 = std::min(std::max(snap(x1 + d.x, tx, guideX), x0 + kMin), maxR);
						if (layZone_ & 4) y0 = std::max(std::min(snap(y0 + d.y, ty, guideY), y1 - kMin), minT);
						if (layZone_ & 8) y1 = std::min(std::max(snap(y1 + d.y, ty, guideY), y0 + kMin), maxB);
						// the glued neighbours follow (or go back where they were with Alt)
						for (int i = 0; i < kN; ++i) {
							if (!layFollow_[i]) continue;
							const ImVec4 o = toPx(layRects0_[i]);
							float a = o.x, b2 = o.y, c = o.z, e = o.w;
							if (!unglue) {
								if (layFollow_[i] & 1) a += x1 - r0.z;
								if (layFollow_[i] & 2) c += x0 - r0.x;
								if (layFollow_[i] & 4) b2 += y1 - r0.w;
								if (layFollow_[i] & 8) e += y0 - r0.y;
							}
							auto& nb = L.blocks[i];
							nb.x = a / disp.x, nb.y = b2 / disp.y, nb.w = (c - a) / disp.x, nb.h = (e - b2) / disp.y;
						}
					}
					auto& b = L.blocks[layDrag_];
					b.x = x0 / disp.x, b.y = y0 / disp.y, b.w = (x1 - x0) / disp.x, b.h = (y1 - y0) / disp.y;
				}
			}
		}

		// --- the frames: in a window of their own under the bar (not over everything) ---
		ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
		ImGui::SetNextWindowSize(disp, ImGuiCond_Always);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::Begin("##EleriumInvLayoutFrames", nullptr,
			ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImGuiWindow* frameWin = ImGui::GetCurrentWindow();
		auto*        fg = ImGui::GetWindowDrawList();
		const ImU32  accent = Col(MS().tabEdge, 0.95f);
		const ImU32  guideCol = IM_COL32(120, 200, 255, 220);
		if (guideX >= 0.0f) fg->AddLine(ImVec2(guideX, 0), ImVec2(guideX, disp.y), guideCol, 1.5f);
		if (guideY >= 0.0f) fg->AddLine(ImVec2(0, guideY), ImVec2(disp.x, guideY), guideCol, 1.5f);
		for (int i = 0; i < kN; ++i) {
			if (!editable(i)) continue;
			const ImVec4 r = toPx(L.blocks[i]);
			const bool   act = i == layDrag_ || (layDrag_ < 0 && i == hovB) || (layDrag_ >= 0 && (layGroup_ || layFollow_[i]));
			fg->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.z, r.w), Col(MS().tabEdge, act ? 0.16f : 0.07f), 4.0f);
			fg->AddRect(ImVec2(r.x, r.y), ImVec2(r.z, r.w), accent, 4.0f, 0, act ? 2.5f : 1.5f);
			// corner grips
			const float g = 10.0f;
			for (const ImVec2 c : { ImVec2(r.x, r.y), ImVec2(r.z - g, r.y), ImVec2(r.x, r.w - g), ImVec2(r.z - g, r.w - g) }) {
				fg->AddRectFilled(c, ImVec2(c.x + g, c.y + g), accent, 2.0f);
			}
			std::string tabsTxt;
			if (i == static_cast<int>(InvBlock::Stats) || i == static_cast<int>(InvBlock::Side)) {
				const std::uint8_t m = L.Tabs(i == static_cast<int>(InvBlock::Stats) ? 0 : 1);
				for (int t = 0; t < static_cast<int>(InvTab::COUNT); ++t) {
					if (!(m & TabBit(static_cast<InvTab>(t)))) continue;
					if (!tabsTxt.empty()) tabsTxt += " · ";
					tabsTxt += InventoryLayouts::TabName(static_cast<InvTab>(t));
				}
			}
			char lbl[320];
			std::snprintf(lbl, sizeof(lbl), "%s\n%s%s%.0f x %.0f", InventoryLayouts::BlockName(static_cast<InvBlock>(i)), tabsTxt.c_str(), tabsTxt.empty() ? "" : "\n",
				r.z - r.x, r.w - r.y);
			ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.25f);
			const ImVec2 ts = ImGui::CalcTextSize(lbl);
			const ImVec2 tp(std::floor((r.x + r.z - ts.x) * 0.5f), std::floor((r.y + r.w - ts.y) * 0.5f));
			fg->AddRectFilled(ImVec2(tp.x - 10, tp.y - 6), ImVec2(tp.x + ts.x + 10, tp.y + ts.y + 6), IM_COL32(12, 10, 8, 210), 4.0f);
			fg->AddText(tp, IM_COL32(240, 232, 214, 255), lbl);
			ImGui::PopFont();
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
		// over the blocks, under the bar
		if (frameWin) ImGui::BringWindowToDisplayFront(frameWin);
		if (barWin) ImGui::BringWindowToDisplayFront(barWin);
	}
}
