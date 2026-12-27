#include "UI/MagicWindow.h"
#include "Utils/FormUtils.h"
#include "API/EleriumApiServer.h"
#include "UI/MenuSkin.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Game/QuickSlots.h"
#include "HUD/ItemCapture.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryLayout.h"
#include "UI/InventoryWindow.h"
#include "UI/Localization.h"
#include "UI/Theme.h"

namespace Elerium::UI
{
	namespace
	{
		float Big() { return std::max(1.0f, ImGui::GetFontSize() / 17.5f); }  // larger letters need larger buttons

		using Game::MagicCat;
		using Game::MagicEntry;
		using Game::MagicModel;

		// the window skin's colours (references into the live skin)
		const ImVec4& kGold = MS().gold;
		const ImVec4& kFrameC = MS().frame;
		const ImVec4& kMagicka = MS().magicka;
		const ImVec4& kHarm = MS().bad;
		const ImVec4& kHelp = MS().good;

		ImU32 Col(const ImVec4& a_c, float a_alpha = 1.0f) { return ImGui::GetColorU32(ImVec4(a_c.x, a_c.y, a_c.z, a_c.w * a_alpha)); }

		void TextShadowed(ImDrawList* a_dl, ImVec2 a_p, ImU32 a_col, const char* a_t)
		{
			a_dl->AddText(ImVec2(a_p.x + 1, a_p.y + 1), IM_COL32(0, 0, 0, 220), a_t);
			a_dl->AddText(a_p, a_col, a_t);
		}

		HUD::IconId CatIcon(MagicCat a_c)
		{
			using I = HUD::IconId;
			switch (a_c) {
			case MagicCat::Favorites: return I::XpStar;
			case MagicCat::Destruction: return I::MagicFire;
			case MagicCat::Restoration: return I::MagicRestore;
			case MagicCat::Alteration: return I::MagicAlter;
			case MagicCat::Illusion: return I::MagicIllus;
			case MagicCat::Conjuration: return I::MagicConjur;
			case MagicCat::OtherSpells: return I::MagicWard;
			case MagicCat::Powers: return I::Power;
			case MagicCat::Shouts: return I::Shout;
			case MagicCat::Abilities: return I::BuffUp;
			case MagicCat::Effects: return I::Clock;
			default: return I::Magicka;
			}
		}

		bool Shows(const MagicEntry& a_e, MagicCat a_cat, const std::string& a_search)
		{
			if (a_cat == MagicCat::Favorites ? !a_e.favorite : (a_cat != MagicCat::All && a_e.cat != a_cat)) return false;
			if (a_cat == MagicCat::All && a_e.cat == MagicCat::Abilities) return false;  // passive: on their own page
			if (a_search.empty()) return true;
			auto low = [](const std::string& s) { return FormUtils::ToLower(s); };  // UTF-8 (Cyrillic) aware
			const auto q = low(a_search);
			return low(a_e.name).find(q) != std::string::npos || low(a_e.description).find(q) != std::string::npos;
		}

		std::string Time(float a_sec)
		{
			if (a_sec < 0.0f) return Tr("constant", "постоянно");
			const int s = static_cast<int>(std::ceil(a_sec));
			if (s >= 3600) return std::format("{}:{:02}:{:02}", s / 3600, (s / 60) % 60, s % 60);
			if (s >= 60) return std::format("{}:{:02}", s / 60, s % 60);
			return std::format("{} {}", s, Tr("s", "с"));
		}

		// put it in the first free quick slot (or say there is none)
		void ToFirstFreeQuickSlot(RE::FormID a_id)
		{
			auto* qs = Game::QuickSlots::GetSingleton();
			for (int i = 0; i < Game::QuickSlots::kCount; ++i) {
				if (qs->Slot(i) == a_id) return;
			}
			for (int i = 0; i < Game::QuickSlots::kCount; ++i) {
				if (qs->Slot(i) == 0) {
					qs->Set(i, a_id);
					RE::PlaySound("UIMenuFocus");
					return;
				}
			}
			RE::PlaySound("UIMenuCancel");
		}
	}

	MagicWindow* MagicWindow::GetSingleton()
	{
		static MagicWindow instance;
		return &instance;
	}

	void MagicWindow::OnOpen()
	{
		search_.clear();
		ctx_ = 0;
	}

