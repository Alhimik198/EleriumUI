#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"

namespace Elerium::UI
{
	void InventoryWindow::DrawSlot(EquipSlotKind a_slot, const char* a_label, ImVec2 a_size)
	{
		auto*       model = InventoryModel::GetSingleton();
		const auto* item = model->EquippedIn(a_slot);
		// a two-handed weapon also fills the left hand: show it ghosted there
		const InvItem* ghost = nullptr;
		if (!item && a_slot == EquipSlotKind::LeftHand) {
			if (const auto* r = model->EquippedIn(EquipSlotKind::RightHand); r && r->twoHanded) ghost = r;
		}
		ImGui::PushID(static_cast<int>(a_slot));
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const ImVec2 p1(p0.x + a_size.x, p0.y + a_size.y);
		ImGui::SetNextItemAllowOverlap();
		ImGui::InvisibleButton("##slot", a_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hovered = ImGui::IsItemHovered();
		auto*      dl = ImGui::GetWindowDrawList();

		// What is being dragged, and can it go here?
		const DragPayload* drag = PeekDrag();
		const InvItem*     dragged = nullptr;
		if (drag) {
			dragged = static_cast<Src>(drag->src) == Src::Container ? FindContainerItem(drag->id) : FindItem(drag->id);
		}
		const bool fromHere = drag && static_cast<Src>(drag->src) == Src::Slot && drag->slot == a_slot;
		const bool can = dragged && !fromHere && InventoryModel::CanEquipIn(*dragged, a_slot);
		// a spell from the magic pane: the hands take it (what the hand held goes back to the bag)
		const bool hand = a_slot == EquipSlotKind::RightHand || a_slot == EquipSlotKind::LeftHand;
		const Game::MagicEntry* magicDragged = nullptr;
		if (const auto* mp = ImGui::GetDragDropPayload(); mp && mp->IsDataType(kMagicPayload) && mp->DataSize == sizeof(RE::FormID)) {
			magicDragged = MagicWindow::FindEntry(*static_cast<const RE::FormID*>(mp->Data));
		}
		const bool canMagic = hand && magicDragged && MagicWindow::IsHandSpell(*magicDragged);
		// the spell in this hand, when no weapon is
		const Game::MagicEntry* spell = (!item && !ghost && hand) ? MagicWindow::EquippedIn(a_slot == EquipSlotKind::RightHand ? 1 : 0) : nullptr;
		// hovering an item in the bag shows where it would go
		const InvItem* hoverItem = drag ? nullptr : FindItem(lastHoveredId_);
		const bool     hint = hoverItem && !(hoverItem->worn || hoverItem->wornLeft) && InventoryModel::CanEquipIn(*hoverItem, a_slot);

		// framed, warm slot (reddish when filled), rarity shown by the frame glow
		const auto&  sk = MS();
		const ImVec4 spellTop = hovered ? ImVec4(std::min(1.0f, sk.spellTop.x * 1.3f), std::min(1.0f, sk.spellTop.y * 1.3f), std::min(1.0f, sk.spellTop.z * 1.25f), sk.spellTop.w) : sk.spellTop;
		const ImVec4 topC = item ? (hovered ? sk.slotTopHover : sk.slotTop) : spell ? spellTop : (hovered ? sk.emptyTopHover : sk.emptyTop);
		const ImU32  top = SkinCol(topC);
		const ImU32  bot = SkinBottom(topC, item ? sk.slotBottom : spell ? sk.spellBottom : sk.emptyBottom);
		dl->AddRectFilledMultiColor(p0, p1, top, top, bot, bot);
		if (item && (item->enchanted || item->quest)) Glow(dl, p0, p1, RarityColor(*item), 3.0f, 0.8f);
		else dl->AddRect(p0, p1, SkinCol(item ? sk.slotEdge : spell ? sk.spellEdge : sk.emptyEdge), sk.slotRounding, 0, sk.borderWidth);
		if (sk.innerShadow > 0.01f) dl->AddRect(ImVec2(p0.x + 3, p0.y + 3), ImVec2(p1.x - 3, p1.y - 3), IM_COL32(0, 0, 0, static_cast<int>(std::min(255.0f, 90 * sk.innerShadow))), std::max(0.0f, sk.slotRounding - 1.0f));

		if (item) {
			const float pad = std::min(a_size.x, a_size.y) * 0.1f;
			DrawItemImage(dl, *item, ImVec2(p0.x + pad, p0.y + pad), ImVec2(p1.x - pad, p1.y - pad), fromHere ? 0.3f : 1.0f, true);
			if (a_slot == EquipSlotKind::Ammo && item->count > 1) {
				// how many are nocked
				const std::string cnt = item->count >= 10000 ? std::format("{}k", item->count / 1000) : std::to_string(item->count);
				const ImVec2      ts = ImGui::CalcTextSize(cnt.c_str());
				TextShadowed(dl, ImVec2(p1.x - ts.x - 4, p1.y - ts.y - 3), SkinCol(MS().label), cnt.c_str());
			}
			if (hovered && !drag) {
				hoveredId_ = item->key;
				ItemTooltip(*item, Src::Slot);
			}
			if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) selectedId_ = item->key;
			if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				model->Unequip(*item, a_slot);
				RE::PlaySound("UIMenuFocus");
			}
			if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
				ctxId_ = item->key;
				ctxCell_ = -1;
				openCtx_ = true;
			}
			BeginDragSource(*item, Src::Slot, a_slot);
		} else if (ghost) {
			const float pad = std::min(a_size.x, a_size.y) * 0.1f;
			DrawItemImage(dl, *ghost, ImVec2(p0.x + pad, p0.y + pad), ImVec2(p1.x - pad, p1.y - pad), 0.28f, false);
		} else if (spell) {
			const float pad = std::min(a_size.x, a_size.y) * 0.1f;
			MagicWindow::DrawEntryIcon(dl, *spell, ImVec2(p0.x + pad, p0.y + pad), ImVec2(p1.x - pad, p1.y - pad), 1.0f);
			const int inHand = a_slot == EquipSlotKind::RightHand ? 1 : 0;
			if (hovered && !drag && !magicDragged) MagicWindow::EntryTooltip(*spell, true);
			if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				Game::MagicModel::GetSingleton()->RequestUnequip(spell->formId, inHand);
				RE::PlaySound("UIMenuFocus");
			}
			if (ImGui::BeginDragDropSource()) {
				const RE::FormID id = spell->formId;
				ImGui::SetDragDropPayload(kMagicPayload, &id, sizeof(id));
				if (const auto* mp = ImGui::GetDragDropPayload()) spellDragSrc_ = mp->SourceId;
				spellDragHand_ = inHand;
				const ImVec2 p = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(48, 48));
				MagicWindow::DrawEntryIcon(ImGui::GetWindowDrawList(), *spell, p, ImVec2(p.x + 48, p.y + 48), 1.0f);
				ImGui::SameLine();
				ImGui::TextUnformatted(spell->name.c_str());
				ImGui::EndDragDropSource();
			}
		} else {
			const ImVec2 ts = ImGui::CalcTextSize(a_label);
			dl->AddText(ImVec2(p0.x + (a_size.x - ts.x) * 0.5f, p0.y + (a_size.y - ts.y) * 0.5f), Col(Theme::kMuted, SkinIsLight() ? 1.0f : 0.7f), a_label);
		}

		// drag feedback: valid slots pulse, the rest dim out
		if (can || canMagic) {
			const float pulse = 0.55f + 0.45f * std::sin(pulse_ * 6.0f);
			const bool  over = ImGui::IsMouseHoveringRect(p0, p1);
			dl->AddRectFilled(p0, p1, Col(kCanDrop, over ? 0.22f : 0.08f + 0.06f * pulse), 3.0f);
			Glow(dl, p0, p1, kCanDrop, 3.0f, over ? 1.0f : 0.45f + 0.4f * pulse);
		} else if (drag || magicDragged) {
			dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 150), 3.0f);
		} else if (hint) {
			// hovering an item in the bag lights the slots it can go to, as a drag does
			const float pulse = 0.55f + 0.45f * std::sin(pulse_ * 6.0f);
			dl->AddRectFilled(p0, p1, Col(kCanDrop, 0.06f + 0.05f * pulse), 3.0f);
			Glow(dl, p0, p1, kCanDrop, 3.0f, 0.40f + 0.35f * pulse);
		}
		if (canMagic && ImGui::BeginDragDropTarget()) {
			if (const auto* mp = ImGui::AcceptDragDropPayload(kMagicPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect); mp && mp->DataSize == sizeof(RE::FormID)) {
				const RE::FormID id = *static_cast<const RE::FormID*>(mp->Data);
				if (const auto* e = MagicWindow::FindEntry(id)) {
					const int to = a_slot == EquipSlotKind::RightHand ? 1 : 0;
					const int from = SpellDragHand(*mp);
					if (from != to) {
						// out of the other hand: it moves, it does not double
						if (from >= 0 && !e->twoHanded) Game::MagicModel::GetSingleton()->RequestUnequip(id, from);
						Game::MagicModel::GetSingleton()->RequestEquip(id, e->twoHanded ? 2 : to);
					}
				}
			}
			ImGui::EndDragDropTarget();
		}

		if (can && ImGui::BeginDragDropTarget()) {
			if (const auto* pl = AcceptDrag()) {
				const Src src = static_cast<Src>(pl->src);
				if (src == Src::Container) {
					// Loot straight onto the body: take it, equip it, and the swap goes the way the drag
					// went - what the slot held goes into the container, not the bag.
					if (const auto* ci = FindContainerItem(pl->id); ci && model->IsPickpocket()) {
						model->TakeFromContainer(*ci, 1);  // a pocket: lifted, not put on
					} else if (ci) {
						const InvItem copy = *ci;
						std::vector<InvItem> displaced;
						auto addDisplaced = [&](const InvItem* a_it) {
							if (!a_it || a_it->key == copy.key || a_it->quest) return;
							for (const auto& d : displaced) {
								if (d.key == a_it->key) return;
							}
							displaced.push_back(*a_it);
						};
						addDisplaced(item);
						addDisplaced(ghost);  // a one-hander into the left hand lifts the two-hander out
						if (copy.twoHanded && a_slot == EquipSlotKind::RightHand) addDisplaced(model->EquippedIn(EquipSlotKind::LeftHand));
						model->TakeFromContainer(copy, copy.category == InvCategory::Ammo ? copy.count : 1);
						model->EquipToSlot(copy, a_slot);
						if (!model->IsBarter()) {
							for (const auto& d : displaced) model->StoreInContainer(d, d.category == InvCategory::Ammo ? d.count : 1);
						}
					}
				} else if (const auto* it = FindItem(pl->id)) {
					model->EquipToSlot(*it, a_slot);
				}
				RE::PlaySound("UIMenuFocus");
			}
			ImGui::EndDragDropTarget();
		}
		ImGui::PopID();
	}

	const InvItem* InventoryWindow::ResolveFocus(float a_dt)
	{
		// hoveredId_ is from the previous frame (cells are drawn after the stage)
		const InvItem* focus = FindItem(lastHoveredId_ ? lastHoveredId_ : selectedId_);
		if (!focus) focus = FindItem(selectedId_);
		const Game::ItemKey focusId = focus ? focus->key : 0;
		if (focusId != focusId_) {
			focusId_ = focusId;
			focusTime_ = 0.0f;
		} else {
			focusTime_ += a_dt;
		}
		return focus;
	}

	void InventoryWindow::RenderCharacterColumn(const Game::InvSnapshot& a_snap, const InvItem* a_focus, float a_width, float a_height)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6.0f);
		ImGui::BeginChild("##invchar", ImVec2(a_width, a_height), ImGuiChildFlags_None);  // the sections open below: it scrolls
		ImGui::PopStyleVar();
		auto*        dl = ImGui::GetWindowDrawList();
		const ImVec2 o = ImGui::GetCursorScreenPos();
		const float  cw = ImGui::GetContentRegionAvail().x;
		const float  fs = ImGui::GetFontSize();

		// --- level badge + name ---
		const float  d = 21.0f * Big();
		const ImVec2 c(o.x + d + 1, o.y + d + 1);
		dl->AddQuadFilled(ImVec2(c.x, c.y - d), ImVec2(c.x + d, c.y), ImVec2(c.x, c.y + d), ImVec2(c.x - d, c.y), IM_COL32(16, 15, 14, 255));
		dl->AddQuad(ImVec2(c.x, c.y - d), ImVec2(c.x + d, c.y), ImVec2(c.x, c.y + d), ImVec2(c.x - d, c.y), Col(kFrame), 1.5f);
		{
			const std::string lv = std::to_string(a_snap.level);
			ImGui::PushFont(nullptr, fs * 1.15f);
			const ImVec2 ts = ImGui::CalcTextSize(lv.c_str());
			dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), Col(kGoldText), lv.c_str());
			ImGui::PopFont();
		}
		const float tx = o.x + d * 2 + 12;
		ImGui::SetCursorScreenPos(ImVec2(tx, o.y));
		ImGui::PushFont(nullptr, fs * 1.25f);
		std::string name = a_snap.playerName.empty() ? std::string(Tr("Player", "Игрок")) : a_snap.playerName;
		ImGui::TextColored(MS().title, "%s", name.c_str());
		ImGui::PopFont();
		ImGui::SetCursorScreenPos(ImVec2(tx, ImGui::GetCursorScreenPos().y - 2));
		{
			const std::string line = std::format("{} {}{}{}", Tr("Level", "Уровень"), a_snap.level, a_snap.raceName.empty() ? "" : "  ·  ", a_snap.raceName);
			TextFit(dl, ImGui::GetCursorScreenPos(), o.x + cw - tx, fs, 0.0f, Col(Theme::kMuted), line.c_str());
			ImGui::Dummy(ImVec2(1, fs));
		}
		// progress to the next level
		{
			const float y = o.y + d * 2 + 4;
			dl->AddRectFilled(ImVec2(tx, y), ImVec2(o.x + cw, y + 3), IM_COL32(30, 28, 26, 255), 1.5f);
			dl->AddRectFilled(ImVec2(tx, y), ImVec2(tx + (o.x + cw - tx) * a_snap.levelProgress, y + 3), Col(kGoldText, 0.9f), 1.5f);
			if (a_snap.xpNext > 0.0f && ImGui::IsMouseHoveringRect(ImVec2(tx, o.y), ImVec2(o.x + cw, y + 6)) && ImGui::IsWindowHovered()) {
				ImGui::SetTooltip("%s: %.0f / %.0f", Tr("Experience", "Опыт"), a_snap.xp, a_snap.xpNext);
			}
		}
		ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + d * 2 + 16));
		HLine(dl, o.x, o.x + cw, ImGui::GetCursorScreenPos().y);
		ImGui::Dummy(ImVec2(cw, 8));

		if (MS().showStats) {
		// --- headline stats ---
		auto big = [&](HUD::IconId a_icon, const char* a_label, const std::string& a_value, const ImVec4& a_tint) {
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const float  r = 17.0f * Big();
			const ImVec2 cc(p.x + r + 2, p.y + r + 2);
			dl->AddCircleFilled(cc, r, IM_COL32(20, 19, 18, 255), 24);
			dl->AddCircle(cc, r, Col(kFrame, 0.8f), 24, 1.2f);
			HUD::IconRenderer::GetSingleton()->DrawIcon(dl, a_icon, ImVec2(cc.x - r * 0.6f, cc.y - r * 0.6f), ImVec2(cc.x + r * 0.6f, cc.y + r * 0.6f), Col(a_tint));
			TextFit(dl, ImVec2(p.x + r * 2 + 12, p.y), cw - r * 2 - 12, fs, 0.0f, SkinCol(MS().label), a_label);
			dl->AddText(ImVec2(p.x + r * 2 + 12, p.y + fs + 1), Col(kGoldText), a_value.c_str());
			ImGui::Dummy(ImVec2(cw, r * 2 + 8));
		};
		if (a_snap.damageLeft > 0.0f) {
			big(HUD::IconId::Sword, Tr("Damage (right / left)", "Урон (правая / левая)"), std::format("{:.0f} / {:.0f}", a_snap.damageRight, a_snap.damageLeft), ImVec4(0.85f, 0.85f, 0.85f, 1));
		} else {
			big(HUD::IconId::Sword, Tr("Damage", "Урон"), std::format("{:.0f}", a_snap.damageRight), ImVec4(0.85f, 0.85f, 0.85f, 1));
		}
		big(HUD::IconId::Armor, Tr("Armor", "Броня"), std::format("{:.0f}", a_snap.armorRating), ImVec4(0.75f, 0.80f, 0.90f, 1));
		big(HUD::IconId::Health, Tr("Health", "Здоровье"), std::format("{:.0f} / {:.0f}", a_snap.health, a_snap.healthMax), ImVec4(0.92f, 0.36f, 0.36f, 1));

		// --- secondary stats (label left, value right) ---
		HLine(dl, o.x, o.x + cw, ImGui::GetCursorScreenPos().y + 2);
		ImGui::Dummy(ImVec2(cw, 8));
		auto row = [&](const char* a_label, const std::string& a_value, const ImVec4& a_col) {
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const ImVec2 ts = ImGui::CalcTextSize(a_value.c_str());
			TextFit(dl, ImVec2(p.x + 6, p.y), std::max(20.0f, cw - ts.x - 20), fs, 0.0f, SkinCol(MS().label), a_label);
			dl->AddText(ImVec2(p.x + cw - ts.x - 6, p.y), Col(SkinInk(a_col)), a_value.c_str());
			ImGui::Dummy(ImVec2(cw, fs + 9));
		};
		row(Tr("Magicka", "Магия"), std::format("{:.0f} / {:.0f}", a_snap.magicka, a_snap.magickaMax), MS().magicka);
		row(Tr("Stamina", "Запас сил"), std::format("{:.0f} / {:.0f}", a_snap.stamina, a_snap.staminaMax), ImVec4(0.45f, 0.85f, 0.45f, 1));
		const bool over = a_snap.carry > a_snap.carryMax;
		row(Tr("Carry weight", "Груз"), std::format("{:.0f} / {:.0f}", a_snap.carry, a_snap.carryMax),
			over ? Theme::kBad : (a_snap.carryMax > 0 && a_snap.carry / a_snap.carryMax > 0.85f ? Theme::kAmber : kGoldText));

		// --- the rest of the sheet in sections that open and close (remembered while the game runs) ---
		auto section = [&](const char* a_id, const char* a_label, bool a_def) {
			ImGuiStorage* st = ImGui::GetStateStorage();
			const ImGuiID id = ImGui::GetID(a_id);
			bool          open = st->GetBool(id, a_def);
			HLine(dl, o.x, o.x + cw, ImGui::GetCursorScreenPos().y + 2);
			ImGui::Dummy(ImVec2(cw, 4));
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::PushID(a_id);
			if (ImGui::InvisibleButton("##sec", ImVec2(cw, fs + 8))) {
				open = !open;
				st->SetBool(id, open);
			}
			const bool hv = ImGui::IsItemHovered();
			ImGui::PopID();
			ImGui::RenderArrow(dl, ImVec2(p.x + 4, p.y + 4 + fs * 0.1f), hv ? Col(kGoldText) : SkinCol(MS().label), open ? ImGuiDir_Down : ImGuiDir_Right, 0.7f);
			TextFit(dl, ImVec2(p.x + 6 + fs, p.y + 3), cw - fs - 8, fs, 0.0f, hv ? Col(kGoldText) : SkinCol(MS().title), a_label);
			return open;
		};
		// two label / value pairs a row
		auto pair2 = [&](int a_i, const char* a_label, const std::string& a_value, const ImVec4& a_col) {
			const float  half = cw * 0.5f;
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const float  x = p.x + (a_i % 2) * half;
			const ImVec2 ts = ImGui::CalcTextSize(a_value.c_str());
			TextFit(dl, ImVec2(x + 6, p.y), std::max(16.0f, half - ts.x - 18), fs, 0.0f, SkinCol(MS().label), a_label);
			dl->AddText(ImVec2(x + half - ts.x - 8, p.y), Col(SkinInk(a_col)), a_value.c_str());
			if (a_i % 2 == 1) ImGui::Dummy(ImVec2(cw, fs + 7));
		};
		auto signCol = [](float a_v) { return a_v > 0.05f ? Theme::kGood : a_v < -0.05f ? Theme::kBad : Theme::kMuted; };

		if (section("res", Tr("Resistances", "Сопротивления"), true)) {
			const char* names[] = { Tr("Magic", "Магия"), Tr("Fire", "Огонь"), Tr("Frost", "Холод"), Tr("Shock", "Электричество"), Tr("Poison", "Яд"), Tr("Disease", "Болезни") };
			for (int i = 0; i < 6; ++i) pair2(i, names[i], std::format("{:.0f}%", a_snap.resist[i]), signCol(a_snap.resist[i]));
		}
		if (section("body", Tr("Regeneration and combat", "Восстановление и бой"), false)) {
			const char* names[] = { Tr("Health", "Здоровье"), Tr("Magicka", "Магия"), Tr("Stamina", "Запас сил") };
			const std::string unit = Tr("%/s", "%/с");
			for (int i = 0; i < 3; ++i) row(names[i], std::format("{:.1f} {}", a_snap.regen[i], unit), kGoldText);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Of the maximum, a second (out of combat).", "От максимума в секунду (вне боя)."));
			row(Tr("Movement speed", "Скорость движения"), std::format("{:.0f}%", a_snap.speedMult), a_snap.speedMult < 99.5f ? Theme::kBad : kGoldText);
			row(Tr("Attack speed", "Скорость атаки"), std::format("x{:.2f}", a_snap.weaponSpeed), kGoldText);
			row(Tr("Critical chance", "Шанс крита"), std::format("{:.0f}%", a_snap.critChance), kGoldText);
		}
		if (!a_snap.skills.empty() && section("skills", Tr("Skills", "Навыки"), false)) {
			for (const auto& s : a_snap.skills) {
				const ImVec2      p = ImGui::GetCursorScreenPos();
				const std::string nm = s.legendary > 0 ? std::format("{} ★{}", s.name, s.legendary) : s.name;
				dl->AddText(ImVec2(p.x + 6, p.y), SkinCol(MS().label), nm.c_str());
				const float       d2 = s.level - s.base;
				const std::string lv = std::format("{:.0f}", s.level);
				const ImVec2      ts = ImGui::CalcTextSize(lv.c_str());
				dl->AddText(ImVec2(p.x + cw - ts.x - 6, p.y), Col(d2 > 0.5f ? Theme::kGood : d2 < -0.5f ? Theme::kBad : kGoldText), lv.c_str());
				const float by = p.y + fs + 2;
				dl->AddRectFilled(ImVec2(p.x + 6, by), ImVec2(p.x + cw - 6, by + 2), IM_COL32(30, 28, 26, 255));
				dl->AddRectFilled(ImVec2(p.x + 6, by), ImVec2(p.x + 6 + (cw - 12) * s.progress, by + 2), Col(kGoldText, 0.75f));
				ImGui::Dummy(ImVec2(cw, fs + 8));
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s\n%s: %.0f   %s: %.0f\n%s: %.0f%%%s", s.name.c_str(), Tr("Level", "Уровень"), s.base,
						Tr("now", "сейчас"), s.level, Tr("To the next", "До следующего"), s.progress * 100.0f,
						s.legendary > 0 ? std::format("\n{}: {}", Tr("Made legendary", "Сделан легендарным"), s.legendary).c_str() : "");
				}
			}
		}
		if (section("misc", Tr("Other", "Прочее"), false)) {
			row(Tr("Experience", "Опыт"), std::format("{:.0f} / {:.0f}", a_snap.xp, a_snap.xpNext), kGoldText);
			row(Tr("Perk points", "Очки перков"), std::to_string(a_snap.perkPoints), a_snap.perkPoints > 0 ? Theme::kGood : kGoldText);
			row(Tr("Dragon souls", "Души драконов"), std::to_string(a_snap.dragonSouls), kGoldText);
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw);
			ImGui::TextColored(MS().label, "%s", Tr("Bounty", "Награда за голову"));
			if (a_snap.bounties.empty()) {
				ImGui::TextColored(Theme::kMuted, "  %s", Tr("none", "нет"));
			}
			for (const auto& [hold, gold] : a_snap.bounties) ImGui::TextColored(Theme::kBad, "  %s: %d", hold.c_str(), gold);
			ImGui::TextColored(MS().label, "%s", Tr("Abilities (the standing stone and others)", "Способности (камень-хранитель и другие)"));
			if (a_snap.abilities.empty()) ImGui::TextColored(Theme::kMuted, "  %s", Tr("none", "нет"));
			for (const auto& a : a_snap.abilities) ImGui::TextColored(kGoldText, "  %s", a.c_str());
			ImGui::PopTextWrapPos();
		}

		}
		// --- focused item card fills the rest ---
		if (a_focus && ImGui::GetContentRegionAvail().y > fs * 3) {
			HLine(dl, o.x, o.x + cw, ImGui::GetCursorScreenPos().y + 2);
			ImGui::Dummy(ImVec2(cw, 8));
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw);
			ImGui::TextColored(a_focus->enchanted || a_focus->quest ? RarityColor(*a_focus) : MS().title, "%s", a_focus->name.c_str());
			ImGui::TextColored(Theme::kMuted, "%s", a_focus->typeText.c_str());
			if (a_focus->rating > 0.0f) {
				const bool weap = a_focus->category == InvCategory::Weapons || a_focus->category == InvCategory::Ammo;
				ImGui::Text("%s %.0f", weap ? Tr("Damage", "Урон") : Tr("Armor", "Броня"), a_focus->rating);
				if (const auto* cmp = InventoryModel::GetSingleton()->CompareTarget(*a_focus)) {
					const std::string df = Diff(a_focus->rating, cmp->rating);
					if (!df.empty()) {
						ImGui::SameLine(0, 0);
						ImGui::TextColored(a_focus->rating > cmp->rating ? Theme::kGood : Theme::kBad, "%s", df.c_str());
					}
				}
			}
			ImGui::TextColored(Theme::kMuted, "%s %.1f   %s %d", Tr("Weight", "Вес"), a_focus->weight, Tr("Value", "Цена"), a_focus->value);
			if (!a_focus->effectText.empty()) {
				ImGui::TextColored(a_focus->enchanted ? kEnchanted : MS().effect, "%s", a_focus->effectText.c_str());
			}
			ImGui::PopTextWrapPos();
		}
		ImGui::EndChild();
	}

	void InventoryWindow::RenderStage(const InvItem* a_focus, ImVec2 a_s0, ImVec2 a_s1, float a_dt)
	{
		auto*       dl = ImGui::GetWindowDrawList();
		auto*       preview = Game::PlayerPreview::GetSingleton();
		const float pw = a_s1.x - a_s0.x;
		const float ph = a_s1.y - a_s0.y;
		const bool  character = preview->IsActive();
		preview->SetTarget(ImVec4(a_s0.x, a_s0.y, a_s1.x, a_s1.y), ImGui::GetIO().DisplaySize);

		// Character mode: the stage is a window into the world, where the camera has turned
		// around to face the player. The panel background leaves this rect open (DrawPanelBackground).
		stageRect_ = ImVec4(a_s0.x, a_s0.y, a_s1.x, a_s1.y);
		stageHole_ = character;
		if (character) {
			stageReveal_ = preview->IsSettled() ? std::min(1.0f, stageReveal_ + a_dt * 3.0f) : 0.0f;
			// soft vignette so the world blends into the frame
			const ImU32 edge = IM_COL32(8, 7, 7, 200), clear = IM_COL32(8, 7, 7, 0);
			const float vy = ph * 0.16f, vx = pw * 0.10f;
			dl->AddRectFilledMultiColor(a_s0, ImVec2(a_s1.x, a_s0.y + vy), edge, edge, clear, clear);
			dl->AddRectFilledMultiColor(ImVec2(a_s0.x, a_s1.y - vy), a_s1, clear, clear, edge, edge);
			dl->AddRectFilledMultiColor(a_s0, ImVec2(a_s0.x + vx, a_s1.y), edge, clear, clear, edge);
			dl->AddRectFilledMultiColor(ImVec2(a_s1.x - vx, a_s0.y), a_s1, clear, edge, edge, clear);
			// hide the camera swing until the player is framed
			if (stageReveal_ < 1.0f) {
				dl->AddRectFilled(a_s0, a_s1, IM_COL32(8, 7, 7, static_cast<int>(255 * (1.0f - stageReveal_))), 2.0f);
			}
		} else {
			dl->AddRectFilledMultiColor(a_s0, a_s1, SkinCol(MS().stageTop), SkinCol(MS().stageTop), SkinCol(MS().stageBottom), SkinCol(MS().stageBottom));
			dl->AddCircleFilled(ImVec2((a_s0.x + a_s1.x) * 0.5f, a_s1.y - ph * 0.10f), pw * 0.36f, IM_COL32(150, 120, 80, 16), 48);
		}
		Frame(dl, a_s0, a_s1, 0.8f, 2.0f);

		ImGui::SetCursorScreenPos(a_s0);
		ImGui::SetNextItemAllowOverlap();
		ImGui::InvisibleButton("##stage", ImVec2(std::max(pw, 1.0f), std::max(ph, 1.0f)));
		const bool dragging = ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f);
		const ImVec2 dd = ImGui::GetIO().MouseDelta;
		if (character) {
			if (dragging) preview->AddYaw(-dd.x * 0.010f);
			if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) preview->AddZoom(ImGui::GetIO().MouseWheel);
			if (ImGui::IsItemHovered() && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f))) {
				preview->AddLift(-dd.y / std::max(ph, 1.0f));
			}
			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) preview->ResetYaw();
			if (ImGui::IsItemHovered() && !ImGui::GetDragDropPayload()) {
				ImGui::SetTooltip("%s", Tr("Drag to turn, wheel to zoom, right-drag to move up/down, double-click to reset",
					"Тяните - поворот, колесо - приближение, правой кнопкой - вверх/вниз, двойной щелчок - сброс"));
			}
			if (stageReveal_ < 1.0f) {
				const char*  wait = "...";
				const ImVec2 ts = ImGui::CalcTextSize(wait);
				dl->AddText(ImVec2(a_s0.x + (pw - ts.x) * 0.5f, a_s0.y + (ph - ts.y) * 0.5f), Col(Theme::kMuted), wait);
			}
			if (a_focus) {
				const char*  nm = a_focus->name.c_str();
				const ImVec2 ts = ImGui::CalcTextSize(nm, nullptr, false, pw - 16);
				TextShadowed(dl, ImVec2(a_s0.x + std::max(8.0f, (pw - ts.x) * 0.5f), a_s0.y + 8),
					Col(a_focus->enchanted || a_focus->quest ? RarityColor(*a_focus) : MS().title), nm);
			}
			return;
		}

		// Item mode (character view off or unavailable): rotating 3D model of the focused item.
		if (dragging) {
			yaw_ += dd.x * 0.6f;
			pitch_ = std::clamp(pitch_ + dd.y * 0.4f, -60.0f, 60.0f);
		} else {
			yaw_ += a_dt * 22.0f;
		}
		if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
			yaw_ = 0.0f;
			pitch_ = 0.0f;
		}
		if (yaw_ > 360.0f) yaw_ -= 360.0f;

		const auto cfg3d = Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast();
		const bool live = Core::ConfigManager::GetSingleton()->Get().inventoryLivePreview;
		if (a_focus) {
			bool drawn = false;
			// Debounced: sweeping the mouse over the grid must not reload a model every frame.
			if (cfg3d && live && a_focus->obj && focusTime_ > 0.25f) {
				auto* cap = HUD::ItemCapture::GetSingleton();
				cap->RequestLive(a_focus->obj, yaw_, pitch_, ImVec4(0.07f, 0.065f, 0.06f, 1.0f));
				ImTextureID tex{};
				ImVec2      uv0, uv1;
				float       aspect = 1.0f;
				if (cap->GetLive(a_focus->obj, tex, uv0, uv1, aspect)) {
					const float m = 10.0f;
					const float bw = pw - m * 2, bh = ph - m * 2;
					float       iw = bw, ih = bw / std::max(aspect, 0.01f);
					if (ih > bh) {
						ih = bh;
						iw = bh * aspect;
					}
					const ImVec2 q0(a_s0.x + (pw - iw) * 0.5f, a_s0.y + (ph - ih) * 0.5f);
					dl->AddImage(tex, q0, ImVec2(q0.x + iw, q0.y + ih), uv0, uv1, IM_COL32_WHITE);
					drawn = true;
				}
			}
			if (!drawn) {
				const float  m = std::min(pw, ph) * 0.18f;
				const float  side = std::min(pw, ph) - m * 2;
				const ImVec2 q0(a_s0.x + (pw - side) * 0.5f, a_s0.y + (ph - side) * 0.5f);
				DrawItemImage(dl, *a_focus, q0, ImVec2(q0.x + side, q0.y + side), 1.0f, true);
			}
			const char*  nm = a_focus->name.c_str();
			const ImVec2 ts = ImGui::CalcTextSize(nm, nullptr, false, pw - 16);
			TextShadowed(dl, ImVec2(a_s0.x + std::max(8.0f, (pw - ts.x) * 0.5f), a_s0.y + 8),
				Col(a_focus->enchanted || a_focus->quest ? RarityColor(*a_focus) : MS().title), nm);
		} else {
			const char*  hint = Tr("Hover or select an item", "Наведите или выберите предмет");
			const ImVec2 ts = ImGui::CalcTextSize(hint);
			dl->AddText(ImVec2(a_s0.x + (pw - ts.x) * 0.5f, a_s0.y + (ph - ts.y) * 0.5f), Col(Theme::kMuted), hint);
		}
	}

	void InventoryWindow::BuildDollView(const Game::InvSnapshot& a_snap)
	{
		auto* layout = DollLayout::GetSingleton();
		const auto& cells = layout->Cells();
		dollView_.perCell.assign(cells.size(), {});
		dollView_.unplaced.clear();
		dollView_.offers.clear();
		dollView_.worn.clear();
		const std::uint32_t covered = layout->CoveredMask();
		for (const auto& it : a_snap.items) {
			const bool worn = it.worn || it.wornLeft;
			if (IsWearable(it)) {
				if (worn) {
					dollView_.worn.push_back(&it);
					const int pb = layout->PrimaryBit(it.slotMask);
					const int ci = pb >= 0 ? layout->CellForBit(pb) : -1;
					if (ci >= 0) dollView_.perCell[static_cast<std::size_t>(ci)].push_back(&it);
					else dollView_.unplaced.push_back(&it);
				}
				// a slot no cell holds: offer it (worn examples first, then what is in the bag)
				if ((it.slotMask & covered) == 0) {
					const int ob = DollLayout::OfferBit(it.slotMask);
					if (ob >= 0 && !layout->IsDismissed(ob)) {
						auto found = std::ranges::find(dollView_.offers, ob, &DollView::Offer::bit);
						if (found == dollView_.offers.end()) dollView_.offers.push_back({ ob, &it });
						else if (worn && !(found->example->worn || found->example->wornLeft)) found->example = &it;
					}
				}
			} else if (worn && it.extraSlot && it.category != InvCategory::Misc) {
				dollView_.unplaced.push_back(&it);  // worn armour without any body slot
			}
		}
	}

	ImVec2 InventoryWindow::DollCellPos(int a_col, int a_row) const
	{
		const auto& g = dollGeo_;
		const float x = a_col >= 0 ? g.o.x + a_col * (g.ss.x + g.gap) : g.o.x + g.w - g.ss.x + (a_col + 1) * (g.ss.x + g.gap);
		const float y = a_row >= DollLayout::kSideRows ? g.yBottom : g.o.y + a_row * (g.ss.y + g.gapY);
		return ImVec2(std::floor(x), std::floor(y));
	}

	void InventoryWindow::DollGridAt(ImVec2 a_p, int& a_col, int& a_row) const
	{
		const auto& g = dollGeo_;
		if (a_p.y > g.yBottom - g.ss.y * 0.35f) {
			a_row = DollLayout::kSideRows;
		} else {
			a_row = std::clamp(static_cast<int>(std::round((a_p.y - g.ss.y * 0.5f - g.o.y) / (g.ss.y + g.gapY))), 0, DollLayout::kSideRows - 1);
		}
		if (a_p.x < g.o.x + g.w * 0.5f) {
			a_col = std::clamp(static_cast<int>(std::round((a_p.x - g.ss.x * 0.5f - g.o.x) / (g.ss.x + g.gap))), 0, DollLayout::kMaxCol);
		} else {
			const float fromRight = (g.o.x + g.w - g.ss.x * 0.5f) - a_p.x;
			a_col = -1 - std::clamp(static_cast<int>(std::round(fromRight / (g.ss.x + g.gap))), 0, -DollLayout::kMinCol - 1);
		}
	}

	void InventoryWindow::RenderPaperDoll(const InvItem* a_focus, float a_width, float a_height, float a_dt)
	{
		auto* layout = DollLayout::GetSingleton();
		if (!layoutLoaded_) {
			layout->Load();
			layoutLoaded_ = true;
		}
		BuildDollView(InventoryModel::GetSingleton()->Get());

		ImGui::BeginChild("##invdoll", ImVec2(a_width, a_height), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		auto*        dl = ImGui::GetWindowDrawList();
		const ImVec2 o = ImGui::GetCursorScreenPos();
		const float  w = ImGui::GetContentRegionAvail().x;
		const float  h = ImGui::GetContentRegionAvail().y;
		constexpr int R = DollLayout::kSideRows;
		const float  gap = 5.0f;
		const float  weaponGap = 12.0f;
		float        sh = std::floor(std::max(30.0f, (h - gap * R - weaponGap) / (R + 1)));
		float        gapY = gap;
		if (dollTall_) {
			// a doll the whole height of the window: the cells keep a sane size and spread down the sides
			sh = std::floor(std::clamp(w * 0.17f, 30.0f, sh));
			gapY = std::floor(std::max(gap, (h - sh * (R + 1) - weaponGap) / R));
		}
		if (dollCellCfg_ < 0.999f) {
			// smaller cells: the rows keep spreading over the same height
			sh = std::floor(std::max(26.0f, sh * dollCellCfg_));
			gapY = std::floor(std::max(gap, (h - sh * (R + 1) - weaponGap) / R));
		}
		const float  sw = std::floor(std::min(sh * 0.92f, w * 0.15f));
		dollGeo_ = { o, w, h, ImVec2(sw, sh), gap, gapY, o.y + (sh + gapY) * R - gapY + weaponGap };
		const float yBottom = dollGeo_.yBottom;

		// --- stage between the outer columns ---
		const ImVec2 s0(o.x + sw + gap * 2, o.y);
		const ImVec2 s1(o.x + w - (sw + gap) * 2 - gap, yBottom - gap);  // two columns on the right, both clear of the stage
		RenderStage(a_focus, s0, s1, a_dt);

		auto& cells = layout->Cells();
		ImGui::PushFont(nullptr, ImGui::GetFontSize() * 0.82f);
		if (editMode_) {
			// free spots of the grid, so it is clear where a cell can go
			for (int row = 0; row <= R; ++row) {
				for (int col = DollLayout::kMinCol; col <= DollLayout::kMaxCol; ++col) {
					if (!layout->IsFree(col, row)) continue;
					const ImVec2 p = DollCellPos(col, row);
					dl->AddRect(p, ImVec2(p.x + sw, p.y + sh), Col(Theme::kMuted, 0.25f), 3.0f, 0, 1.0f);
				}
			}
		}
		for (int i = 0; i < static_cast<int>(cells.size()); ++i) {
			ImGui::PushID(i);
			const ImVec2 pos = DollCellPos(cells[i].col, cells[i].row);
			if (editMode_) {
				DrawEditCell(i, pos, ImVec2(sw, sh));
			} else if (cells[i].kind == DollCellKind::Biped) {
				DrawDollCell(i, pos, ImVec2(sw, sh));
			} else {
				ImGui::SetCursorScreenPos(pos);
				const auto kind = cells[i].kind == DollCellKind::RightHand ? EquipSlotKind::RightHand
				                  : cells[i].kind == DollCellKind::LeftHand ? EquipSlotKind::LeftHand
				                                                            : EquipSlotKind::Ammo;
				const std::string lbl = layout->DisplayName(cells[i]);
				DrawSlot(kind, lbl.c_str(), ImVec2(sw, sh));
			}
			ImGui::PopID();
		}
		if (!editMode_) DrawDollFan();
		ImGui::PopFont();

		// --- the bottom row's free middle: worn pieces without a cell, else the focused item ---
		{
			float x0 = o.x + sw + gap * 3;
			float x1 = o.x + w - sw - gap * 3;
			for (const auto& c : cells) {
				if (c.row != R) continue;
				const ImVec2 p = DollCellPos(c.col, c.row);
				if (c.col >= 0) x0 = std::max(x0, p.x + sw + gap * 2);
				else x1 = std::min(x1, p.x - gap * 2);
			}
			const auto*    dragNow = PeekDrag();
			const InvItem* dragItem = dragNow && static_cast<Src>(dragNow->src) == Src::Bag ? FindItem(dragNow->id) : nullptr;
			const bool     wantStrip = !dollView_.unplaced.empty() || (dragItem && IsWearable(*dragItem) && (dragItem->slotMask & layout->CoveredMask()) == 0);
			if (!editMode_ && x1 - x0 > 60) {
				if (wantStrip && x1 - x0 > 200) {
					const float mid = std::floor(x0 + (x1 - x0) * 0.42f);
					DrawExtraWorn(ImVec2(x0, yBottom), ImVec2(mid - 4, yBottom + sh), dollView_.unplaced);
					if (MS().showQuickBar) RenderQuickBar(ImVec2(mid + 4, yBottom), ImVec2(x1, yBottom + sh));
				} else if (MS().showQuickBar) {
					RenderQuickBar(ImVec2(x0, yBottom), ImVec2(x1, yBottom + sh));
				}
			} else if (!editMode_ && a_focus && x1 - x0 > 60) {
				const float y0 = yBottom + 2;
				dl->PushClipRect(ImVec2(x0, y0), ImVec2(x1, yBottom + sh), true);
				dl->AddText(ImVec2(x0 + 4, y0), Col(Theme::kMuted), a_focus->typeText.c_str());
				std::string line;
				if (a_focus->rating > 0.0f) {
					const bool weap = a_focus->category == InvCategory::Weapons || a_focus->category == InvCategory::Ammo;
					line = std::format("{} {:.0f}   ", weap ? Tr("Damage", "Урон") : Tr("Armor", "Броня"), a_focus->rating);
				}
				line += std::format("{} {:.1f}   {} {}", Tr("Weight", "Вес"), a_focus->weight, Tr("Value", "Цена"), a_focus->value);
				dl->AddText(ImVec2(x0 + 4, y0 + ImGui::GetFontSize() + 3), SkinCol(Theme::kText), line.c_str());
				dl->PopClipRect();
			}
		}

		// Ctrl + the wheel over the doll's cells (not the character: the wheel zooms it): their size
		{
			bool overCell = false;
			for (const auto& c : cells) {
				const ImVec2 p = DollCellPos(c.col, c.row);
				overCell = overCell || ImGui::IsMouseHoveringRect(ImVec2(p.x - gap, p.y - gap), ImVec2(p.x + sw + gap, p.y + sh + gap));
			}
			float d = dollCellCfg_;
			if (const int r = overCell ? GridWheel(d, 0.05f, 0.6f, 1.0f, true) : 0) {
				auto* lays = InventoryLayouts::GetSingleton();
				if (r == 2) lays->ResetGrid(InvGrid::Doll);
				else lays->SetGridSize(InvGrid::Doll, d);
				dollCellCfg_ = std::clamp(lays->GridSize(InvGrid::Doll), 0.6f, 1.0f);
				QueueCellSave();
			}
		}

		// --- edit button, edit bar, new-slot offers ---
		RenderDollControls(s0, s1);

		// a slot chip from the offers panel dropped anywhere on the doll becomes a cell there
		if (const auto* p = ImGui::GetDragDropPayload(); p && p->IsDataType(kSlotChipPayload)) {
			const ImRect r(o, ImVec2(o.x + w, o.y + h));
			if (ImGui::BeginDragDropTargetCustom(r, ImGui::GetID("##dollchipdrop"))) {
				int col = 0, row = 0;
				DollGridAt(ImGui::GetMousePos(), col, row);
				const ImVec2 at = DollCellPos(col, row);
				dl->AddRect(at, ImVec2(at.x + sw, at.y + sh), Col(kCanDrop), 3.0f, 0, 2.0f);
				if (const auto* acc = ImGui::AcceptDragDropPayload(kSlotChipPayload); acc && acc->DataSize == sizeof(int)) {
					const int bit = *static_cast<const int*>(acc->Data);
					if (!layout->IsFree(col, row)) layout->FindFree(col, row);
					editIdx_ = layout->AddCell(1u << bit, col, row);
					layout->Save();
					openCellMenu_ = true;  // name it straight away
					RE::PlaySound("UIMenuFocus");
				}
				ImGui::EndDragDropTarget();
			}
		}
		RenderDollCellMenu();

		ImGui::SetCursorScreenPos(o);
		ImGui::Dummy(ImVec2(w, h));
		ImGui::EndChild();
	}

	// Cell frame + picture shared by the doll and its group fan.
	void InventoryWindow::DrawDollFrame(ImDrawList* a_dl, ImVec2 a_p0, ImVec2 a_p1, const InvItem* a_item, const InvItem* a_ghost, bool a_hovered, const char* a_label)
	{
		const auto&  sk = MS();
		const ImVec4 topC = a_item ? (a_hovered ? sk.slotTopHover : sk.slotTop) : (a_hovered ? sk.emptyTopHover : sk.emptyTop);
		const ImU32  top = SkinCol(topC);
		const ImU32  bot = SkinBottom(topC, a_item ? sk.slotBottom : sk.emptyBottom);
		a_dl->AddRectFilledMultiColor(a_p0, a_p1, top, top, bot, bot);
		if (a_item && (a_item->enchanted || a_item->quest)) Glow(a_dl, a_p0, a_p1, RarityColor(*a_item), 3.0f, 0.8f);
		else a_dl->AddRect(a_p0, a_p1, SkinCol(a_item ? sk.slotEdge : sk.emptyEdge), sk.slotRounding, 0, sk.borderWidth);
		if (sk.innerShadow > 0.01f) a_dl->AddRect(ImVec2(a_p0.x + 3, a_p0.y + 3), ImVec2(a_p1.x - 3, a_p1.y - 3), IM_COL32(0, 0, 0, static_cast<int>(std::min(255.0f, 90 * sk.innerShadow))), std::max(0.0f, sk.slotRounding - 1.0f));
		const float pad = std::min(a_p1.x - a_p0.x, a_p1.y - a_p0.y) * 0.1f;
		if (a_item) {
			DrawItemImage(a_dl, *a_item, ImVec2(a_p0.x + pad, a_p0.y + pad), ImVec2(a_p1.x - pad, a_p1.y - pad), 1.0f, true);
		} else if (a_ghost) {
			DrawItemImage(a_dl, *a_ghost, ImVec2(a_p0.x + pad, a_p0.y + pad), ImVec2(a_p1.x - pad, a_p1.y - pad), 0.28f, false);
		} else if (a_label) {
			const float  maxW = a_p1.x - a_p0.x - 4;
			// a cell keeps its size: larger words get as large as it has room for, no word broken
			float fz = ImGui::GetFontSize();
			if (Big() > 1.0f) {
				const auto fits = [&](float a_fz) {
					if (ImGui::GetFont()->CalcTextSizeA(a_fz, FLT_MAX, maxW, a_label).y > a_p1.y - a_p0.y - 4.0f) return false;
					for (const char* w = a_label; *w;) {
						const char* e = w;
						while (*e && *e != ' ') ++e;
						if (ImGui::GetFont()->CalcTextSizeA(a_fz, FLT_MAX, 0.0f, w, e).x > maxW) return false;
						w = *e ? e + 1 : e;
					}
					return true;
				};
				while (fz > 11.0f && !fits(fz)) fz -= 1.0f;
			}
			const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fz, FLT_MAX, maxW, a_label);
			a_dl->AddText(ImGui::GetFont(), fz, ImVec2(a_p0.x + std::max(2.0f, (a_p1.x - a_p0.x - ts.x) * 0.5f), a_p0.y + (a_p1.y - a_p0.y - ts.y) * 0.5f),
				Col(Theme::kMuted, SkinIsLight() ? 1.0f : 0.7f), a_label, nullptr, maxW);
		}
	}

	// Worn pieces that would come off if a_mask went on (they share a body slot with it).
	bool InventoryWindow::DollWouldRemove(std::uint32_t a_mask, std::uint32_t a_within) const
	{
		for (const auto* it : dollView_.worn) {
			if ((it->slotMask & a_mask) && (it->slotMask & a_within)) return true;
		}
		return false;
	}

	void InventoryWindow::DollEquip(const InvItem& a_item, Src a_src)
	{
		auto* model = InventoryModel::GetSingleton();
		if (a_src == Src::Container && model->IsPickpocket()) {
			model->TakeFromContainer(a_item, 1);
			RE::PlaySound("UIMenuFocus");
			return;
		}
		if (a_src == Src::Container) {
			// loot straight onto the body: what comes off goes into the container, the way the drag went
			const InvItem copy = a_item;
			std::vector<InvItem> displaced;
			for (const auto* it : dollView_.worn) {
				if ((it->slotMask & copy.slotMask) && !it->quest) displaced.push_back(*it);
			}
			model->TakeFromContainer(copy, 1);
			model->Use(copy, false);
			if (!model->IsBarter()) {
				for (const auto& d : displaced) model->StoreInContainer(d, 1);
			}
		} else if (!(a_item.worn || a_item.wornLeft)) {
			model->Use(a_item, false);
		}
		RE::PlaySound("UIMenuFocus");
	}

	void InventoryWindow::DrawDollCell(int a_idx, ImVec2 a_pos, ImVec2 a_size)
	{
		auto*       layout = DollLayout::GetSingleton();
		auto*       model = InventoryModel::GetSingleton();
		const auto& cell = layout->Cells()[static_cast<std::size_t>(a_idx)];
		const auto& items = dollView_.perCell[static_cast<std::size_t>(a_idx)];
		const InvItem* item = items.empty() ? nullptr : items.front();
		const InvItem* ghost = nullptr;
		if (!item) {
			for (const auto* it : dollView_.worn) {
				if (it->slotMask & cell.slots) {
					ghost = it;
					break;
				}
			}
		}
		ImGui::SetCursorScreenPos(a_pos);
		const ImVec2 p0 = a_pos;
		const ImVec2 p1(p0.x + a_size.x, p0.y + a_size.y);
		ImGui::SetNextItemAllowOverlap();
		ImGui::InvisibleButton("##dcell", a_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hovered = ImGui::IsItemHovered();
		auto*      dl = ImGui::GetWindowDrawList();

		const DragPayload* drag = PeekDrag();
		const InvItem*     dragged = nullptr;
		if (drag) dragged = static_cast<Src>(drag->src) == Src::Container ? FindContainerItem(drag->id) : FindItem(drag->id);
		const bool fromHere = drag && static_cast<Src>(drag->src) == Src::Slot && item && drag->id == item->key;
		const bool can = dragged && !fromHere && IsWearable(*dragged) && (dragged->slotMask & cell.slots) && !(static_cast<Src>(drag->src) == Src::Slot);
		const InvItem* hoverItem = drag ? nullptr : FindItem(lastHoveredId_);
		const bool     hint = hoverItem && IsWearable(*hoverItem) && !(hoverItem->worn || hoverItem->wornLeft) && (hoverItem->slotMask & cell.slots);

		const std::string label = layout->DisplayName(cell);
		DrawDollFrame(dl, p0, p1, item, ghost, hovered, label.c_str());
		if (items.size() > 1) {
			const std::string n = std::to_string(items.size());
			const ImVec2      ts = ImGui::CalcTextSize(n.c_str());
			dl->AddRectFilled(ImVec2(p1.x - ts.x - 8, p0.y + 3), ImVec2(p1.x - 3, p0.y + 5 + ts.y), Col(kCanDrop, 0.9f), 3.0f);
			dl->AddText(ImVec2(p1.x - ts.x - 5, p0.y + 4), IM_COL32(20, 14, 8, 255), n.c_str());
		}
		if (PopCount(cell.slots) > 1) {
			// a group: a small fan mark in the corner
			dl->AddTriangleFilled(ImVec2(p1.x - 9, p1.y - 3), ImVec2(p1.x - 3, p1.y - 3), ImVec2(p1.x - 3, p1.y - 9), Col(kCanDrop, 0.8f));
		}

		if (item && !fromHere) {
			if (hovered && !drag) {
				hoveredId_ = item->key;
				ItemTooltip(*item, Src::Slot);
			}
			if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) selectedId_ = item->key;
			if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				model->Unequip(*item);
				RE::PlaySound("UIMenuFocus");
			}
			if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
				ctxId_ = item->key;
				ctxCell_ = a_idx;
				openCtx_ = true;
			}
			BeginDragSource(*item, Src::Slot);
		} else if (hovered && !drag) {
			if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
				editIdx_ = a_idx;
				openCellMenu_ = true;
			}
			ImGui::SetTooltip("%s\n%s: %s\n%s", label.c_str(), Tr("Body slots", "Слоты тела"), DollLayout::SlotList(cell.slots, true).c_str(),
				Tr("Right-click: edit the cell", "ПКМ: настроить ячейку"));
		}

		// drag feedback: valid cells pulse, red when something comes off; the rest dim out
		if (can) {
			const bool   removes = DollWouldRemove(dragged->slotMask, cell.slots);
			const ImVec4 c = removes ? kStolen : kCanDrop;
			const float  pulse = 0.55f + 0.45f * std::sin(pulse_ * 6.0f);
			const bool   over = ImGui::IsMouseHoveringRect(p0, p1);
			dl->AddRectFilled(p0, p1, Col(c, over ? 0.22f : 0.08f + 0.06f * pulse), 3.0f);
			Glow(dl, p0, p1, c, 3.0f, over ? 1.0f : 0.45f + 0.4f * pulse);
			if (over && removes) {
				for (const auto* it : dollView_.worn) {
					if (it->slotMask & dragged->slotMask) {
						ImGui::SetTooltip("%s: %s", Tr("Comes off", "Будет снято"), it->name.c_str());
						break;
					}
				}
			}
		} else if (drag) {
			dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 150), 3.0f);
		} else if (hint) {
			// as during a drag: valid cells glow, red when something would come off
			const bool   removes = DollWouldRemove(hoverItem->slotMask, cell.slots);
			const ImVec4 c = removes ? kStolen : kCanDrop;
			const float  pulse = 0.55f + 0.45f * std::sin(pulse_ * 6.0f);
			dl->AddRectFilled(p0, p1, Col(c, 0.06f + 0.05f * pulse), 3.0f);
			Glow(dl, p0, p1, c, 3.0f, 0.40f + 0.35f * pulse);
		}
		if (can && ImGui::BeginDragDropTarget()) {
			if (const auto* pl = AcceptDrag()) {
				const Src src = static_cast<Src>(pl->src);
				if (const auto* it = src == Src::Container ? FindContainerItem(pl->id) : FindItem(pl->id)) DollEquip(*it, src);
			}
			ImGui::EndDragDropTarget();
		}

		// a group opens into one cell per slot while the mouse is on it (or a drag is over it)
		if (PopCount(cell.slots) > 1 && (hovered || (can && ImGui::IsMouseHoveringRect(p0, p1)))) {
			fanCell_ = a_idx;
			fanAnchor_ = p0;
			fanAnchorMax_ = p1;
		}
	}

	void InventoryWindow::DrawDollFan()
	{
		auto* layout = DollLayout::GetSingleton();
		if (fanCell_ < 0 || fanCell_ >= static_cast<int>(layout->Cells().size())) {
			fanCell_ = -1;
			return;
		}
		auto*              model = InventoryModel::GetSingleton();
		const auto&        cell = layout->Cells()[static_cast<std::size_t>(fanCell_)];
		std::vector<int>   bits;
		for (int b = 0; b < 32; ++b) {
			if ((cell.slots >> b) & 1u) bits.push_back(b);
		}
		const float  s = std::floor((fanAnchorMax_.y - fanAnchor_.y) * 0.86f);
		const float  gap = 4.0f;
		const float  fw = bits.size() * (s + gap) + gap;
		const bool   toRight = cell.col >= 0;
		const float  x0 = toRight ? fanAnchorMax_.x + 4.0f : fanAnchor_.x - 4.0f - fw;
		float        y0 = fanAnchor_.y + (fanAnchorMax_.y - fanAnchor_.y - s) * 0.5f - gap;
		if (cell.row >= DollLayout::kSideRows) y0 = fanAnchor_.y - s - gap * 3;  // the bottom row opens upwards
		const ImVec2 f0(x0, y0), f1(x0 + fw, y0 + s + gap * 2 + ImGui::GetFontSize());
		auto*        dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(f0, f1, SkinDark(16, 14, 12, 245), 4.0f);
		dl->AddRect(f0, f1, Col(kFrame, 0.85f), 4.0f);

		const DragPayload* drag = PeekDrag();
		const InvItem*     dragged = nullptr;
		if (drag && static_cast<Src>(drag->src) != Src::Slot) dragged = static_cast<Src>(drag->src) == Src::Container ? FindContainerItem(drag->id) : FindItem(drag->id);
		for (std::size_t i = 0; i < bits.size(); ++i) {
			const int      bit = bits[i];
			const InvItem* item = nullptr;
			for (const auto* it : dollView_.worn) {
				if ((it->slotMask >> bit) & 1u) {
					item = it;
					break;
				}
			}
			const ImVec2 p0(x0 + gap + i * (s + gap), y0 + gap);
			const ImVec2 p1(p0.x + s, p0.y + s);
			ImGui::PushID(1000 + bit);
			ImGui::SetCursorScreenPos(p0);
			ImGui::InvisibleButton("##fan", ImVec2(s, s), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
			const bool hovered = ImGui::IsItemHovered();
			// a piece filed elsewhere that also covers this slot is shown ghosted
			const bool primaryHere = item && layout->PrimaryBit(item->slotMask) == bit;
			DrawDollFrame(dl, p0, p1, primaryHere ? item : nullptr, primaryHere ? nullptr : item, hovered, DollLayout::SlotName(30 + bit));
			const std::string num = std::to_string(30 + bit);
			dl->AddText(ImVec2(p0.x + 3, p1.y + 1), Col(Theme::kMuted), num.c_str());
			if (item) {
				if (hovered && !drag) {
					hoveredId_ = item->key;
					ItemTooltip(*item, Src::Slot);
				}
				if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
					model->Unequip(*item);
					RE::PlaySound("UIMenuFocus");
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
					ctxId_ = item->key;
					ctxCell_ = fanCell_;
					openCtx_ = true;
				}
				BeginDragSource(*item, Src::Slot);
			} else if (hovered && !drag) {
				ImGui::SetTooltip("%d  %s", 30 + bit, DollLayout::SlotName(30 + bit));
			}
			const bool can = dragged && IsWearable(*dragged) && ((dragged->slotMask >> bit) & 1u);
			if (can) {
				const bool over = ImGui::IsMouseHoveringRect(p0, p1);
				const bool removes = DollWouldRemove(dragged->slotMask, 1u << bit);
				Glow(dl, p0, p1, removes ? kStolen : kCanDrop, 3.0f, over ? 1.0f : 0.5f);
				if (ImGui::BeginDragDropTarget()) {
					if (const auto* pl = AcceptDrag()) {
						const Src src = static_cast<Src>(pl->src);
						if (const auto* it = src == Src::Container ? FindContainerItem(pl->id) : FindItem(pl->id)) DollEquip(*it, src);
					}
					ImGui::EndDragDropTarget();
				}
			}
			ImGui::PopID();
		}
		// stays open while the mouse is on the group cell or on the fan
		const ImVec2 m = ImGui::GetMousePos();
		auto inside = [&](ImVec2 a, ImVec2 b) { return m.x >= a.x - 4 && m.y >= a.y - 4 && m.x <= b.x + 4 && m.y <= b.y + 4; };
		if (!inside(fanAnchor_, fanAnchorMax_) && !inside(f0, f1)) fanCell_ = -1;
	}

	// Edit mode: a cell is a tile to move about (drag), right-click / double-click to rename or regroup.
	void InventoryWindow::DrawEditCell(int a_idx, ImVec2 a_pos, ImVec2 a_size)
	{
		auto*       layout = DollLayout::GetSingleton();
		auto&       cell = layout->Cells()[static_cast<std::size_t>(a_idx)];
		auto*       dl = ImGui::GetWindowDrawList();
		const bool  moving = editDrag_ == a_idx;
		ImVec2      p0 = a_pos;
		if (moving) {
			const ImVec2 m = ImGui::GetMousePos();
			p0 = ImVec2(m.x - editGrab_.x, m.y - editGrab_.y);
		}
		const ImVec2 p1(p0.x + a_size.x, p0.y + a_size.y);
		ImGui::SetCursorScreenPos(a_pos);
		ImGui::InvisibleButton("##ecell", a_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hovered = ImGui::IsItemHovered();
		if (ImGui::IsItemActivated()) {
			editDrag_ = a_idx;
			editGrab_ = ImVec2(ImGui::GetMousePos().x - a_pos.x, ImGui::GetMousePos().y - a_pos.y);
		}
		if (moving && ImGui::IsItemDeactivated()) {
			int col = cell.col, row = cell.row;
			DollGridAt(ImVec2(p0.x + a_size.x * 0.5f, p0.y + a_size.y * 0.5f), col, row);
			// onto another cell: the two swap places
			for (auto& other : layout->Cells()) {
				if (&other != &cell && other.col == col && other.row == row) {
					other.col = cell.col;
					other.row = cell.row;
				}
			}
			cell.col = col;
			cell.row = row;
			layout->Save();
			editDrag_ = -1;
		}
		if ((ImGui::IsItemClicked(ImGuiMouseButton_Right) || (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) && editDrag_ < 0) {
			editIdx_ = a_idx;
			openCellMenu_ = true;
		}
		const std::string label = layout->DisplayName(cell);
		auto* fg = moving ? ImGui::GetForegroundDrawList() : dl;
		fg->AddRectFilled(p0, p1, IM_COL32(30, 27, 24, moving ? 235 : 255), 3.0f);
		fg->AddRect(p0, p1, Col(hovered || moving ? kCanDrop : kFrame, 0.9f), 3.0f, 0, hovered || moving ? 2.0f : 1.0f);
		const float maxW = a_size.x - 4;
		const ImVec2 ts = ImGui::CalcTextSize(label.c_str(), nullptr, false, maxW);
		fg->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p0.x + std::max(2.0f, (a_size.x - ts.x) * 0.5f), p0.y + 4), Col(Theme::kText), label.c_str(), nullptr, maxW);
		if (cell.kind == DollCellKind::Biped) {
			const std::string nums = DollLayout::SlotList(cell.slots, false);
			const ImVec2      ns = ImGui::CalcTextSize(nums.c_str(), nullptr, false, maxW);
			fg->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p0.x + std::max(2.0f, (a_size.x - ns.x) * 0.5f), p1.y - ns.y - 4), Col(kCanDrop, 0.9f),
				nums.c_str(), nullptr, maxW);
		}
		if (hovered && editDrag_ < 0) {
			ImGui::SetTooltip("%s", Tr("Drag to move (onto another cell: swap). Right-click or double-click: name and slots.",
				"Тяните, чтобы переставить (на другую ячейку - поменять местами). ПКМ или двойной щелчок - имя и слоты."));
		}
	}

	void InventoryWindow::RenderDollControls(ImVec2 a_s0, ImVec2 a_s1)
	{
		auto* layout = DollLayout::GetSingleton();
		// the pencil in the stage's corner switches edit mode
		const ImVec2 pencil(26.0f * Big(), 24.0f * Big());
		ImGui::SetCursorScreenPos(ImVec2(a_s1.x - pencil.x - 4, a_s0.y + 4));
		const bool editWasOn = editMode_;  // the button below flips it: pop what was pushed
		if (editWasOn) Theme::PushActiveButtonStyle();
		if (ImGui::Button("✎##dolledit", pencil)) {
			editMode_ = !editMode_;
			editDrag_ = -1;
		}
		if (editWasOn) Theme::PopActiveButtonStyle();
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Arrange the doll's cells", "Настроить ячейки куклы"));

		if (editMode_) {
			ImGui::SetCursorScreenPos(ImVec2(a_s0.x + 6, a_s0.y + 4));
			if (ImGui::Button(Tr("+ Cell", "+ Ячейка"))) ImGui::OpenPopup("##dolladd");
			ImGui::SameLine();
			if (ImGui::Button(Tr("Reset", "Сбросить"))) ImGui::OpenPopup("##dollreset");
			ImGui::SameLine();
			if (ImGui::Button(Tr("Done", "Готово"))) editMode_ = false;
			if (ImGui::BeginPopup("##dolladd")) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("A body slot for a new cell (taken from its old cell)", "Слот тела для новой ячейки (уйдёт из прежней)"));
				ImGui::Separator();
				for (int b = 0; b < 32; ++b) {
					if (b == 20 || b == 21) continue;  // 50 / 51: dismemberment
					const int    owner = layout->CellForBit(b);
					const std::string ownerName = owner >= 0 ? layout->DisplayName(layout->Cells()[static_cast<std::size_t>(owner)]) : std::string();
					const std::string lbl = owner >= 0 ? std::format("{}  {}   ({})", 30 + b, DollLayout::SlotName(30 + b), ownerName)
					                                   : std::format("{}  {}", 30 + b, DollLayout::SlotName(30 + b));
					if (ImGui::Selectable(lbl.c_str())) {
						int col = 0, row = 0;
						layout->FindFree(col, row);
						editIdx_ = layout->AddCell(1u << b, col, row);
						layout->Save();
						openCellMenu_ = true;
					}
				}
				ImGui::EndPopup();
			}
			if (ImGui::BeginPopup("##dollreset")) {
				ImGui::TextUnformatted(Tr("Put every cell back the way it came, and drop your own?", "Вернуть все ячейки как было и убрать ваши?"));
				if (ImGui::Button(Tr("Reset", "Сбросить"))) {
					layout->ResetToDefault();
					layout->Save();
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (ImGui::Button(Tr("Cancel", "Отмена"))) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
			return;
		}

		RenderLoadoutSwitchers(a_s0, a_s1);

		// --- new slots: a card of chips the player drags onto the doll ---
		if (dollView_.offers.empty()) return;
		auto*       dl = ImGui::GetWindowDrawList();
		const float fs = ImGui::GetFontSize();
		const float cardW = std::min(a_s1.x - a_s0.x - 44.0f, 300.0f);
		const int   shown = std::min<int>(static_cast<int>(dollView_.offers.size()), 3);
		const float rowH = fs + 12.0f;
		const ImVec2 c0(a_s0.x + 6, a_s0.y + 4);
		const ImVec2 c1(c0.x + cardW, c0.y + fs + 10 + shown * (rowH + 4) + (dollView_.offers.size() > 3 ? fs + 4 : 0));
		dl->AddRectFilled(c0, c1, SkinDark(18, 16, 14, 238), 4.0f);
		dl->AddRect(c0, c1, Col(kCanDrop, 0.75f), 4.0f, 0, 1.2f);
		dl->AddText(ImVec2(c0.x + 8, c0.y + 5), Col(kGoldText), Tr("New body slots - drag onto the doll", "Новые слоты - перетащите на куклу"));
		float y = c0.y + fs + 10;
		for (int i = 0; i < shown; ++i) {
			const auto& off = dollView_.offers[static_cast<std::size_t>(i)];
			ImGui::PushID(2000 + off.bit);
			const ImVec2 r0(c0.x + 6, y);
			const float  btn = rowH;
			const float  chipW = cardW - 12 - (btn + 4) * 2;
			ImGui::SetCursorScreenPos(r0);
			ImGui::InvisibleButton("##chip", ImVec2(chipW, rowH));
			const bool hov = ImGui::IsItemHovered();
			dl->AddRectFilled(r0, ImVec2(r0.x + chipW, r0.y + rowH), hov ? SkinDark(70, 52, 30, 255) : SkinDark(44, 36, 26, 255), 3.0f);
			DrawItemImage(dl, *off.example, ImVec2(r0.x + 2, r0.y + 1), ImVec2(r0.x + rowH - 2, r0.y + rowH - 1), 1.0f, false);
			const std::string txt = std::format("{}  {}", 30 + off.bit, DollLayout::SlotName(30 + off.bit));
			dl->PushClipRect(r0, ImVec2(r0.x + chipW - 2, r0.y + rowH), true);
			dl->AddText(ImVec2(r0.x + rowH + 4, r0.y + 6), Col(Theme::kText), txt.c_str());
			dl->PopClipRect();
			if (hov) {
				ImGui::SetTooltip("%s\n%s: %s\n%s", off.example->name.c_str(), Tr("Body slots", "Слоты тела"), DollLayout::SlotList(off.example->slotMask, true).c_str(),
					Tr("Drag it onto the doll where the cell should be.", "Перетащите на куклу туда, где должна быть ячейка."));
			}
			if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
				const int bit = off.bit;
				ImGui::SetDragDropPayload(kSlotChipPayload, &bit, sizeof(bit));
				ImGui::Text("%s", txt.c_str());
				ImGui::EndDragDropSource();
			}
			ImGui::SetCursorScreenPos(ImVec2(r0.x + chipW + 4, r0.y));
			if (ImGui::Button("+##offadd", ImVec2(btn, rowH))) {
				int col = 0, row = 0;
				layout->FindFree(col, row);
				editIdx_ = layout->AddCell(1u << off.bit, col, row);
				layout->Save();
				openCellMenu_ = true;
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Add a cell in the first free place", "Добавить ячейку на первое свободное место"));
			ImGui::SameLine(0, 4);
			if (ImGui::Button("×##offno", ImVec2(btn, rowH))) {
				layout->Dismiss(off.bit);
				layout->Save();
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Not now: these pieces stay in \"Other\"; add the cell later with the pencil", "Не сейчас: вещи останутся в «Прочее»; ячейку можно добавить позже карандашом"));
			ImGui::PopID();
			y += rowH + 4;
		}
		if (dollView_.offers.size() > 3) {
			const std::size_t rest = dollView_.offers.size() - 3;
			std::string more;
			try {
				more = std::vformat(Tr("and {} more", "и ещё {}"), std::make_format_args(rest));
			} catch (const std::format_error&) {  // a translation with a broken {}
				more = std::format("+{}", rest);
			}
			dl->AddText(ImVec2(c0.x + 8, y), Col(Theme::kMuted), more.c_str());
		}
	}

	// Outfit and weapon profiles: "< Outfit 2/5 >" at the stage's bottom left, weapons at its bottom right.
	// A button that sets the key of a loadout action (Config::LoadoutKey index): click, then press a key.
	void InventoryWindow::LoadoutKeyButton(int a_idx, float a_w)
	{
		const auto          cfg = Core::ConfigManager::GetSingleton()->Get();
		const bool          waiting = capturingProfileKey_.load() == a_idx;
		const std::uint32_t cur = cfg.LoadoutKey(a_idx);
		const std::string   lbl = waiting ? std::string(Tr("Press a key... (Esc: none)", "Нажмите клавишу... (Esc: нет)"))
		                          : cur ? Utils::KeyCodes::FormatKeyBadge(static_cast<int>(cur))
		                                : std::string(Tr("set a key", "назначить"));
		ImGui::PushID(a_idx);
		if (ImGui::Button((lbl + "##pk").c_str(), ImVec2(a_w, 0))) {
			if (waiting) {
				capturingProfileKey_ = -1;
				HotkeyManager::GetSingleton()->ClearCaptureCallback();
			} else {
				capturingProfileKey_ = a_idx;
				HotkeyManager::GetSingleton()->SetCaptureCallback([this, a_idx](int dx) {
					HotkeyManager::GetSingleton()->ClearCaptureCallback();
					capturingProfileKey_ = -1;
					if (dx < 1 || dx > 255) return;
					const std::uint32_t v = dx == 1 ? 0u : static_cast<std::uint32_t>(dx);  // Esc = none
					Core::ConfigManager::GetSingleton()->Update([a_idx, v](Core::PluginConfig& c) { c.LoadoutKey(a_idx) = v; });
					Core::ConfigManager::GetSingleton()->FlushIfDirty();
					HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
				});
			}
		}
		ImGui::PopID();
	}

	void InventoryWindow::RenderLoadoutSwitchers(ImVec2 a_s0, ImVec2 a_s1)
	{
		auto*       lo = Game::Loadouts::GetSingleton();
		auto*       dl = ImGui::GetWindowDrawList();
		const float h = std::floor(26.0f * Big());
		const float y = a_s1.y - h - 6.0f;
		const float maxW = (a_s1.x - a_s0.x - 18.0f) * 0.5f;
		auto pill = [&](Game::LoadoutRow a_row, float a_x, bool a_right, const char* a_label) {
			const int         act = lo->Active(a_row);
			std::string       txt = std::format("{} {}/{}", a_label, act + 1, Game::Loadouts::Profiles(a_row));
			// large letters in a narrow column: the number alone, the tip says of what
			if (ImGui::CalcTextSize(txt.c_str()).x * 0.6f > maxW - 2 * h - 6.0f) txt = std::format("{}/{}", act + 1, Game::Loadouts::Profiles(a_row));
			const float       tw = ImGui::CalcTextSize(txt.c_str()).x;
			const float       w = std::min(maxW, tw + 2 * h + 18.0f);
			const float       x = a_right ? a_x - w : a_x;
			const ImVec2      p0(x, y), p1(x + w, y + h);
			dl->AddRectFilled(p0, p1, SkinDark(16, 14, 12, 225), 4.0f);
			dl->AddRect(p0, p1, Col(kFrame, 0.85f), 4.0f);
			ImGui::PushID(static_cast<int>(a_row) + 7000);
			ImGui::SetCursorScreenPos(p0);
			if (ImGui::Button("◀##lprev", ImVec2(h, h))) lo->RequestCycle(a_row, -1);
			ImGui::SetCursorScreenPos(ImVec2(p0.x + h, p0.y));
			ImGui::InvisibleButton("##lname", ImVec2(w - 2 * h, h));
			const bool hov = ImGui::IsItemHovered();
			if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::OpenPopup("##lokeys");
			TextFit(dl, ImVec2(p0.x + h + 3, p0.y), std::max(10.0f, w - 2 * h - 6), h, 0.5f, Col(hov ? kGoldText : Theme::kText), txt.c_str());
			if (hov) {
				ImGui::BeginTooltip();
				for (int i = 0; i < Game::Loadouts::Profiles(a_row); ++i) {
					const auto list = lo->Describe(a_row, i);
					ImGui::TextColored(i == act ? kGoldText : Theme::kMuted, "%s %d%s", a_label, i + 1, i == act ? Tr("  (worn)", "  (надето)") : "");
					if (list.empty()) {
						ImGui::TextDisabled("   %s", Tr("empty", "пусто"));
					} else {
						std::string line;
						for (std::size_t k = 0; k < list.size() && k < 8; ++k) line += (k ? ", " : "   ") + list[k];
						if (list.size() > 8) line += std::format(" (+{})", list.size() - 8);
						ImGui::TextUnformatted(line.c_str());
					}
				}
				ImGui::Separator();
				ImGui::TextDisabled("%s", Tr("Flip with the arrows or the keys. RMB: choose a profile, set the keys. Gear of the other profiles waits with them, out of the bag.",
					"Листайте стрелками или клавишами. ПКМ: выбрать профиль, назначить клавиши. Вещи других профилей ждут в них и не лежат в сумке."));
				ImGui::EndTooltip();
			}
			const int base = a_row == Game::LoadoutRow::Outfit ? 4 : 9;
			const int cyc = a_row == Game::LoadoutRow::Outfit ? 0 : 2;
			const int capt = capturingProfileKey_.load();
			const bool mineCapturing = (capt >= base && capt < base + Game::Loadouts::Profiles(a_row)) || capt == cyc || capt == cyc + 1;
			if (ImGui::BeginPopup("##lokeys")) {
				auto keyButton = [&](int a_idx, float a_w) { LoadoutKeyButton(a_idx, a_w); };
				for (int i = 0; i < Game::Loadouts::Profiles(a_row); ++i) {
					const bool cur = i == act;
					if (ImGui::Selectable(std::format("{} {}{}##lsel{}", a_label, i + 1, cur ? Tr("  (worn)", "  (надето)") : (lo->IsEmpty(a_row, i) ? Tr("  - empty", "  - пусто") : ""), i).c_str(),
							cur, ImGuiSelectableFlags_DontClosePopups, ImVec2(170 * Big(), 0))) {
						lo->RequestSelect(a_row, i);
					}
					ImGui::SameLine(185 * Big());
					keyButton(base + i, 150 * Big());
				}
				ImGui::Separator();
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Previous / next:", "Пред. / след.:"));
				keyButton(cyc + 1, 160 * Big());
				ImGui::SameLine();
				keyButton(cyc, 160 * Big());
				ImGui::EndPopup();
			} else if (mineCapturing && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
				// the popup closed while waiting for a key (the Sets tab has the same keys in a popup of its own:
				// while that one is up, the capture is its, and is left alone)
				capturingProfileKey_ = -1;
				HotkeyManager::GetSingleton()->ClearCaptureCallback();
			}
			ImGui::SetCursorScreenPos(ImVec2(p1.x - h, p0.y));
			if (ImGui::Button("▶##lnext", ImVec2(h, h))) lo->RequestCycle(a_row, 1);
			ImGui::PopID();
		};
		pill(Game::LoadoutRow::Outfit, a_s0.x + 6.0f, false, Tr("Outfit", "Одежда"));
		pill(Game::LoadoutRow::Weapons, a_s1.x - 6.0f, true, Tr("Weapons", "Оружие"));
	}

	// Name a cell and choose its body slots (several make a group).
	void InventoryWindow::RenderDollCellMenu()
	{
		auto* layout = DollLayout::GetSingleton();
		if (openCellMenu_) {
			ImGui::OpenPopup("##dollcell");
			openCellMenu_ = false;
		}
		ImGui::SetNextWindowSizeConstraints(ImVec2(360, 0), ImVec2(520, 640));
		if (!ImGui::BeginPopup("##dollcell")) return;
		auto& cells = layout->Cells();
		if (editIdx_ < 0 || editIdx_ >= static_cast<int>(cells.size())) {
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}
		auto& cell = cells[static_cast<std::size_t>(editIdx_)];
		bool  changed = false;
		// Slots are only changed on an empty cell: what is worn would jump to another cell (or to
		// "Other") under the player's hands. The name can always be changed.
		std::uint32_t                wornMask = 0;
		std::vector<const InvItem*> inCell;
		for (const auto* it : dollView_.worn) {
			wornMask |= it->slotMask;
			if (it->slotMask & cell.slots) inCell.push_back(it);
		}
		const bool occupied = !inCell.empty();
		ImGui::TextColored(kGoldText, "%s", layout->DisplayName(cell).c_str());
		ImGui::SetNextItemWidth(240.0f * Big());
		if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
		changed |= ImGui::InputTextWithHint(Tr("Name", "Название"), layout->DisplayName(cell).c_str(), &cell.name);
		if (!cell.name.empty()) {
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Default", "По умолчанию"))) {
				cell.name.clear();
				changed = true;
			}
		}
		if (cell.kind == DollCellKind::Biped && occupied) {
			ImGui::Separator();
			ImGui::TextColored(kStolen, "%s", Tr("Something is worn in this cell - take it off to change the slots:",
				"В ячейке надеты предметы - снимите их, чтобы менять слоты:"));
			for (const auto* it : inCell) ImGui::BulletText("%s", it->name.c_str());
			if (ImGui::Button(Tr("Take them off", "Снять их"))) {
				auto* model = InventoryModel::GetSingleton();
				for (const auto* it : inCell) model->Unequip(*it);
				RE::PlaySound("UIMenuFocus");
			}
		}
		if (cell.kind == DollCellKind::Biped) {
			ImGui::Separator();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Body slots in this cell (several = a group that opens on hover):",
				"Слоты тела в этой ячейке (несколько - группа, раскрывается при наведении):"));
			if (ImGui::BeginTable("##cellslots", 2, ImGuiTableFlags_SizingStretchSame)) {
				for (int b = 0; b < 32; ++b) {
					if (b == 20 || b == 21) continue;
					ImGui::TableNextColumn();
					bool on = (cell.slots >> b) & 1u;
					const int owner = layout->CellForBit(b);
					const bool elsewhere = owner >= 0 && owner != editIdx_;
					const std::string lbl = std::format("{} {}{}", 30 + b, DollLayout::SlotName(30 + b), elsewhere ? " *" : "");
					// a slot something is worn in stays put (here: the whole cell; elsewhere: that slot)
					const bool locked = occupied || ((wornMask >> b) & 1u);
					ImGui::BeginDisabled(locked);
					const bool toggled = ImGui::Checkbox(lbl.c_str(), &on);
					ImGui::EndDisabled();
					if (locked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
						ImGui::SetTooltip("%s", Tr("Something is worn in this slot - take it off first.", "В этом слоте что-то надето - сначала снимите."));
					}
					if (toggled) {
						if (on) {
							for (auto& c : cells) {
								if (c.kind == DollCellKind::Biped) c.slots &= ~(1u << b);  // one cell per slot
							}
							cell.slots |= 1u << b;
							layout->Undismiss(b);
						} else {
							cell.slots &= ~(1u << b);
						}
						changed = true;
					}
					if (elsewhere && ImGui::IsItemHovered()) {
						ImGui::SetTooltip("%s: %s", Tr("Now in", "Сейчас в ячейке"), layout->DisplayName(cells[static_cast<std::size_t>(owner)]).c_str());
					}
				}
				ImGui::EndTable();
			}
		}
		ImGui::Separator();
		if (!cell.builtin) {
			ImGui::BeginDisabled(occupied);
			const bool remove = ImGui::Button(Tr("Remove the cell", "Удалить ячейку"));
			ImGui::EndDisabled();
			if (remove) {
				layout->RemoveCell(editIdx_);
				editIdx_ = -1;
				layout->Save();
				ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
				return;
			}
			ImGui::SameLine();
		}
		if (ImGui::Button(Tr("OK", "Готово")) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) ImGui::CloseCurrentPopup();
		if (changed) layout->Save();
		ImGui::EndPopup();
	}

	// A row of small slots for everything worn outside the doll's slots, with pages when it is long.
	void InventoryWindow::DrawExtraWorn(ImVec2 a_min, ImVec2 a_max, const std::vector<const InvItem*>& a_extra)
	{
		auto*       model = InventoryModel::GetSingleton();
		const auto& extra = a_extra;
		auto*       dl = ImGui::GetWindowDrawList();
		const float fs = ImGui::GetFontSize();
		const float gap = 4.0f;
		const float cell = std::floor(std::max(24.0f, a_max.y - a_min.y - fs - 6.0f));
		const float arrow = std::floor(18.0f * Big());
		const float rowW = a_max.x - a_min.x - (arrow + gap) * 2.0f;
		const int   per = std::max(1, static_cast<int>((rowW + gap) / (cell + gap)));
		const int   pages = std::max(1, (static_cast<int>(extra.size()) + per - 1) / per);
		extraPage_ = std::clamp(extraPage_, 0, pages - 1);

		const std::string title = pages > 1 ? std::format("{}  {}/{}", Tr("Other", "Прочее"), extraPage_ + 1, pages)
		                                    : std::string(Tr("Other", "Прочее"));
		dl->AddText(ImVec2(a_min.x + 2, a_min.y), Col(Theme::kMuted), title.c_str());
		const float y = a_min.y + fs + 4.0f;

		ImGui::SetCursorScreenPos(ImVec2(a_min.x, y + (cell - 24.0f) * 0.5f));
		ImGui::BeginDisabled(extraPage_ <= 0);
		if (ImGui::Button("◀##xwprev", ImVec2(arrow, 24.0f * Big()))) --extraPage_;
		ImGui::EndDisabled();
		const float x0 = a_min.x + arrow + gap;
		for (int i = 0; i < per; ++i) {
			const std::size_t idx = static_cast<std::size_t>(extraPage_ * per + i);
			ImGui::SetCursorScreenPos(ImVec2(x0 + i * (cell + gap), y));
			if (idx < extra.size()) {
				DrawExtraCell(*extra[idx], cell);
			} else {
				const ImVec2 p = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(cell, cell));
				dl->AddRectFilled(p, ImVec2(p.x + cell, p.y + cell), SkinDark(14, 13, 12, 255), 2.0f);
				dl->AddRect(p, ImVec2(p.x + cell, p.y + cell), SkinDark(48, 43, 37, 255), 2.0f);
			}
		}
		ImGui::SetCursorScreenPos(ImVec2(a_max.x - arrow, y + (cell - 24.0f) * 0.5f));
		ImGui::BeginDisabled(extraPage_ >= pages - 1);
		if (ImGui::Button("▶##xwnext", ImVec2(arrow, 24.0f * Big()))) ++extraPage_;
		ImGui::EndDisabled();

		// a piece for the accessory slots (or any armour) can be dropped on the row to put it on
		const auto* drag = PeekDrag();
		const InvItem* dragged = drag && static_cast<Src>(drag->src) == Src::Bag ? FindItem(drag->id) : nullptr;
		const bool can = dragged && !(dragged->worn || dragged->wornLeft) &&
		                 (dragged->extraSlot || dragged->category == InvCategory::Armor || dragged->category == InvCategory::Clothing ||
		                  dragged->category == InvCategory::Jewelry);
		if (can) {
			const ImVec2 r0(x0 - 2, y - 2), r1(a_max.x - arrow - gap + 2, y + cell + 2);
			const bool   over = ImGui::IsMouseHoveringRect(r0, r1);
			Glow(dl, r0, r1, kCanDrop, 3.0f, over ? 1.0f : 0.5f);
			if (ImGui::BeginDragDropTargetCustom(ImRect(r0, r1), ImGui::GetID("##extradrop"))) {
				if (const auto* pl = AcceptDrag()) {
					if (const auto* it = FindItem(pl->id)) model->Use(*it, false);
					RE::PlaySound("UIMenuFocus");
				}
				ImGui::EndDragDropTarget();
			}
		}
	}

	void InventoryWindow::DrawExtraCell(const InvItem& a_item, float a_size)
	{
		auto* model = InventoryModel::GetSingleton();
		PushKeyId(a_item.key, 0x5A5A);
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const ImVec2 p1(p0.x + a_size, p0.y + a_size);
		ImGui::InvisibleButton("##xw", ImVec2(a_size, a_size), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hovered = ImGui::IsItemHovered();
		auto*      dl = ImGui::GetWindowDrawList();
		{
			const ImVec4 tc = hovered ? MS().slotTopHover : MS().slotTop;
			const ImU32  t = SkinCol(tc), b = SkinBottom(tc, MS().slotBottom);
			dl->AddRectFilledMultiColor(p0, p1, t, t, b, b);
		}
		if (a_item.enchanted || a_item.quest) Glow(dl, p0, p1, RarityColor(a_item), 2.0f, 0.8f);
		else dl->AddRect(p0, p1, SkinCol(MS().slotEdge), MS().slotRounding, 0, MS().borderWidth);
		const float pad = a_size * 0.1f;
		DrawItemImage(dl, a_item, ImVec2(p0.x + pad, p0.y + pad), ImVec2(p1.x - pad, p1.y - pad), 1.0f, true);
		if (hovered && !PeekDrag()) {
			hoveredId_ = a_item.key;
			ItemTooltip(a_item, Src::Slot);
		}
		if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) selectedId_ = a_item.key;
		if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
			model->Unequip(a_item);
			RE::PlaySound("UIMenuFocus");
		}
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
			ctxId_ = a_item.key;
			ctxCell_ = -1;
			openCtx_ = true;
		}
		BeginDragSource(a_item, Src::Slot);
		ImGui::PopID();
	}
}
