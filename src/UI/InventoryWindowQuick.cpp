#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"

namespace Elerium::UI
{
	// ------------------------------------------------------------------ quick slots
	// A strip of square slots between the hands, flipped with arrows when they don't all fit. Items
	// from the bag and spells from the magic pane are dropped on it; slots drag to swap. 2xLMB uses a
	// slot, RMB: its key / clear.

	namespace
	{

		void DrawQuickIcon(ImDrawList* a_dl, const Game::QuickView& a_v, ImVec2 a_min, ImVec2 a_max, float a_alpha)
		{
			if (a_v.art && Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast()) {
				if (const auto* spr = HUD::ItemCapture::GetSingleton()->GetSprite(a_v.art, true); spr && spr->srv && spr->width > 0 && spr->height > 0) {
					const float bw = a_max.x - a_min.x, bh = a_max.y - a_min.y;
					const float s = std::min(bw / static_cast<float>(spr->width), bh / static_cast<float>(spr->height));
					const float w = spr->width * s, h = spr->height * s;
					const ImVec2 p0(a_min.x + (bw - w) * 0.5f, a_min.y + (bh - h) * 0.5f);
					a_dl->AddImage(spr->texId, p0, ImVec2(p0.x + w, p0.y + h), spr->uv0, spr->uv1, Col(ImVec4(1, 1, 1, 1), a_alpha));
					return;
				}
			}
			const float pad = (a_max.x - a_min.x) * 0.14f;
			HUD::IconRenderer::GetSingleton()->DrawIcon(a_dl, a_v.icon, ImVec2(a_min.x + pad, a_min.y + pad), ImVec2(a_max.x - pad, a_max.y - pad),
				Col(HUD::DefaultIconTint(a_v.icon), a_alpha), a_alpha);
		}
	}