	bool MagicWindow::IsHandSpell(const MagicEntry& a_e)
	{
		return a_e.cat >= MagicCat::Destruction && a_e.cat <= MagicCat::OtherSpells;
	}

	bool MagicWindow::CanQuickSlot(const MagicEntry& a_e)
	{
		return a_e.cat != MagicCat::Abilities && a_e.cat != MagicCat::Effects;
	}

	const MagicEntry* MagicWindow::FindEntry(RE::FormID a_id)
	{
		if (!a_id) return nullptr;
		for (const auto& e : MagicModel::GetSingleton()->Get().entries) {
			if (e.formId == a_id) return &e;
		}
		return nullptr;
	}

	const MagicEntry* MagicWindow::EquippedIn(int a_where)
	{
		for (const auto& e : MagicModel::GetSingleton()->Get().entries) {
			if ((a_where == 0 && e.eqLeft) || (a_where == 1 && e.eqRight) || (a_where == 2 && e.eqVoice)) return &e;
		}
		return nullptr;
	}

	void MagicWindow::DrawEntryIcon(ImDrawList* a_dl, const MagicEntry& a_e, ImVec2 a_min, ImVec2 a_max, float a_alpha)
	{
		// the spell's own hand art as a 3D icon when it has one, the school's icon otherwise
		if (a_e.art && Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast()) {
			if (const auto* spr = HUD::ItemCapture::GetSingleton()->GetSprite(a_e.art, true); spr && spr->srv && spr->width > 0 && spr->height > 0) {
				const float bw = a_max.x - a_min.x, bh = a_max.y - a_min.y;
				const float s = std::min(bw / static_cast<float>(spr->width), bh / static_cast<float>(spr->height));
				const float w = spr->width * s, h = spr->height * s;
				const ImVec2 p0(a_min.x + (bw - w) * 0.5f, a_min.y + (bh - h) * 0.5f);
				a_dl->AddImage(spr->texId, p0, ImVec2(p0.x + w, p0.y + h), spr->uv0, spr->uv1, Col(ImVec4(1, 1, 1, 1), a_alpha));
				return;
			}
		}
		// a picture of its own wins: Icons/form_<plugin>_<local id>.png (as for items in the HUD)
		const auto* file = a_e.form ? a_e.form->GetFile(0) : nullptr;
		const float pad = (a_max.x - a_min.x) * 0.14f;
		HUD::IconRenderer::GetSingleton()->DrawIcon(a_dl, a_e.icon != HUD::IconId::None ? a_e.icon : CatIcon(a_e.cat), ImVec2(a_min.x + pad, a_min.y + pad),
			ImVec2(a_max.x - pad, a_max.y - pad), Col(a_e.hostile ? ImVec4(1.0f, 0.72f, 0.62f, 1) : ImVec4(0.80f, 0.88f, 1.0f, 1), a_alpha), a_alpha,
			{}, file ? a_e.form->GetLocalFormID() : 0, file ? std::string_view(file->GetFilename()) : std::string_view{});
	}

