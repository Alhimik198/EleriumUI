#include "UI/CraftWindow.h"
#include "CraftWindowInternal.h"
#include "Game/AlchemyModel.h"
#include "Utils/FormUtils.h"
#include "UI/MenuSkin.h"
#include "Game/TemperModel.h"
#include "HUD/IconRenderer.h"
#include "HUD/ItemCapture.h"
#include "UI/Localization.h"
#include "UI/Theme.h"
#include "UI/WheelCombo.h"

namespace Elerium::UI
{
	using namespace CraftDetail;

	namespace
	{
		using Game::CraftKind;
		using Game::CraftModel;
		using Game::CraftRecipe;

		HUD::IconId KindIcon(CraftKind a_k)
		{
			using I = HUD::IconId;
			switch (a_k) {
			case CraftKind::Available: return I::BuffUp;
			case CraftKind::Favorites: return I::XpStar;
			case CraftKind::Weapons: return I::Sword;
			case CraftKind::Armor: return I::Armor;
			case CraftKind::Jewelry: return I::XpStar;
			case CraftKind::Ammo: return I::Ammo;
			case CraftKind::Materials: return I::LootBag;
			case CraftKind::Food: return I::Food;
			default: return I::LootBag;
			}
		}

		// lower case for search, in UTF-8 (Cyrillic too: a byte-wise tolower left it as it was)
		std::string Low(const std::string& a_s) { return FormUtils::ToLower(a_s); }

		bool Shows(const CraftRecipe& a_r, CraftKind a_k, const std::string& a_search)
		{
			if (a_k == CraftKind::Available ? a_r.canMake <= 0
			    : a_k == CraftKind::Favorites ? !a_r.favorite
			                                  : (a_k != CraftKind::All && a_r.kind != static_cast<int>(a_k))) return false;
			if (a_search.empty()) return true;
			return Low(a_r.name).find(Low(a_search)) != std::string::npos || Low(a_r.group).find(Low(a_search)) != std::string::npos;
		}
	}

	CraftWindow* CraftWindow::GetSingleton()
	{
		static CraftWindow instance;
		return &instance;
	}

	void CraftWindow::OnOpen()
	{
		order_.clear();
		enchTab_ = enchAsk_ = 0;
		enchLearn_ = enchNameFor_ = -1;
		enchSearch_.clear();
		enchNaming_ = false;
		enchSliding_.clear();
		search_.clear();
		selected_ = 0;
		times_ = 1;
		kind_ = CraftKind::All;
	}

	const CraftRecipe* CraftWindow::Selected() const
	{
		if (!snap_) return nullptr;
		for (const auto& r : snap_->recipes) {
			if (r.cobj && r.cobj->GetFormID() == selected_) return &r;
		}
		return nullptr;
	}

	void CraftWindow::DrawIcon(ImDrawList* a_dl, RE::TESBoundObject* a_obj, ImVec2 a_min, ImVec2 a_max, bool a_dim)
	{
		const ImU32 tint = a_dim ? IM_COL32(150, 150, 150, 150) : IM_COL32(255, 255, 255, 255);
		if (const auto* spr = HUD::ItemCapture::GetSingleton()->GetSprite(a_obj, true); spr && spr->texId && spr->width > 0 && spr->height > 0) {
			const float bw = a_max.x - a_min.x, bh = a_max.y - a_min.y;
			const float s = std::min(bw / spr->width, bh / spr->height);
			const float w = spr->width * s, h = spr->height * s;
			const ImVec2 p0(a_min.x + (bw - w) * 0.5f, a_min.y + (bh - h) * 0.5f);
			a_dl->AddImage(spr->texId, p0, ImVec2(p0.x + w, p0.y + h), spr->uv0, spr->uv1, tint);
			return;
		}
		HUD::IconRenderer::GetSingleton()->DrawIcon(a_dl, HUD::ClassifyFormIcon(a_obj), a_min, a_max, tint);
	}