	void InventoryWindow::RenderQuickBar(ImVec2 a_min, ImVec2 a_max)
	{
		auto*       qs = Game::QuickSlots::GetSingleton();
		const auto  views = qs->Views();
		auto*       dl = ImGui::GetWindowDrawList();
		const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		constexpr int N = Game::QuickSlots::kCount;
		const float h = a_max.y - a_min.y;
		const float cap = std::max(14.0f, std::ceil(ImGui::GetFontSize() * 0.78f));  // the caption over them
		float       want = quickCellCfg_ > 0.0f ? quickCellCfg_ : std::round(64.0f * std::clamp(MS().quickCell, 0.6f, 1.6f));
		const float most = std::clamp(std::floor(h - cap), 36.0f, 140.0f);  // the row under the character is the limit
		want = std::min(want, most);
		if (const int r = ImGui::IsMouseHoveringRect(a_min, a_max) ? GridWheel(want, 4.0f, 36.0f, most) : 0) {
			auto* lays = InventoryLayouts::GetSingleton();
			if (r == 2) lays->ResetGrid(InvGrid::Quick);
			else lays->SetGridSize(InvGrid::Quick, want);
			quickCellCfg_ = lays->GridSize(InvGrid::Quick);
			QueueCellSave();
			if (r == 2) want = std::min(most, quickCellCfg_ > 0.0f ? quickCellCfg_ : std::round(64.0f * std::clamp(MS().quickCell, 0.6f, 1.6f)));
		}
		const float side = std::floor(std::min(h - cap, want));  // a caption row above
		const float gap = 4.0f;
		const float arrow = std::floor(16.0f * Big());
		const float y0 = a_max.y - side;
		ImGui::PushFont(nullptr, ImGui::GetFontSize() * 0.78f);
		dl->AddText(ImVec2(a_min.x + 2, a_min.y), Col(Theme::kMuted, 0.85f), Tr("Quick slots", "Быстрые слоты"));
		ImGui::PopFont();

		const float avail = a_max.x - a_min.x;
		int         fit = std::max(1, static_cast<int>((avail + gap) / (side + gap)));
		const bool  paged = fit < N;
		if (paged) fit = std::max(1, static_cast<int>((avail - 2 * (arrow + gap) + gap) / (side + gap)));
		quickScroll_ = std::clamp(quickScroll_, 0, std::max(0, N - fit));
		float x = a_min.x;
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, ImGui::GetStyle().FramePadding.y));  // the arrows are narrow: no room for it
		if (paged) {
			ImGui::SetCursorScreenPos(ImVec2(x, y0));
			ImGui::BeginDisabled(quickScroll_ == 0);
			if (ImGui::Button("‹##qprev", ImVec2(arrow, side))) quickScroll_ = std::max(0, quickScroll_ - fit);
			ImGui::EndDisabled();
			x += arrow + gap;
		}
		ImGui::PopStyleVar();
		// the wheel over the bar flips it too
		if (paged && ImGui::IsMouseHoveringRect(a_min, a_max) && ImGui::GetIO().MouseWheel != 0.0f) {
			quickScroll_ = std::clamp(quickScroll_ - static_cast<int>(ImGui::GetIO().MouseWheel), 0, std::max(0, N - fit));
		}

		const auto* drag = PeekDrag();
		const auto* any = ImGui::GetDragDropPayload();
		const bool  magicDrag = any && any->IsDataType(kMagicPayload);
		const bool  quickDrag = any && any->IsDataType(kQuickPayload);
		RE::FormID  dragForm = 0;
		if (drag && static_cast<Src>(drag->src) != Src::Container) {
			if (const auto* it = FindItem(drag->id); it && it->obj && qs->Accepts(it->obj)) dragForm = it->obj->GetFormID();
		}
		if (magicDrag && any->DataSize == sizeof(RE::FormID)) dragForm = *static_cast<const RE::FormID*>(any->Data);
		const bool canTake = dragForm != 0 || quickDrag;
		// hovering something in the bag that a slot can take lights the empty slots
		const InvItem* hovered = any ? nullptr : FindItem(lastHoveredId_);
		const bool     hintTake = hovered && hovered->obj && qs->Accepts(hovered->obj);

		for (int k = 0; k < fit && quickScroll_ + k < N; ++k) {
			const int    i = quickScroll_ + k;
			const auto&  v = views[static_cast<std::size_t>(i)];
			const ImVec2 p0(x, y0), p1(x + side, y0 + side);
			ImGui::PushID(9000 + i);
			ImGui::SetCursorScreenPos(p0);
			ImGui::InvisibleButton("##qs", ImVec2(side, side), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
			const bool hov = ImGui::IsItemHovered();
			const bool filled = v.id != 0;

			dl->AddRectFilled(p0, p1, hov ? SkinCol(MS().cellTopHover, 0.95f) : SkinCol(MS().quickBg), MS().cellRounding);
			dl->AddRect(p0, p1, v.equipped ? Col(kGoldText, 0.95f) : (hov ? SkinCol(MS().cellEdgeHover) : SkinCol(MS().quickEdge)), MS().cellRounding, 0, MS().borderWidth * (v.equipped ? 1.8f : 1.0f));
			if (filled) DrawQuickIcon(dl, v, ImVec2(p0.x + 3, p0.y + 3), ImVec2(p1.x - 3, p1.y - 3), v.missing ? 0.35f : 1.0f);
			ImGui::PushFont(nullptr, ImGui::GetFontSize() * 0.74f);
			// key (bottom left), count (bottom right), slot number when empty and without a key
			const std::uint32_t key = cfg.quickKeys[static_cast<std::size_t>(i)];
			if (key) {
				const std::string kt = Utils::KeyCodes::FormatKeyCap(static_cast<int>(key));
				const ImVec2      ts = ImGui::CalcTextSize(kt.c_str());
				dl->AddRectFilled(ImVec2(p0.x + 2, p1.y - ts.y - 4), ImVec2(p0.x + ts.x + 7, p1.y - 2), IM_COL32(10, 10, 10, 220), 2.0f);
				dl->AddRect(ImVec2(p0.x + 2, p1.y - ts.y - 4), ImVec2(p0.x + ts.x + 7, p1.y - 2), IM_COL32(200, 195, 185, 200), 2.0f);
				dl->AddText(ImVec2(p0.x + 5, p1.y - ts.y - 3), IM_COL32(235, 232, 225, 255), kt.c_str());
			}
			if (filled && v.count >= 0) {
				const std::string c = v.count >= 10000 ? std::format("{}k", v.count / 1000) : std::to_string(v.count);
				const ImVec2      ts = ImGui::CalcTextSize(c.c_str());
				dl->AddRectFilled(ImVec2(p1.x - ts.x - 7, p1.y - ts.y - 4), ImVec2(p1.x - 2, p1.y - 2), IM_COL32(220, 215, 205, 230), 2.0f);
				dl->AddText(ImVec2(p1.x - ts.x - 5, p1.y - ts.y - 3), v.count > 0 ? IM_COL32(20, 18, 16, 255) : IM_COL32(170, 40, 30, 255), c.c_str());
			}
			ImGui::PopFont();

			if (hov && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && !any && !CellBadgeShown()) {
				ImGui::BeginTooltip();
				if (filled) {
					ImGui::TextColored(kGoldText, "%s", v.missing && v.name.empty() ? Tr("(gone)", "(нет)") : v.name.c_str());
					if (v.count == 0) ImGui::TextColored(kStolen, "%s", Tr("None left", "Больше нет"));
				} else {
					ImGui::TextColored(Theme::kMuted, "%s %d", Tr("Quick slot", "Быстрый слот"), i + 1);
				}
				ImGui::TextDisabled("%s: %s", Tr("Key", "Клавиша"), key ? Utils::KeyCodes::FormatKeyBadge(static_cast<int>(key)).c_str() : Tr("none", "нет"));
				ImGui::TextDisabled("%s", Tr("Drop items or spells here. 2xLMB: use.  RMB: key, clear.  Drag: swap.",
				                           "Перетащите сюда предмет или заклинание. 2×ЛКМ: применить.  ПКМ: клавиша, очистить.  Тащите: поменять местами."));
				ImGui::EndTooltip();
			}
			if (filled && hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) qs->RequestUse(i);
			if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) quickCtx_ = 100 + i;  // opened below, outside this slot's ID scope
			if (filled && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
				ImGui::SetDragDropPayload(kQuickPayload, &i, sizeof(i));
				const ImVec2 p = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(44, 44));
				DrawQuickIcon(ImGui::GetWindowDrawList(), v, p, ImVec2(p.x + 44, p.y + 44), 1.0f);
				ImGui::SameLine();
				ImGui::TextUnformatted(v.name.c_str());
				ImGui::EndDragDropSource();
			}
			if (hintTake && !filled) {
				const float pulse = 0.55f + 0.45f * std::sin(pulse_ * 6.0f);
				Glow(dl, p0, p1, kCanDrop, 2.0f, 0.30f + 0.30f * pulse);
			}
			// drop feedback / target
			if (canTake) {
				const bool over = ImGui::IsMouseHoveringRect(p0, p1);
				const float pulse = 0.55f + 0.45f * std::sin(pulse_ * 6.0f);
				dl->AddRectFilled(p0, p1, Col(kCanDrop, over ? 0.22f : 0.05f + 0.05f * pulse), 2.0f);
				if (over) Glow(dl, p0, p1, kCanDrop, 2.0f, 1.0f);
				if (ImGui::BeginDragDropTarget()) {
					if (const auto* q = ImGui::AcceptDragDropPayload(kQuickPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect); q && q->DataSize == sizeof(int)) {
						qs->Swap(*static_cast<const int*>(q->Data), i);
					} else if (const auto* m = ImGui::AcceptDragDropPayload(kMagicPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect); m && m->DataSize == sizeof(RE::FormID)) {
						qs->Set(i, *static_cast<const RE::FormID*>(m->Data));
						RE::PlaySound("UIMenuFocus");
					} else if (const auto* pl = AcceptDrag()) {
						if (const auto* it = FindItem(pl->id); it && it->obj && qs->Accepts(it->obj)) {
							qs->Set(i, it->obj->GetFormID());
							RE::PlaySound("UIMenuFocus");
						}
					}
					ImGui::EndDragDropTarget();
				}
			}
			ImGui::PopID();
			x += side + gap;
		}
		if (paged) {
			ImGui::SetCursorScreenPos(ImVec2(a_max.x - arrow, y0));
			ImGui::BeginDisabled(quickScroll_ + fit >= N);
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, ImGui::GetStyle().FramePadding.y));
			if (ImGui::Button("›##qnext", ImVec2(arrow, side))) quickScroll_ = std::min(N - fit, quickScroll_ + fit);
			ImGui::PopStyleVar();
			ImGui::EndDisabled();
		}

		// the slot menu: its key, clear it
		if (quickCtx_ >= 100) {
			quickCtx_ -= 100;
			ImGui::OpenPopup("##qsctx");
		}
		const int capt = capturingQuickKey_.load();
		if (ImGui::BeginPopup("##qsctx")) {
			const int i = std::clamp(quickCtx_, 0, N - 1);
			const auto& v = views[static_cast<std::size_t>(i)];
			ImGui::TextColored(kGoldText, "%s %d%s%s", Tr("Quick slot", "Быстрый слот"), i + 1, v.id ? " - " : "", v.id ? v.name.c_str() : "");
			ImGui::Separator();
			const bool          waiting = capt == i;
			const std::uint32_t cur = cfg.quickKeys[static_cast<std::size_t>(i)];
			const std::string   lbl = waiting ? std::string(Tr("Press a key... (Esc: none)", "Нажмите клавишу... (Esc: нет)"))
			                          : cur ? std::format("{}: {}", Tr("Key", "Клавиша"), Utils::KeyCodes::FormatKeyBadge(static_cast<int>(cur)))
			                                : std::string(Tr("Set a key", "Назначить клавишу"));
			if (ImGui::Button((lbl + "##qkey").c_str(), ImVec2(220.0f * Big(), 0))) {
				if (waiting) {
					capturingQuickKey_ = -1;
					HotkeyManager::GetSingleton()->ClearCaptureCallback();
				} else {
					capturingQuickKey_ = i;
					HotkeyManager::GetSingleton()->SetCaptureCallback([this, i](int dx) {
						HotkeyManager::GetSingleton()->ClearCaptureCallback();
						capturingQuickKey_ = -1;
						if (dx < 1 || dx > 255) return;
						const std::uint32_t k = dx == 1 ? 0u : static_cast<std::uint32_t>(dx);  // Esc = none
						Core::ConfigManager::GetSingleton()->Update([i, k](Core::PluginConfig& c) {
							for (auto& q : c.quickKeys) {
								if (k && q == k) q = 0;  // one slot per key
							}
							c.quickKeys[static_cast<std::size_t>(i)] = k;
						});
						Core::ConfigManager::GetSingleton()->FlushIfDirty();
						HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
					});
				}
			}
			if (cur && ImGui::Button(Tr("Remove the key", "Убрать клавишу"), ImVec2(220.0f * Big(), 0))) {
				Core::ConfigManager::GetSingleton()->Update([i](Core::PluginConfig& c) { c.quickKeys[static_cast<std::size_t>(i)] = 0; });
				Core::ConfigManager::GetSingleton()->FlushIfDirty();
				HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
			}
			if (v.id) {
				if (ImGui::Button(Tr("Use", "Применить"), ImVec2(220.0f * Big(), 0))) qs->RequestUse(i);
				if (ImGui::Button(Tr("Clear the slot", "Очистить слот"), ImVec2(220.0f * Big(), 0))) {
					qs->Set(i, 0);
					ImGui::CloseCurrentPopup();
				}
			}
			ImGui::TextDisabled("%s", Tr("Keys work in play (not in menus).", "Клавиши работают в игре (не в меню)."));
			ImGui::EndPopup();
		} else if (capt >= 0) {
			capturingQuickKey_ = -1;  // the menu closed while waiting for a key
			HotkeyManager::GetSingleton()->ClearCaptureCallback();
		}
	}
	// The favourites panel (in place of the vanilla favourites menu, Q): what the player reaches for in
	// a fight, in one compact window - the quick slots, the outfit / weapon profiles, the items and
	// spells marked favourite. LMB uses (right hand), RMB the left hand; 1-9 over an entry puts it
	// on that quick slot; Esc / Tab / Q close.
	void InventoryWindow::RenderFavorites()
	{
		auto*        model = InventoryModel::GetSingleton();
		const auto&  snap = model->Get();
		const auto&  mag = Game::MagicModel::GetSingleton()->Get();
		auto*        qs = Game::QuickSlots::GetSingleton();
		const auto   views = qs->Views();
		const auto&  sk = MS();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float  w = std::floor(std::clamp(disp.x * 0.46f, 520.0f, 900.0f));
		const float  h = std::floor(std::clamp(disp.y * 0.66f, 420.0f, 900.0f));
		const ImVec2 pos(std::floor((disp.x - w) * 0.5f), std::floor((disp.y - h) * 0.5f));
		panelPos_ = pos;
		panelSize_ = ImVec2(w, h);
		ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, static_cast<int>(110 * std::clamp(Core::ConfigManager::GetSingleton()->Get().inventoryWorldDimAround, 0.0f, 1.0f) / 0.67f)));
		ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
		                                    ImGuiWindowFlags_NoSavedSettings;
		if (ImGui::Begin("##EleriumFavorites", nullptr, kFlags)) {
			auto* dl = ImGui::GetWindowDrawList();
			{
				const ImU32 bg = SkinCol(sk.panelBg, std::clamp(Core::ConfigManager::GetSingleton()->Get().inventoryPanelOpacity, 0.3f, 1.0f));
				ImGui::GetBackgroundDrawList()->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), bg, sk.panelRounding);
				ImGui::GetBackgroundDrawList()->AddRect(pos, ImVec2(pos.x + w, pos.y + h), SkinCol(sk.frame, 0.85f), sk.panelRounding, 0, std::max(1.0f, sk.borderWidth * 1.2f));
			}
			// header
			ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.2f);
			ImGui::TextColored(sk.gold, "%s", Tr("Favourites", "Избранное"));
			ImGui::PopFont();
			ImGui::SameLine(0, 18);
			ImGui::SetNextItemWidth(std::min(260.0f, w * 0.35f));
			ImGui::InputTextWithHint("##favsearch", Tr("Search...", "Поиск..."), &favSearch_);
			ImGui::SameLine(w - 30.0f - 34.0f * Big());
			bool close = ImGui::Button("✕##favclose", ImVec2(34.0f * Big(), 0));
			const std::string q = FormUtils::ToLower(FormUtils::Trim(favSearch_));
			auto match = [&](const std::string& a_name) { return q.empty() || FormUtils::ToLower(a_name).contains(q); };

			int hoverQuick = -1;         // what 1-9 would put on a quick slot
			RE::FormID hoverForm = 0;
			const float cell = std::floor(52.0f * std::clamp(sk.quickCell, 0.6f, 1.6f));
			const float gap = 5.0f;
			const char* hint = Tr("LMB use / right hand   RMB left hand   1-9 over it: onto that quick slot   Esc, Tab, Q: close",
				"ЛКМ применить / в правую   ПКМ в левую   1-9 над ним: в этот быстрый слот   Esc, Tab, Q: закрыть");
			const float hintH = MS().showHints ? ImGui::CalcTextSize(hint, nullptr, false, ImGui::GetContentRegionAvail().x).y + ImGui::GetStyle().ItemSpacing.y : 0.0f;
			ImGui::BeginChild("##favbody", ImVec2(0, -std::max(ImGui::GetFrameHeightWithSpacing(), hintH) - 4));
			const float avail = ImGui::GetContentRegionAvail().x;
			const int   cols = std::max(1, static_cast<int>((avail + gap) / (cell + gap)));

			// a cell: background and frame in the skin, a picture drawn by the caller; returns hovered
			auto cellAt = [&](const char* a_id, bool a_on, bool a_dim) {
				const ImVec2 p0 = ImGui::GetCursorScreenPos();
				const ImVec2 p1(p0.x + cell, p0.y + cell);
				ImGui::InvisibleButton(a_id, ImVec2(cell, cell), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
				const bool   hov = ImGui::IsItemHovered();
				const ImVec4 tc = hov ? sk.cellTopHover : sk.cellTop;
				dl->AddRectFilledMultiColor(p0, p1, SkinCol(tc), SkinCol(tc), SkinBottom(tc, sk.cellBottom), SkinBottom(tc, sk.cellBottom));
				dl->AddRect(p0, p1, a_on ? SkinCol(sk.gold, 0.95f) : SkinCol(hov ? sk.cellEdgeHover : sk.cellEdge, a_dim ? 0.6f : 1.0f), sk.cellRounding, 0,
					sk.borderWidth * (a_on ? 1.8f : 1.0f));
				return hov;
			};
			auto badge = [&](ImVec2 a_p1, const std::string& a_t, ImU32 a_col) {
				const ImVec2 ts = ImGui::CalcTextSize(a_t.c_str());
				dl->AddRectFilled(ImVec2(a_p1.x - ts.x - 6, a_p1.y - ts.y - 3), ImVec2(a_p1.x - 1, a_p1.y - 1), IM_COL32(0, 0, 0, 190), 3.0f);
				dl->AddText(ImVec2(a_p1.x - ts.x - 4, a_p1.y - ts.y - 2), a_col, a_t.c_str());
			};
			auto section = [&](const char* a_title) {
				ImGui::Spacing();
				ImGui::TextColored(sk.gold, "%s", a_title);
				const float y = ImGui::GetCursorScreenPos().y;
				dl->AddLine(ImVec2(ImGui::GetCursorScreenPos().x, y), ImVec2(ImGui::GetCursorScreenPos().x + avail, y), SkinCol(sk.frame, 0.35f));
				ImGui::Dummy(ImVec2(0, 4));
			};

			// --- quick slots
			section(Tr("Quick slots", "Быстрые слоты"));
			{
				const auto cfg = Core::ConfigManager::GetSingleton()->Get();
				int col = 0;
				for (int i = 0; i < Game::QuickSlots::kCount; ++i) {
					const auto& v = views[static_cast<std::size_t>(i)];
					if (v.id != 0 && !match(v.name)) continue;
					if (col) ImGui::SameLine(0, gap);
					ImGui::PushID(7000 + i);
					const ImVec2 p0 = ImGui::GetCursorScreenPos();
					const bool   hov = cellAt("##fq", v.equipped, v.id == 0);
					const ImVec2 p1(p0.x + cell, p0.y + cell);
					if (v.id) DrawQuickIcon(dl, v, ImVec2(p0.x + 3, p0.y + 3), ImVec2(p1.x - 3, p1.y - 3), v.missing ? 0.35f : 1.0f);
					else dl->AddText(ImVec2(p0.x + 5, p0.y + 3), SkinCol(Theme::kMuted, 0.6f), std::to_string(i + 1).c_str());
					if (v.count >= 0 && v.id) badge(p1, std::to_string(v.count), v.count > 0 ? SkinCol(sk.title) : SkinCol(sk.bad));
					if (const int key = cfg.quickKeys[static_cast<std::size_t>(i)]; key && v.id) {
						const std::string kt = Utils::KeyCodes::FormatKeyCap(static_cast<int>(key));
						dl->AddText(ImVec2(p0.x + 4, p0.y + 2), SkinCol(sk.gold), kt.c_str());
					}
					if (hov && v.id) {
						ImGui::SetTooltip("%s\n%s", v.name.c_str(), Tr("LMB: use", "ЛКМ: применить"));
						if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) qs->RequestUse(i);
					}
					ImGui::PopID();
					col = (col + 1) % cols;
				}
			}

			// --- profiles
			section(Tr("Outfits and weapon sets", "Комплекты одежды и оружия"));
			{
				auto* lo = Game::Loadouts::GetSingleton();
				for (int row = 0; row < 2; ++row) {
					const auto r = static_cast<Game::LoadoutRow>(row);
					ImGui::AlignTextToFramePadding();
					ImGui::TextColored(Theme::kMuted, "%s", row == 0 ? Tr("Outfit", "Одежда") : Tr("Weapons", "Оружие"));
					const int active = lo->Active(r);
					for (int k = 0; k < Game::Loadouts::Profiles(r); ++k) {
						ImGui::SameLine(k == 0 ? 90.0f * Big() : 0.0f, k == 0 ? -1.0f : 4.0f);
						if (k && ImGui::GetContentRegionAvail().x < 34.0f * Big()) {  // no room left: the next line
							ImGui::NewLine();
							ImGui::SetCursorPosX(90.0f * Big());
						}
						const bool on = k == active;
						const bool empty = lo->IsEmpty(r, k);
						if (on) Theme::PushActiveButtonStyle();
						ImGui::BeginDisabled(empty && !on);
						if (ImGui::Button(std::format("{}##lo{}{}", k + 1, row, k).c_str(), ImVec2(34.0f * Big(), 0)) && !on) lo->RequestSelect(r, k);
						ImGui::EndDisabled();
						if (on) Theme::PopActiveButtonStyle();
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
							std::string tip;
							for (const auto& n : lo->Describe(r, k)) tip += n + "\n";
							ImGui::SetTooltip("%s", tip.empty() ? Tr("(empty)", "(пусто)") : tip.c_str());
						}
					}
				}
			}

			// --- favourite items
			section(Tr("Favourite items", "Избранные предметы"));
			{
				int col = 0, shown = 0;
				for (const auto& it : snap.items) {
					if (!it.favorite || !match(it.name)) continue;
					if (col) ImGui::SameLine(0, gap);
					PushKeyId(it.key);
					const ImVec2 p0 = ImGui::GetCursorScreenPos();
					const bool   worn = it.worn || it.wornLeft;
					const bool   hov = cellAt("##fi", worn, false);
					const ImVec2 p1(p0.x + cell, p0.y + cell);
					DrawItemImage(dl, it, ImVec2(p0.x + 4, p0.y + 4), ImVec2(p1.x - 4, p1.y - 4), 1.0f, true);
					if (it.count > 1) badge(p1, std::to_string(it.count), SkinCol(sk.title));
					if (worn) dl->AddText(ImVec2(p0.x + 4, p0.y + 2), SkinCol(sk.worn), it.wornLeft && !it.worn ? "L" : "E");
					if (hov) {
						ItemTooltip(it);
						hoverForm = it.formId;
						if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) model->Use(it, false);
						if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) model->Use(it, it.category == InvCategory::Weapons);
					}
					ImGui::PopID();
					col = (col + 1) % cols;
					++shown;
				}
				if (!shown) ImGui::TextColored(Theme::kMuted, "%s", Tr("Mark items with F in the bag.", "Отмечайте предметы клавишей F в сумке."));
			}

			// --- favourite spells and shouts
			section(Tr("Favourite magic", "Избранная магия"));
			{
				int col = 0, shown = 0;
				for (const auto& e : mag.entries) {
					if (!e.favorite || !match(e.name)) continue;
					if (col) ImGui::SameLine(0, gap);
					ImGui::PushID(static_cast<int>(e.formId));
					const ImVec2 p0 = ImGui::GetCursorScreenPos();
					const bool   on = e.eqLeft || e.eqRight || e.eqVoice;
					const bool   hov = cellAt("##fm", on, false);
					const ImVec2 p1(p0.x + cell, p0.y + cell);
					MagicWindow::DrawEntryIcon(dl, e, ImVec2(p0.x + 4, p0.y + 4), ImVec2(p1.x - 4, p1.y - 4), 1.0f);
					if (e.eqLeft || e.eqRight) dl->AddText(ImVec2(p0.x + 4, p0.y + 2), SkinCol(sk.worn), e.eqLeft && e.eqRight ? "LR" : e.eqLeft ? "L" : "R");
					if (hov) {
						MagicWindow::EntryTooltip(e);
						if (MagicWindow::CanQuickSlot(e)) hoverForm = e.formId;
						if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) Game::MagicModel::GetSingleton()->RequestEquip(e.formId, 1);
						if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) Game::MagicModel::GetSingleton()->RequestEquip(e.formId, 0);
					}
					ImGui::PopID();
					col = (col + 1) % cols;
					++shown;
				}
				if (!shown) ImGui::TextColored(Theme::kMuted, "%s", Tr("Mark spells with F on the magic page.", "Отмечайте заклинания клавишей F на странице магии."));
			}
			(void)hoverQuick;
			ImGui::EndChild();

			// 1-9 over an entry: onto that quick slot
			if (hoverForm && !ImGui::GetIO().WantTextInput) {
				for (int k = 0; k < 9; ++k) {
					if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + k), false)) {
						qs->Set(k, hoverForm);
						RE::PlaySound("UIFavorite");
					}
				}
			}
			if (MS().showHints) {
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextColored(Theme::kMuted, "%s", hint);
				ImGui::PopTextWrapPos();
			}
			const bool typing = ImGui::GetIO().WantTextInput;
			if (!typing && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_Tab, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false))) close = true;
			if (close) InventoryMenu::RequestClose();
			wantsText_ = typing;
			popupOpen_ = false;
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
	}
}