	void MagicWindow::EntryTooltip(const MagicEntry& a_e, bool a_inHand)
	{
		if (InventoryWindow::GetSingleton()->CellBadgeShown()) return;  // Ctrl + the wheel: the cells' badge is there
		const auto& s = MagicModel::GetSingleton()->Get();
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
		ImGui::TextColored(kGold, "%s", a_e.name.c_str());
		ImGui::TextColored(Theme::kMuted, "%s", MagicModel::CategoryName(a_e.cat));
		if (IsHandSpell(a_e)) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Level", "Уровень"));
			ImGui::SameLine(110.0f * Big());
			ImGui::Text("%s (%d)", MagicModel::LevelName(a_e.level), a_e.level);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Magicka", "Магия"));
			ImGui::SameLine(110.0f * Big());
			ImGui::TextColored(a_e.cost > s.magicka ? kHarm : kMagicka, a_e.concentration ? Tr("%.0f / s", "%.0f / с") : "%.0f", a_e.cost);
			if (a_e.castTime > 0.05f) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Cast time", "Подготовка"));
				ImGui::SameLine(110.0f * Big());
				ImGui::Text("%.1f %s", a_e.castTime, Tr("s", "с"));
			}
			if (a_e.delivery && a_e.delivery[0]) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Delivery", "Применение"));
				ImGui::SameLine(110.0f * Big());
				ImGui::Text("%s%s%s", a_e.delivery, a_e.concentration ? Tr(", concentration", ", концентрация") : "", a_e.twoHanded ? Tr(", both hands", ", обе руки") : "");
			}
		} else if (a_e.cat == MagicCat::Shouts) {
			for (int i = 0; i < 3; ++i) {
				if (a_e.words[i].empty()) continue;
				ImGui::TextColored(a_e.wordKnown[i] ? kGold : Theme::kMuted, "%d. %s", i + 1, a_e.wordKnown[i] ? a_e.words[i].c_str() : "???");
				ImGui::SameLine(160.0f * Big());
				ImGui::TextColored(Theme::kMuted, "%s %.0f %s", Tr("recharge", "отдых"), a_e.recharge[i], Tr("s", "с"));
			}
		}
		if (!a_e.description.empty()) {
			ImGui::Spacing();
			ImGui::TextUnformatted(a_e.description.c_str());
		}
		if (a_e.cat != MagicCat::Abilities) {
			ImGui::Separator();
			ImGui::TextDisabled("%s", a_inHand ? Tr("2xLMB: put away.  Drag: onto the bag to put away, into the other hand or a quick slot",
			                                        "2×ЛКМ: убрать из руки.  Тащите: в сумку - убрать, в другую руку или на быстрый слот")
			                          : IsHandSpell(a_e) ? Tr("2xLMB: right hand (Alt: left).  Drag: into a hand or a quick slot.  RMB: menu.  F: favorite",
			                                                "2×ЛКМ: в правую руку (Alt: в левую).  Перетащите в руку или на быстрый слот.  ПКМ: меню.  F: избранное")
			                                             : Tr("2xLMB: equip.  Drag: onto a quick slot.  RMB: menu.  F: favorite",
			                                                "2×ЛКМ: назначить.  Перетащите на быстрый слот.  ПКМ: меню.  F: избранное"));
		}
		if (const auto lines = API::EleriumApiServer::GetSingleton()->TooltipLines(a_e.formId); !lines.empty()) {
			ImGui::Spacing();
			for (const auto& l : lines) ImGui::TextColored(l.color, "%s", l.text.c_str());
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}

	void MagicWindow::RenderPane(float a_w, float a_h, bool& a_close)
	{
		const auto& s = MagicModel::GetSingleton()->Get();
		ImGui::BeginChild("##magpane", ImVec2(a_w, a_h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		auto*       dl = ImGui::GetWindowDrawList();
		const float w = ImGui::GetContentRegionAvail().x;

		// title, what the hands hold, close
		{
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::TextColored(kGold, "%s", Tr("Magic", "Магия"));
			ImGui::SameLine();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("(P)", "(P)"));
			ImGui::SameLine(w - 64.0f * Big());
			{
				auto*      inv = InventoryWindow::GetSingleton();
				const bool l = Core::ConfigManager::GetSingleton()->Get().inventoryMagicList;
				if (inv->ListToggle("##maglist", l)) inv->SetListView(3, !l);
			}
			ImGui::SameLine(w - 26.0f * Big());
			if (ImGui::Button("✕##magclose", ImVec2(26.0f * Big(), 0))) a_close = true;
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Close magic (P)", "Закрыть магию (P)"));
			(void)p;
			const MagicEntry* l = EquippedIn(0);
			const MagicEntry* r = EquippedIn(1);
			const MagicEntry* v = EquippedIn(2);
			std::string hands = std::format("{} {}   {} {}   {} {}", Tr("L:", "Л:"), l ? l->name : "-", Tr("R:", "П:"), r ? r->name : "-", Tr("V:", "Г:"), v ? v->name : "-");
			if (s.shoutCooldown > 0.05f) hands += std::format(" ({})", Time(s.shoutCooldown));
			const ImVec2 hp = ImGui::GetCursorScreenPos();
			dl->PushClipRect(hp, ImVec2(hp.x + w, hp.y + ImGui::GetFontSize() + 2), true);
			dl->AddText(hp, Col(Theme::kMuted), hands.c_str());
			dl->PopClipRect();
			ImGui::Dummy(ImVec2(w, ImGui::GetFontSize() + 2));
			// magicka
			const ImVec2 bp = ImGui::GetCursorScreenPos();
			const float  f = std::clamp(s.magicka / s.magickaMax, 0.0f, 1.0f);
			dl->AddRectFilled(bp, ImVec2(bp.x + w, bp.y + 5), IM_COL32(0, 0, 0, 160), 2.0f);
			dl->AddRectFilled(bp, ImVec2(bp.x + w * f, bp.y + 5), Col(kMagicka), 2.0f);
			ImGui::Dummy(ImVec2(w, 8));
		}
		ImGui::SetNextItemWidth(w);
		ImGui::InputTextWithHint("##magsearch", Tr("Search...", "Поиск..."), &search_);
		RenderCategoryBar(s, w);

		const float hint = ImGui::GetFontSize() + 6;
		const float bodyH = std::max(60.0f, ImGui::GetContentRegionAvail().y - hint);
		if (cat_ == MagicCat::Effects) RenderEffects(s, bodyH);
		else RenderGrid(s, bodyH);
		ImGui::TextColored(Theme::kMuted, "%s", cat_ == MagicCat::Effects ? Tr("Time is stopped while the menu is open.", "Пока меню открыто, время стоит.")
		                                                                  : Tr("Drag into a hand or onto a quick slot.", "Перетащите в руку или на быстрый слот."));
		ImGui::EndChild();
	}

	void MagicWindow::RenderCategoryBar(const Game::MagicSnapshot& a_s, float a_w)
	{
		auto*       dl = ImGui::GetWindowDrawList();
		const float b = 34.0f;
		float       x = 0.0f;
		const float x0 = ImGui::GetCursorScreenPos().x;
		for (int i = 0; i < static_cast<int>(MagicCat::COUNT); ++i) {
			const auto c = static_cast<MagicCat>(i);
			const int  n = a_s.counts[i];
			if (n == 0 && c != MagicCat::All && c != MagicCat::Effects && c != cat_) continue;
			if (x > 0.0f && x + b > a_w) {
				x = 0.0f;
			} else if (x > 0.0f) {
				ImGui::SameLine(0, 4);
			}
			ImGui::PushID(i);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			if (ImGui::InvisibleButton("##cat", ImVec2(b, b))) cat_ = c;
			const bool act = c == cat_;
			const bool hov = ImGui::IsItemHovered();
			dl->AddRectFilled(p0, ImVec2(p0.x + b, p0.y + b), act ? SkinCol(MS().select, 0.9f) : SkinCol(hov ? MS().emptyTopHover : MS().emptyTop), MS().slotRounding);
			dl->AddRect(p0, ImVec2(p0.x + b, p0.y + b), act ? Col(kGold, 0.9f) : SkinCol(MS().emptyEdge), MS().slotRounding, 0, MS().borderWidth);
			HUD::IconRenderer::GetSingleton()->DrawIcon(dl, CatIcon(c), ImVec2(p0.x + 6, p0.y + 6), ImVec2(p0.x + b - 6, p0.y + b - 6),
				Col(SkinInk(act ? ImVec4(1, 0.93f, 0.85f, 1) : ImVec4(0.75f, 0.70f, 0.62f, 1))));
			if (hov) ImGui::SetTooltip("%s (%d)", MagicModel::CategoryName(c), n);
			ImGui::PopID();
			x = ImGui::GetItemRectMax().x - x0 + 4;
		}
		ImGui::Dummy(ImVec2(a_w, 2));
	}

	void MagicWindow::EntryMenu(const MagicEntry& a_e)
	{
		auto* m = MagicModel::GetSingleton();
		if (IsHandSpell(a_e)) {
			if (a_e.twoHanded) {
				if (ImGui::MenuItem(Tr("Equip (both hands)", "Взять (обе руки)"))) m->RequestEquip(a_e.formId, 2);
			} else {
				if (ImGui::MenuItem(Tr("Left hand", "В левую руку"), nullptr, a_e.eqLeft)) m->RequestEquip(a_e.formId, 0);
				if (ImGui::MenuItem(Tr("Right hand", "В правую руку"), nullptr, a_e.eqRight)) m->RequestEquip(a_e.formId, 1);
				if (ImGui::MenuItem(Tr("Both hands", "В обе руки"), nullptr, a_e.eqLeft && a_e.eqRight)) m->RequestEquip(a_e.formId, 2);
			}
		} else if (a_e.cat == MagicCat::Powers || a_e.cat == MagicCat::Shouts) {
			if (ImGui::MenuItem(Tr("Equip", "Назначить"), nullptr, a_e.eqVoice)) m->RequestEquip(a_e.formId, 1);
		}
		if ((a_e.eqLeft || a_e.eqRight || a_e.eqVoice) && ImGui::MenuItem(Tr("Unequip", "Снять"))) m->RequestUnequip(a_e.formId);
		if (CanQuickSlot(a_e) && ImGui::MenuItem(Tr("To a quick slot", "На быстрый слот"))) ToFirstFreeQuickSlot(a_e.formId);
		if (a_e.cat != MagicCat::Abilities) {
			if (ImGui::MenuItem(a_e.favorite ? Tr("Remove from favorites", "Убрать из избранного") : Tr("Add to favorites", "В избранное"), "F")) {
				m->RequestToggleFavorite(a_e.formId);
			}
		}
	}

	void MagicWindow::DrawCell(const MagicEntry& a_e, float a_size, float a_magicka)
	{
		auto*        dl = ImGui::GetWindowDrawList();
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const ImVec2 p1(p0.x + a_size, p0.y + a_size);
		ImGui::PushID(static_cast<int>(a_e.formId));
		ImGui::InvisibleButton("##mcell", ImVec2(a_size, a_size), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hov = ImGui::IsItemHovered();
		const bool equipped = a_e.eqLeft || a_e.eqRight || a_e.eqVoice;

		const ImVec4 topC = hov ? ImVec4(std::min(1.0f, MS().spellCellTop.x * 1.5f), std::min(1.0f, MS().spellCellTop.y * 1.5f), std::min(1.0f, MS().spellCellTop.z * 1.5f), MS().spellCellTop.w) : MS().spellCellTop;
		const ImU32  top = SkinCol(topC);
		const ImU32  bot = SkinBottom(topC, MS().spellCellBottom);
		dl->AddRectFilledMultiColor(p0, p1, top, top, bot, bot);
		dl->AddRect(p0, p1, equipped ? Col(kGold, 0.95f) : SkinCol(hov ? MS().cellEdgeHover : MS().cellEdge), MS().cellRounding, 0, MS().borderWidth * (equipped ? 1.8f : 1.0f));
		const float pad = a_size * 0.08f;
		DrawEntryIcon(dl, a_e, ImVec2(p0.x + pad, p0.y + pad), ImVec2(p1.x - pad, p1.y - pad), 1.0f);

		// hands / voice
		float lx = p0.x + 3;
		auto  badge = [&](const char* a_t) {
            const ImVec2 ts = ImGui::CalcTextSize(a_t);
            dl->AddRectFilled(ImVec2(lx, p0.y + 3), ImVec2(lx + ts.x + 6, p0.y + 5 + ts.y), Col(kHelp, 0.9f), 3.0f);
            dl->AddText(ImVec2(lx + 3, p0.y + 4), IM_COL32(10, 20, 12, 255), a_t);
            lx += ts.x + 8;
		};
		if (a_e.eqLeft) badge(Tr("L", "Л"));
		if (a_e.eqRight) badge(Tr("R", "П"));
		if (a_e.eqVoice) badge(Tr("V", "Г"));
		if (a_e.favorite) {
			const ImVec2 ts = ImGui::CalcTextSize("★");
			TextShadowed(dl, ImVec2(p1.x - ts.x - 4, p0.y + 3), Col(Theme::kWarn), "★");
		}
		if (IsHandSpell(a_e)) {
			const std::string c = std::format("{:.0f}", a_e.cost);
			const ImVec2      ts = ImGui::CalcTextSize(c.c_str());
			TextShadowed(dl, ImVec2(p1.x - ts.x - 4, p1.y - ts.y - 2), Col(a_e.cost > a_magicka ? kHarm : kMagicka), c.c_str());
		}

		EntryInput(a_e, hov);
		ImGui::PopID();
	}

	// what a cell and a row both answer: the tooltip, double click, F, drag, the menu (the item just drawn)
	void MagicWindow::EntryInput(const MagicEntry& a_e, bool a_hov)
	{
		auto*      m = MagicModel::GetSingleton();
		const bool hov = a_hov;
		if (hov && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) EntryTooltip(a_e);
		if (a_e.cat != MagicCat::Abilities) {
			if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) m->RequestEquip(a_e.formId, a_e.twoHanded ? 2 : (ImGui::GetIO().KeyAlt ? 0 : 1));
			if (hov && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false)) m->RequestToggleFavorite(a_e.formId);
			if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
				const RE::FormID id = a_e.formId;
				ImGui::SetDragDropPayload(kMagicPayload, &id, sizeof(id));
				const ImVec2 p = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(48, 48));
				DrawEntryIcon(ImGui::GetWindowDrawList(), a_e, p, ImVec2(p.x + 48, p.y + 48), 1.0f);
				ImGui::SameLine();
				ImGui::TextUnformatted(a_e.name.c_str());
				ImGui::EndDragDropSource();
			}
		}
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
			ctx_ = a_e.formId;
			openCtx_ = true;
		}
	}

	void MagicWindow::DrawRow(const MagicEntry& a_e, float a_w, float a_h, float a_magicka)
	{
		auto*        dl = ImGui::GetWindowDrawList();
		const float  fs = ImGui::GetFontSize();
		const ImVec2 p0 = ImGui::GetCursorScreenPos();
		const ImVec2 p1(p0.x + a_w, p0.y + a_h);
		ImGui::PushID(static_cast<int>(a_e.formId));
		ImGui::InvisibleButton("##mrow", ImVec2(a_w, a_h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool hov = ImGui::IsItemHovered();
		const bool equipped = a_e.eqLeft || a_e.eqRight || a_e.eqVoice;
		if (hov) dl->AddRectFilled(p0, p1, SkinCol(MS().emptyTopHover), MS().cellRounding);
		if (equipped) dl->AddRectFilled(p0, ImVec2(p0.x + 3.0f, p1.y), Col(kGold, 0.9f));
		DrawEntryIcon(dl, a_e, ImVec2(p0.x + 5.0f, p0.y + 2.0f), ImVec2(p0.x + 3.0f + a_h, p1.y - 2.0f), 1.0f);

		// from the right: magicka, level, the category (when there is room); the name takes the rest
		const float ty = p0.y + (a_h - fs) * 0.5f;
		const float nw = std::round(fs * 3.6f);
		float       x = p1.x - 6.0f;
		auto        right = [&](const std::string& a_t, ImU32 a_c, float a_colW) {
            const ImVec2 ts = ImGui::CalcTextSize(a_t.c_str());
            dl->AddText(ImVec2(x - ts.x, ty), a_c, a_t.c_str());
            x -= a_colW;
		};
		if (IsHandSpell(a_e)) right(a_e.concentration ? std::format("{:.0f}/{}", a_e.cost, Tr("s", "с")) : std::format("{:.0f}", a_e.cost), Col(a_e.cost > a_magicka ? kHarm : kMagicka), nw);
		else if (a_e.cat == MagicCat::Shouts) {
			int known = 0;
			for (bool k : a_e.wordKnown) known += k ? 1 : 0;
			right(std::format("{}/3", known), Col(kGold), nw);
		} else x -= nw;
		if (a_w > fs * 20.0f) {
			if (IsHandSpell(a_e)) right(MagicModel::LevelName(a_e.level), Col(Theme::kMuted), std::round(fs * 6.5f));
			else x -= std::round(fs * 6.5f);
		}
		if (a_w > fs * 28.0f) right(MagicModel::CategoryName(a_e.cat), Col(Theme::kMuted), std::round(fs * 7.5f));

		// the name, the hands / voice, the star
		float       nx = p0.x + a_h + 10.0f;
		const float nameEnd = x - 6.0f;
		auto        badge = [&](const char* a_t) {
            const ImVec2 ts = ImGui::CalcTextSize(a_t);
            dl->AddRectFilled(ImVec2(nx, ty - 1), ImVec2(nx + ts.x + 6, ty + ts.y + 1), Col(kHelp, 0.9f), 3.0f);
            dl->AddText(ImVec2(nx + 3, ty), IM_COL32(10, 20, 12, 255), a_t);
            nx += ts.x + 10;
		};
		if (a_e.eqLeft) badge(Tr("L", "Л"));
		if (a_e.eqRight) badge(Tr("R", "П"));
		if (a_e.eqVoice) badge(Tr("V", "Г"));
		if (a_e.favorite) {
			dl->AddText(ImVec2(nx, ty), Col(Theme::kWarn), "★");
			nx += ImGui::CalcTextSize("★").x + 4;
		}
		dl->PushClipRect(ImVec2(nx, p0.y), ImVec2(std::max(nx, nameEnd), p1.y), true);
		dl->AddText(ImVec2(nx, ty), Col(equipped ? kGold : Theme::kText), a_e.name.c_str());
		dl->PopClipRect();
		dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p1.x, p1.y), SkinCol(MS().emptyEdge, 0.5f));

		EntryInput(a_e, hov);
		ImGui::PopID();
	}

	void MagicWindow::RenderGrid(const Game::MagicSnapshot& a_s, float a_h)
	{
		ImGui::PushStyleColor(ImGuiCol_ChildBg, MS().paneBg);
		ImGui::BeginChild("##maggrid", ImVec2(0, a_h), ImGuiChildFlags_Borders);
		const float w = ImGui::GetContentRegionAvail().x;
		const float gap = 5.0f;
		auto*       lays = InventoryLayouts::GetSingleton();
		const float own = lays->GridSize(InvGrid::Magic);  // the layout in use, else [Inventory]; 0: the skin's
		float       want = own > 0.0f ? std::clamp(own, 36.0f, 160.0f) : std::round(64.0f * std::clamp(MS().magicCell, 0.6f, 1.6f));
		if (auto* inv = InventoryWindow::GetSingleton(); const int r = inv->GridWheel(want, 4.0f, 36.0f, 140.0f)) {
			if (r == 2) lays->ResetGrid(InvGrid::Magic);
			else lays->SetGridSize(InvGrid::Magic, want);
			inv->QueueCellSave();
			if (r == 2) {
				const float d = lays->GridSize(InvGrid::Magic);
				want = d > 0.0f ? std::clamp(d, 36.0f, 160.0f) : std::round(64.0f * std::clamp(MS().magicCell, 0.6f, 1.6f));
			}
		}
		const bool  rows = Core::ConfigManager::GetSingleton()->Get().inventoryMagicList;
		const int   cols = rows ? 1 : std::max(1, static_cast<int>((w + gap) / (want + gap)));
		const float cell = std::floor((w - gap * (cols - 1)) / cols);
		const float rowH = std::round(std::max(28.0f, ImGui::GetFontSize() * 2.0f));
		MagicCat    lastCat = MagicCat::COUNT;
		int         col = 0, shown = 0;
		if (rows) ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 1.0f));
		for (const auto& e : a_s.entries) {
			if (!Shows(e, cat_, search_)) continue;
			++shown;
			if ((cat_ == MagicCat::All || cat_ == MagicCat::Favorites) && e.cat != lastCat) {
				if (col != 0) ImGui::NewLine();
				lastCat = e.cat;
				col = 0;
				ImGui::TextColored(kGold, "%s", MagicModel::CategoryName(e.cat));
			}
			if (rows) {
				DrawRow(e, w, rowH, a_s.magicka);
				continue;
			}
			if (col != 0) ImGui::SameLine(0, gap);
			DrawCell(e, cell, a_s.magicka);
			col = (col + 1) % cols;
		}
		if (rows) ImGui::PopStyleVar();
		if (shown == 0) ImGui::TextColored(Theme::kMuted, "%s", Tr("Nothing here.", "Здесь ничего нет."));
		if (openCtx_) {
			openCtx_ = false;
			ImGui::OpenPopup("##magctx");
		}
		if (ImGui::BeginPopup("##magctx")) {
			if (const auto* e = FindEntry(ctx_)) {
				ImGui::TextColored(kGold, "%s", e->name.c_str());
				ImGui::Separator();
				EntryMenu(*e);
			}
			ImGui::EndPopup();
		}
		ImGui::EndChild();
		ImGui::PopStyleColor();
	}

	void MagicWindow::RenderEffectsPane(float a_h)
	{
		const auto& s = MagicModel::GetSingleton()->Get();
		RenderEffects(s, std::max(60.0f, a_h - ImGui::GetFontSize() - 6.0f));
		ImGui::TextColored(Theme::kMuted, "%s", Tr("Time is stopped while the menu is open.", "Пока меню открыто, время стоит."));
	}

	void MagicWindow::RenderEffects(const Game::MagicSnapshot& a_s, float a_h)
	{
		ImGui::PushStyleColor(ImGuiCol_ChildBg, MS().paneBg);
		ImGui::BeginChild("##mageff", ImVec2(0, a_h), ImGuiChildFlags_Borders);
		auto*       dl = ImGui::GetWindowDrawList();
		const float w = ImGui::GetContentRegionAvail().x;
		const float barW = std::min(110.0f, w * 0.28f);
		if (a_s.effects.empty()) ImGui::TextColored(Theme::kMuted, "%s", Tr("No active effects.", "Активных эффектов нет."));
		int idx = 0;
		for (const auto& r : a_s.effects) {
			ImGui::PushID(idx++);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			ImGui::BeginGroup();
			ImGui::Dummy(ImVec2(34, 1));
			ImGui::SameLine(0, 0);
			ImGui::BeginGroup();
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 40 - barW);
			ImGui::TextColored(r.detrimental ? kHarm : Theme::kText, "%s", r.name.c_str());
			if (!r.source.empty() && r.source != r.name) ImGui::TextColored(Theme::kMuted, "%s", r.source.c_str());
			if (!r.description.empty()) ImGui::TextColored(Theme::kMuted, "%s", r.description.c_str());
			if (!r.timerText.empty()) ImGui::TextColored(kGold, "%s", r.timerText.c_str());
			ImGui::PopTextWrapPos();
			ImGui::EndGroup();
			ImGui::EndGroup();
			const ImVec2 p1(p0.x + w, std::max(ImGui::GetItemRectMax().y, p0.y + 34));
			HUD::IconRenderer::GetSingleton()->DrawIcon(dl, r.icon != HUD::IconId::None ? r.icon : (r.detrimental ? HUD::IconId::DebuffDown : HUD::IconId::BuffUp),
				ImVec2(p0.x + 3, p0.y + 3), ImVec2(p0.x + 29, p0.y + 29), Col(r.detrimental ? ImVec4(1.0f, 0.62f, 0.55f, 1) : ImVec4(0.70f, 1.0f, 0.75f, 1)), 1.0f,
				{}, r.localId, r.plugin);
			const std::string t = r.timerText.empty() ? Time(r.remaining) : std::string("⏳");
			const float       tw = ImGui::CalcTextSize(t.c_str()).x;
			dl->AddText(ImVec2(p1.x - tw - 6, p0.y + 3), Col(r.remaining < 0 ? Theme::kMuted : kGold), t.c_str());
			if (r.remaining >= 0.0f && r.duration > 0.0f) {
				const float bx0 = p1.x - barW - 6, bx1 = p1.x - 6, by = p0.y + 22;
				const float f = std::clamp(r.remaining / r.duration, 0.0f, 1.0f);
				dl->AddRectFilled(ImVec2(bx0, by), ImVec2(bx1, by + 4), IM_COL32(0, 0, 0, 170), 2.0f);
				dl->AddRectFilled(ImVec2(bx0, by), ImVec2(bx0 + (bx1 - bx0) * f, by + 4), Col(r.detrimental ? kHarm : kHelp), 2.0f);
			}
			if (!r.plugin.empty() && ImGui::IsMouseHoveringRect(p0, p1) && ImGui::IsWindowHovered()) {
				ImGui::SetTooltip("%s|0x%06X\n%s", r.plugin.c_str(), r.localId,
					Tr("Its own icon: Icons/form_<plugin>_<id>.png, or a rule in effect_icons.json",
					   "Своя иконка: Icons/form_<плагин>_<id>.png или правило в effect_icons.json"));
			}
			ImGui::SetCursorScreenPos(ImVec2(p0.x, p1.y + 4));
			dl->AddLine(ImVec2(p0.x, p1.y + 2), ImVec2(p1.x, p1.y + 2), Col(kFrameC, 0.25f));
			ImGui::Dummy(ImVec2(w, 1));
			ImGui::PopID();
		}
		ImGui::EndChild();
		ImGui::PopStyleColor();
	}
}