	void CraftWindow::RenderTemper()
	{
		auto*       t = Game::TemperModel::GetSingleton();
		const auto  rowsHold = t->Rows();  // keep this frame's copy alive while drawing
		const auto& rows = *rowsHold;
		const std::string lastMsg = t->LastMessage();
		const float availW = ImGui::GetContentRegionAvail().x;
		ImGui::TextColored(kGold, "%s", t->BenchName().c_str());
		if (auto* info = RE::ActorValueList::GetActorValueInfo(t->Skill())) {
			ImGui::SameLine(0, 16);
			ImGui::TextColored(Theme::kMuted, "%s %.0f", info->GetFullName(), PlayerSkill(t->Skill()));
		}
		ImGui::SameLine(0, 16);
		ImGui::TextColored(Theme::kMuted, "%s", Tr("The game's own improvement: results, perks and experience as in vanilla.", "Улучшение делает сама игра: результат, перки и опыт как в ванили."));
		ImGui::Spacing();
		const float h = ImGui::GetContentRegionAvail().y;
		const float detW = std::floor(std::clamp(availW * 0.36f, 260.0f, 400.0f));
		if (temperSel_ >= static_cast<int>(rows.size())) temperSel_ = -1;

		// the list
		ImGui::BeginChild("##tmlist", ImVec2(availW - detW - 10.0f, h), ImGuiChildFlags_Borders);
		ImGui::SetNextItemWidth(-1);
		ImGui::InputTextWithHint("##tmsearch", Tr("Search...", "Поиск..."), &temperSearch_);
		auto*       dl = ImGui::GetWindowDrawList();
		const float w = ImGui::GetContentRegionAvail().x;
		int         shown = 0;
		for (const auto& r : rows) {
			if (!temperSearch_.empty() && Low(r.text).find(Low(temperSearch_)) == std::string::npos) continue;
			++shown;
			ImGui::PushID(r.index);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const float  rh = std::floor(44.0f * Big() * std::clamp(MS().listRow, 0.7f, 1.6f));
			const float  tx = 12.0f + 36.0f * Big();
			ImGui::InvisibleButton("##tr", ImVec2(w, rh));
			const bool hov = ImGui::IsItemHovered();
			if (ImGui::IsItemClicked()) temperSel_ = r.index;
			// the game decides on perks and quality: only the materials are ours to check
			const bool can = r.haveAll;
			if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && can) t->RequestImprove(r.index);
			const bool sel = temperSel_ == r.index;
			if (sel || hov) dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + rh), sel ? Col(MS().select, 0.75f) : IM_COL32(255, 255, 255, 12), 3.0f);
			if (r.item) DrawIcon(dl, r.item, ImVec2(p0.x + 4, p0.y + 4 * Big()), ImVec2(p0.x + 4 + 36 * Big(), p0.y + 40 * Big()), !can);
			AddTextFit(dl, ImVec2(p0.x + tx, p0.y + 5 * Big()), w - tx - 4, Col(can ? Theme::kText : Theme::kMuted), r.text.c_str());
			const char* state = !r.haveAll ? Tr("not enough materials", "не хватает материалов") : Tr("materials are there", "материалы есть");
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f, ImVec2(p0.x + tx, p0.y + 23 * Big()), Col(can ? kOk : kLack, 0.9f), state);
			ImGui::PopID();
		}
		if (shown == 0) ImGui::TextColored(Theme::kMuted, "%s", Tr("Nothing here to improve.", "Здесь нечего улучшать."));
		ImGui::EndChild();
		ImGui::SameLine(0, 10);

		// the chosen one
		ImGui::BeginChild("##tmdet", ImVec2(detW, h), ImGuiChildFlags_None);
		const Game::TemperRow* s = nullptr;
		for (const auto& r : rows) {
			if (r.index == temperSel_) s = &r;
		}
		if (!s) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Choose an item. 2xLMB or E improves it.", "Выберите предмет. 2×ЛКМ или E - улучшить."));
			ImGui::PopTextWrapPos();
		} else {
			auto*        ddl = ImGui::GetWindowDrawList();
			const ImVec2 ip = ImGui::GetCursorScreenPos();
			if (s->item) DrawIcon(ddl, s->item, ip, ImVec2(ip.x + 96, ip.y + 96), false);
			ImGui::SetCursorScreenPos(ImVec2(ip.x + 104, ip.y));
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + detW - 110);
			ImGui::TextColored(kGold, "%s", s->text.c_str());
			ImGui::PopTextWrapPos();
			ImGui::SetCursorScreenPos(ImVec2(ip.x, ip.y + 102));
			ImGui::Separator();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Materials", "Материалы"));
			for (const auto& n : s->needs) {
				ImGui::TextColored(n.have >= n.need ? Theme::kText : kLack, "%s", n.name.c_str());
				ImGui::SameLine(detW - 70 * Big());
				ImGui::TextColored(n.have >= n.need ? kOk : kLack, "%d / %d", n.have, n.need);
			}
			ImGui::Spacing();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Perks (for the material, Arcane Blacksmith for enchanted pieces) and the quality limit are the game's to check.",
				"Перки (на материал, «Таинства кузнеца» для зачарованного) и предел качества проверяет сама игра."));
			const bool can = s->haveAll;
			ImGui::BeginDisabled(!can);
			if (ImGui::Button(Tr("Improve  (E)", "Улучшить  (E)"), ImVec2(-1, 36.0f * Big())) ||
			    (can && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_E, false))) {
				t->RequestImprove(s->index);
			}
			ImGui::EndDisabled();
		}
		if (!lastMsg.empty()) {
			ImGui::Spacing();
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + detW);
			ImGui::TextColored(kGold, "%s", lastMsg.c_str());
			ImGui::PopTextWrapPos();
		}
		ImGui::EndChild();
	}

	void CraftWindow::RenderPage(float)
	{
		if (Game::TemperModel::GetSingleton()->Active()) {
			RenderTemper();
			return;
		}
		if (Game::AlchemyModel::GetSingleton()->Active()) {
			RenderAlchemy();
			return;
		}
		if (Game::EnchantModel::GetSingleton()->Active()) {
			RenderEnchant();
			return;
		}
		auto*       m = CraftModel::GetSingleton();
		snap_ = m->Snapshot();
		const float availW = ImGui::GetContentRegionAvail().x;
		ImGui::TextColored(kGold, "%s", snap_->benchName.c_str());
		if (m->Skill() != RE::ActorValue::kNone) {
			if (auto* info = RE::ActorValueList::GetActorValueInfo(m->Skill())) {
				const float lvl = PlayerSkill(m->Skill());
				ImGui::SameLine(0, 16);
				ImGui::TextColored(Theme::kMuted, "%s %.0f", info->GetFullName(), lvl);
			}
		}
		ImGui::Spacing();
		const float h = ImGui::GetContentRegionAvail().y;
		const float kindW = std::floor(std::clamp(availW * 0.20f, 140.0f, 200.0f * Big()));
		const float detW = std::floor(std::clamp(availW * 0.36f, 240.0f, 380.0f));
		RenderKinds(kindW, h);
		ImGui::SameLine(0, 10);
		RenderList(availW - kindW - detW - 20.0f, h);
		ImGui::SameLine(0, 10);
		RenderDetails(detW, h);
	}

	void CraftWindow::RenderKinds(float a_w, float a_h)
	{
		auto* m = CraftModel::GetSingleton();
		ImGui::BeginChild("##crkinds", ImVec2(a_w, a_h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
		auto* dl = ImGui::GetWindowDrawList();
		ImGui::SetNextItemWidth(a_w);
		ImGui::InputTextWithHint("##crsearch", Tr("Search...", "Поиск..."), &search_);
		ImGui::Spacing();
		for (int i = 0; i < static_cast<int>(CraftKind::COUNT); ++i) {
			const auto k = static_cast<CraftKind>(i);
			const int  n = snap_->KindCount(k);
			if (n == 0 && k != CraftKind::All && k != CraftKind::Available && k != CraftKind::Favorites && k != kind_) continue;
			ImGui::PushID(i);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const float  rh = std::floor(30.0f * Big() * std::clamp(MS().listRow, 0.7f, 1.6f));
			if (ImGui::InvisibleButton("##k", ImVec2(a_w, rh))) kind_ = k;
			const bool act = k == kind_;
			const bool hov = ImGui::IsItemHovered();
			if (act || hov) dl->AddRectFilled(p0, ImVec2(p0.x + a_w, p0.y + rh), act ? Col(MS().select, 0.85f) : IM_COL32(255, 255, 255, 14), 3.0f);
			HUD::IconRenderer::GetSingleton()->DrawIcon(dl, KindIcon(k), ImVec2(p0.x + 6, p0.y + 5 * Big()), ImVec2(p0.x + 6 + 20 * Big(), p0.y + 25 * Big()),
				Col(SkinInk(act ? ImVec4(1, 0.93f, 0.85f, 1) : ImVec4(0.75f, 0.70f, 0.62f, 1))));
			const std::string cnt = std::to_string(n);
			const float       tw = ImGui::CalcTextSize(cnt.c_str()).x;
			dl->AddText(ImVec2(p0.x + a_w - tw - 6, p0.y + 7 * Big()), Col(Theme::kMuted, 0.8f), cnt.c_str());
			AddTextFit(dl, ImVec2(p0.x + 14 + 20 * Big(), p0.y + 7 * Big()), a_w - tw - 26 - 20 * Big(), Col(act ? Theme::kText : Theme::kMuted), CraftModel::KindName(k), 0.5f);
			ImGui::PopID();
		}
		ImGui::EndChild();
	}

	void CraftWindow::OrderRows()
	{
		rows_.clear();
		std::unordered_map<RE::FormID, const CraftRecipe*> byId;
		for (const auto& r : snap_->recipes) byId.emplace(r.cobj->GetFormID(), &r);
		const bool same = order_.size() == byId.size() && std::ranges::all_of(order_, [&](RE::FormID id) { return byId.contains(id); });
		if (!same) {
			std::set<std::pair<int, std::string>> open;  // groups with something to make
			for (const auto& r : snap_->recipes) {
				if (r.canMake > 0) open.emplace(r.kind, r.group);
			}
			std::vector<const CraftRecipe*> all;
			for (const auto& r : snap_->recipes) all.push_back(&r);
			// otherwise as the model has them: by kind, group, value
			std::ranges::stable_sort(all, [&](const CraftRecipe* a, const CraftRecipe* b) {
				const std::pair<int, std::string> ga{ a->kind, a->group }, gb{ b->kind, b->group };
				if (ga != gb) {
					const bool oa = open.contains(ga), ob = open.contains(gb);
					return oa != ob ? oa : ga < gb;
				}
				return (a->canMake > 0) > (b->canMake > 0);
			});
			order_.clear();
			for (const auto* r : all) order_.push_back(r->cobj->GetFormID());
		}
		for (const auto id : order_) {
			if (const auto it = byId.find(id); it != byId.end()) rows_.push_back(it->second);
		}
	}

	void CraftWindow::RenderList(float a_w, float a_h)
	{
		OrderRows();
		if (!Selected()) {  // nothing chosen yet: the first that can be made, else the first
			const CraftRecipe* first = nullptr;
			for (const auto* r : rows_) {
				if (!Shows(*r, kind_, search_)) continue;
				if (!first) first = r;
				if (r->canMake > 0) {
					first = r;
					break;
				}
			}
			if (first) {
				selected_ = first->cobj->GetFormID();
				times_ = 1;
			}
		}
		auto* m = CraftModel::GetSingleton();
		ImGui::PushStyleColor(ImGuiCol_ChildBg, MS().paneBg);
		ImGui::BeginChild("##crlist", ImVec2(a_w, a_h), ImGuiChildFlags_Borders);
		auto*       dl = ImGui::GetWindowDrawList();
		const float w = ImGui::GetContentRegionAvail().x;
		std::string lastGroup = "\x01";
		int         shown = 0;
		for (const auto* row : rows_) {
			const auto& r = *row;
			if (!Shows(r, kind_, search_)) continue;
			++shown;
			if (r.group != lastGroup) {
				lastGroup = r.group;
				ImGui::TextColored(kGold, "%s", r.group.c_str());
			}
			const RE::FormID id = r.cobj->GetFormID();
			ImGui::PushID(static_cast<int>(id));
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const float  rh = std::floor(40.0f * Big() * std::clamp(MS().listRow, 0.7f, 1.6f));
			const float  tx = 12.0f + 34.0f * Big();
			ImGui::InvisibleButton("##row", ImVec2(w, rh));
			const bool hov = ImGui::IsItemHovered();
			if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
				if (selected_ != id) times_ = 1;
				selected_ = id;
			}
			if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && r.canMake > 0 && !(snap_ && snap_->busy)) m->RequestCraft(id, 1);
			if ((hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) || (hov && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false))) {
				m->ToggleFavorite(r.cobj);
			}
			const bool sel = selected_ == id;
			const bool can = r.canMake > 0;
			if (sel || hov) dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + rh), sel ? Col(MS().select, 0.75f) : IM_COL32(255, 255, 255, 12), 3.0f);
			DrawIcon(dl, r.item, ImVec2(p0.x + 4, p0.y + 3 * Big()), ImVec2(p0.x + 4 + 34 * Big(), p0.y + 37 * Big()), !can);
			const std::string nm = r.count > 1 ? std::format("{} ({})", r.name, r.count) : r.name;
			dl->PushClipRect(ImVec2(p0.x + tx, p0.y), ImVec2(p0.x + w - 40 * Big(), p0.y + rh), true);
			AddTextFit(dl, ImVec2(p0.x + tx, p0.y + 4 * Big()), w - tx - 40 * Big(), Col(can ? Theme::kText : Theme::kMuted), nm.c_str());
			// what is short first and in red, the rest as usual: three fit
			std::vector<const Game::CraftNeed*> needs;
			for (const auto& n : r.needs) needs.push_back(&n);
			std::ranges::stable_sort(needs, std::ranges::greater{}, [](const Game::CraftNeed* n) { return n->have < n->need; });
			const float subSize = ImGui::GetFontSize() * 0.85f;
			float       nx = p0.x + tx;
			for (std::size_t i = 0; i < needs.size(); ++i) {
				const bool        more = i == 3;
				const std::string part = more ? std::string("...") : std::format("{} {}/{}{}", needs[i]->name, needs[i]->have, needs[i]->need, i + 1 < needs.size() ? ", " : "");
				dl->AddText(ImGui::GetFont(), subSize, ImVec2(nx, p0.y + 21 * Big()), Col(!more && needs[i]->have < needs[i]->need ? kLack : Theme::kMuted, 0.9f), part.c_str());
				if (more) break;
				nx += ImGui::GetFont()->CalcTextSizeA(subSize, FLT_MAX, 0.0f, part.c_str()).x;
			}
			dl->PopClipRect();
			float rx = p0.x + w - 6;
			if (can) {
				const std::string c = std::format("x{}", r.canMake);
				const float       tw = ImGui::CalcTextSize(c.c_str()).x;
				rx -= tw;
				dl->AddText(ImVec2(rx, p0.y + 12 * Big()), Col(kOk), c.c_str());
				rx -= 6;
			}
			if (r.favorite) {
				const float tw = ImGui::CalcTextSize("★").x;
				dl->AddText(ImVec2(rx - tw, p0.y + 12 * Big()), Col(Theme::kWarn), "★");
			}
			ImGui::PopID();
		}
		if (shown == 0) ImGui::TextColored(Theme::kMuted, "%s", Tr("Nothing to make here.", "Здесь нечего сделать."));
		ImGui::EndChild();
		ImGui::PopStyleColor();
	}

	void CraftWindow::RenderDetails(float a_w, float a_h)
	{
		ImGui::BeginChild("##crdet", ImVec2(a_w, a_h), ImGuiChildFlags_None);
		const auto* r = Selected();
		if (!r) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Choose what to make.", "Выберите, что сделать."));
			ImGui::PopTextWrapPos();
			ImGui::Spacing();
			ImGui::TextColored(Theme::kMuted, "%s", Tr("2xLMB: make one", "2xЛКМ: сделать одну"));
			ImGui::EndChild();
			return;
		}
		auto*        m = CraftModel::GetSingleton();
		auto*        dl = ImGui::GetWindowDrawList();
		const float  w = ImGui::GetContentRegionAvail().x;
		const ImVec2 ip = ImGui::GetCursorScreenPos();
		const float  big = std::min(w, MS().craftPicture);
		dl->AddRectFilled(ip, ImVec2(ip.x + w, ip.y + big), IM_COL32(0, 0, 0, 90), 4.0f);
		DrawIcon(dl, r->item, ImVec2(ip.x + (w - big) * 0.5f + 8, ip.y + 8), ImVec2(ip.x + (w + big) * 0.5f - 8, ip.y + big - 8), false);
		HUD::ItemCapture::GetSingleton()->Prioritize(r->item);
		ImGui::Dummy(ImVec2(w, big + 4));
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
		ImGui::TextColored(kGold, "%s", r->name.c_str());
		ImGui::PopTextWrapPos();
		if (ImGui::SmallButton(r->favorite ? Tr("★ In favourites (F)", "★ В избранном (F)") : Tr("☆ To favourites (F)", "☆ В избранное (F)"))) m->ToggleFavorite(r->cobj);
		if (r->count > 1) ImGui::TextColored(Theme::kMuted, Tr("Makes %d at once", "За раз: %d шт."), r->count);
		if (r->damage > 0) ImGui::Text("%s: %.0f", Tr("Damage", "Урон"), r->damage);
		if (r->armor > 0) ImGui::Text("%s: %.0f", Tr("Armour", "Броня"), r->armor);
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
		ImGui::TextColored(Theme::kMuted, "%s %.1f   %s %d   %s %d", Tr("Weight", "Вес"), r->weight, Tr("Value", "Цена"), r->value, Tr("You have", "У вас"), r->have);
		ImGui::PopTextWrapPos();
		ImGui::Separator();
		ImGui::TextColored(Theme::kMuted, "%s", Tr("Needs:", "Нужно:"));
		{
			// the materials as cells, as in the bag: picture, have / need in the corner, red when short
			const float cell = MS().craftCell, gap = 5.0f;
			const int   cols = std::max(1, static_cast<int>((w + gap) / (cell + gap)));
			int         col = 0;
			for (const auto& n : r->needs) {
				const int    want = n.need * std::max(1, times_);
				const bool   ok = n.have >= want;
				if (col != 0) ImGui::SameLine(0, gap);
				const ImVec2 p0 = ImGui::GetCursorScreenPos();
				const ImVec2 p1(p0.x + cell, p0.y + cell);
				ImGui::PushID(static_cast<int>(n.obj ? n.obj->GetFormID() : 0));
				ImGui::InvisibleButton("##need", ImVec2(cell, cell));
				const bool hov = ImGui::IsItemHovered();
				ImGui::PopID();
				const ImVec4 topC = hov ? MS().cellTopHover : MS().cellTop;
				const ImU32  top = SkinCol(topC), bot = SkinBottom(topC, MS().cellBottom);
				dl->AddRectFilledMultiColor(p0, p1, top, top, bot, bot);
				dl->AddRect(p0, p1, ok ? SkinCol(hov ? MS().cellEdgeHover : MS().cellEdge) : Col(kLack, 0.9f), MS().cellRounding, 0, MS().borderWidth * (ok ? 1.0f : 1.6f));
				DrawIcon(dl, n.obj, ImVec2(p0.x + 5, p0.y + 4), ImVec2(p1.x - 5, p1.y - 8), !ok);
				const std::string c = std::format("{}/{}", n.have, want);
				const float       full = ImGui::CalcTextSize(c.c_str()).x, fz = ImGui::GetFontSize() * std::min(1.0f, (cell - 8.0f) / std::max(1.0f, full));  // the whole number
				const ImVec2      ts = ImGui::GetFont()->CalcTextSizeA(fz, FLT_MAX, 0.0f, c.c_str());
				dl->AddRectFilled(ImVec2(p1.x - ts.x - 6, p1.y - ts.y - 3), ImVec2(p1.x - 1, p1.y - 1), IM_COL32(0, 0, 0, 190), 3.0f);
				dl->AddText(ImGui::GetFont(), fz, ImVec2(p1.x - ts.x - 4, p1.y - ts.y - 2), Col(ok ? kOk : kLack), c.c_str());
				if (hov) ImGui::SetTooltip("%s\n%s: %d   %s: %d", n.name.c_str(), Tr("You have", "У вас"), n.have, Tr("Needed", "Нужно"), want);
				col = (col + 1) % cols;
			}
		}
		if (r->needs.empty()) ImGui::TextColored(Theme::kMuted, "%s", Tr("nothing", "ничего"));
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
		const int maxTimes = std::max(1, std::min(r->canMake, 99));
		times_ = std::clamp(times_, 1, maxTimes);
		ImGui::BeginDisabled(r->canMake <= 1);
		ImGui::SetNextItemWidth(w);
		ImGui::SliderInt("##crtimes", &times_, 1, maxTimes, Tr("Times: %d", "Раз: %d"));
		ImGui::EndDisabled();
		const bool busy = snap_ && snap_->busy;  // the game is still making the last one
		const bool can = r->canMake > 0 && !busy;
		ImGui::BeginDisabled(!can);
		const std::string lbl = r->canMake <= 0 ? std::string(Tr("Not enough materials", "Не хватает материалов"))
		                                        : std::format("{} ({})##crgo", Tr("Make", "Сделать"), times_ * r->count);
		if (ImGui::Button(lbl.c_str(), ImVec2(w, 34.0f * Big())) || (can && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_E, false))) {
			m->RequestCraft(r->cobj->GetFormID(), times_);
			times_ = 1;
		}
		ImGui::EndDisabled();
		ImGui::TextColored(Theme::kMuted, "%s", Tr("E: make", "E: сделать"));
		if (snap_ && !snap_->message.empty()) {
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
			ImGui::TextColored(kGold, "%s", snap_->message.c_str());
			ImGui::PopTextWrapPos();
		}
		ImGui::EndChild();
	}
}
