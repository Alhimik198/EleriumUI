#include "UI/CraftWindow.h"
#include "CraftWindowInternal.h"
#include "Core/Config.h"
#include "Game/EnchantModel.h"
#include "UI/Localization.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"

// The enchanting page of the crafting window: the vanilla enchanting menu works underneath, unseen (what is
// chosen, what fits, the strength, the charge, the perks and the experience: all the game's).

namespace Elerium::UI
{
	using namespace CraftDetail;
	using Kind = Game::EnchantRow::Kind;

	namespace
	{
		// {0} and {1} of a phrase; not std::vformat: a slip in a translation must not throw
		std::string Fill(std::string a_text, const std::string& a_0, const std::string& a_1)
		{
			if (const auto i = a_text.find("{1}"); i != std::string::npos) a_text.replace(i, 3, a_1);
			if (const auto i = a_text.find("{0}"); i != std::string::npos) a_text.replace(i, 3, a_0);
			return a_text;
		}
	}

	void CraftWindow::RenderEnchant()
	{
		auto*       em = Game::EnchantModel::GetSingleton();
		const auto  hold = em->Snapshot();  // this frame's copy
		const auto& s = *hold;
		const float availW = ImGui::GetContentRegionAvail().x;
		const float u = ImGui::GetFontSize() / 17.5f;

		ImGui::TextColored(kGold, "%s", s.benchName.c_str());
		if (auto* info = !em->Active() ? nullptr : RE::ActorValueList::GetActorValueInfo(RE::ActorValue::kEnchanting)) {
			ImGui::SameLine(0, 16);
			ImGui::TextColored(Theme::kMuted, "%s %.0f", info->GetFullName(), PlayerSkill(RE::ActorValue::kEnchanting));
		}
		ImGui::SameLine(0, 24);
		const auto tab = [&](int a_i, const char* a_label) {
			const bool on = enchTab_ == a_i;
			if (on) Theme::PushActiveButtonStyle();
			if (ImGui::Button(a_label, ImVec2(130.0f * u, 0.0f))) enchTab_ = a_i, enchAsk_ = 0;
			if (on) Theme::PopActiveButtonStyle();
		};
		tab(0, Tr("Enchant", "Зачаровать"));
		ImGui::SameLine(0, 6);
		tab(1, Tr("Learn", "Изучить"));
		ImGui::SameLine(0, 16);
		ImGui::SetNextItemWidth(std::max(120.0f, std::min(240.0f * u, ImGui::GetContentRegionAvail().x)));
		ImGui::InputTextWithHint("##ensearch", Tr("Search...", "Поиск..."), &enchSearch_);
		ImGui::Spacing();

		const float h = ImGui::GetContentRegionAvail().y;
		const float detW = std::floor(std::clamp(availW * 0.30f, 250.0f, 400.0f));
		const float gap = 10.0f;
		const std::string query = FormUtils::ToLower(enchSearch_);

		// one list: a_kind's rows, the chosen ones marked
		auto list = [&](const char* a_id, const char* a_title, Kind a_kind, float a_w, const char* a_none) {
			ImGui::BeginChild(a_id, ImVec2(a_w, h), ImGuiChildFlags_Borders);
			ImGui::TextColored(kGold, "%s", a_title);
			auto*       dl = ImGui::GetWindowDrawList();
			const float w = ImGui::GetContentRegionAvail().x;
			const bool  pic = a_kind != Kind::Effect;
			const float line = ImGui::GetTextLineHeight();
			const float rh = std::floor((pic ? line * 2.4f : line * 1.7f) * std::clamp(MS().listRow, 0.7f, 1.6f));
			int         shown = 0;
			for (const auto& r : s.rows) {
				if (r.kind != a_kind || (!query.empty() && FormUtils::ToLower(r.name).find(query) == std::string::npos)) continue;
				++shown;
				ImGui::PushID(r.index);
				const ImVec2 p0 = ImGui::GetCursorScreenPos();
				const bool   hit = ImGui::InvisibleButton("##er", ImVec2(w, rh));
				const bool   hov = ImGui::IsItemHovered();
				const bool   sel = a_kind == Kind::Learn ? enchLearn_ == r.index : r.chosen;
				const bool   can = r.usable && !s.busy;
				if (sel || hov) dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + rh), sel ? Col(MS().select, 0.75f) : IM_COL32(255, 255, 255, 12), 3.0f);
				float x = p0.x + 6.0f;
				if (pic) {
					const float c = rh - 6.0f;
					DrawIcon(dl, r.obj, ImVec2(p0.x + 3, p0.y + 3), ImVec2(p0.x + 3 + c, p0.y + 3 + c), !r.usable);
					x = p0.x + c + 12.0f;
				}
				dl->PushClipRect(ImVec2(x, p0.y), ImVec2(p0.x + w - 4, p0.y + rh), true);
				std::string sub;
				if (!r.soul.empty()) sub = r.soul;
				else if (a_kind == Kind::Learn && !r.usable) sub = Tr("known already", "уже известно");
				const float ty = sub.empty() ? p0.y + (rh - line) * 0.5f : p0.y + (rh - line * 1.9f) * 0.5f;
				AddTextFit(dl, ImVec2(x, ty), p0.x + w - 4 - x, Col(r.usable ? Theme::kText : Theme::kMuted), r.name.c_str());
				if (hov && r.usable && ImGui::CalcTextSize(r.name.c_str()).x * 0.7f > p0.x + w - 4 - x) ImGui::SetTooltip("%s", r.name.c_str());
				if (!sub.empty()) dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f, ImVec2(x, ty + line), Col(Theme::kMuted, 0.9f), sub.c_str());
				dl->PopClipRect();
				if (hit && can) {
					enchAsk_ = 0;  // it was about something else
					if (a_kind == Kind::Learn) enchLearn_ = r.index;
					else em->RequestChoose(r.index);
				}
				if (hov && !r.usable && a_kind != Kind::Learn) ImGui::SetTooltip("%s", Tr("It does not go with what is chosen.", "Не сочетается с выбранным."));
				ImGui::PopID();
			}
			if (shown == 0) {
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextColored(Theme::kMuted, "%s", query.empty() ? a_none : Tr("Nothing by this name.", "Ничего с таким именем."));
				ImGui::PopTextWrapPos();
			}
			ImGui::EndChild();
			ImGui::SameLine(0, gap);
		};

		if (enchTab_ == 1) {
			list("##enlearn", Tr("Enchanted items", "Зачарованные вещи"), Kind::Learn, availW - detW - gap, Tr("Nothing enchanted to learn from.", "Нет зачарованных вещей, у которых можно учиться."));
		} else {
			const float rest = availW - detW - gap * 3.0f;
			const float a = std::floor(rest * 0.38f), b = std::floor(rest * 0.34f);
			list("##enitems", Tr("Item", "Вещь"), Kind::Item, a, Tr("Nothing to enchant.", "Зачаровывать нечего."));
			list("##eneffects", std::format("{}  {}/{}", Tr("Enchantment", "Чары"), s.effects, s.effectsAllowed).c_str(), Kind::Effect, b, Tr("You know no enchantments: learn them from enchanted items.", "Вы не знаете чар: изучите их на зачарованных вещах."));
			list("##engems", Tr("Soul gem", "Камень душ"), Kind::SoulGem, rest - a - b, Tr("No filled soul gems.", "Нет заполненных камней душ."));
		}

		// ---- what will come of it
		ImGui::BeginChild("##endet", ImVec2(detW, h), ImGuiChildFlags_None);
		auto*        dl = ImGui::GetWindowDrawList();
		const float  w = ImGui::GetContentRegionAvail().x;
		const auto   row = [&](auto&& a_is) {
			const auto it = std::ranges::find_if(s.rows, a_is);
			return it == s.rows.end() ? nullptr : &*it;
		};
		const auto picture = [&](RE::TESBoundObject* a_obj) {
			const float  big = std::min(w, MS().craftPicture);
			const ImVec2 ip = ImGui::GetCursorScreenPos();
			dl->AddRectFilled(ip, ImVec2(ip.x + w, ip.y + big), IM_COL32(0, 0, 0, 90), 4.0f);
			DrawIcon(dl, a_obj, ImVec2(ip.x + (w - big) * 0.5f + 8, ip.y + 8), ImVec2(ip.x + (w + big) * 0.5f - 8, ip.y + big - 8), false);
			ImGui::Dummy(ImVec2(w, big + 4));
		};
		// asked here, not in a box of the game's over the hidden window - unless the player wants the game to ask
		const bool gameAsks = Core::ConfigManager::GetSingleton()->Get().confirmCrafting;
		const auto question = [&](const std::string& a_text, const char* a_yes) {
			ImGui::Spacing();
			ImGui::TextColored(Theme::kWarn, "%s", a_text.c_str());
			const float half = (w - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
			Theme::PushActiveButtonStyle();
			const bool yes = ImGui::Button(a_yes, ImVec2(half, 36.0f * Big()));
			Theme::PopActiveButtonStyle();
			ImGui::SameLine();
			if (ImGui::Button(Tr("No", "Нет"), ImVec2(half, 36.0f * Big())) || yes) enchAsk_ = 0;
			return yes;
		};
		if (s.busy) enchAsk_ = 0;
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
		if (enchTab_ == 1) {
			const auto* r = row([&](const Game::EnchantRow& x) { return x.kind == Kind::Learn && x.index == enchLearn_; });
			if (!r) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Choose an item to learn its enchantment. The item is destroyed.", "Выберите вещь, чтобы изучить её чары. Сама вещь будет уничтожена."));
			} else {
				picture(r->obj);
				ImGui::TextColored(kGold, "%s", r->name.c_str());
				if (!r->teaches.empty()) ImGui::TextColored(Theme::kMuted, "%s: %s", Tr("Enchantment", "Чары"), r->teaches.c_str());
				if (enchAsk_ == 2 && r->usable) {
					const std::string text = r->teaches.empty() ? std::format("{} \"{}\"?", Tr("Destroy the item and learn its enchantment:", "Уничтожить вещь и выучить её чары:"), r->name)
					                                            : Fill(Tr("Destroy \"{0}\" and learn \"{1}\"?", "Уничтожить «{0}» и выучить «{1}»?"), r->name, r->teaches);
					if (question(text, Tr("Destroy and learn", "Уничтожить и выучить"))) em->RequestChoose(r->index, true, r->name);
				} else {
					ImGui::TextColored(Theme::kWarn, "%s", Tr("The item will be destroyed.", "Вещь будет уничтожена."));
					ImGui::BeginDisabled(!r->usable || s.busy);
					if (ImGui::Button(r->usable ? Tr("Learn...", "Изучить...") : Tr("Known already", "Уже известно"), ImVec2(-1, 36.0f * Big()))) {
						if (gameAsks) em->RequestChoose(r->index);
						else enchAsk_ = 2;
					}
					ImGui::EndDisabled();
				}
			}
		} else {
			const auto* item = row([](const Game::EnchantRow& x) { return x.kind == Kind::Item && x.chosen; });
			if (item) {
				picture(item->obj);
				// the name: the game makes one, another may be typed
				if (enchNameFor_ != item->index || (!enchNaming_ && enchName_ != s.resultName)) {
					enchName_ = s.resultName;
					enchNameFor_ = item->index;
				}
				ImGui::SetNextItemWidth(-1);
				ImGui::BeginDisabled(s.resultName.empty() || s.busy);
				ImGui::InputTextWithHint("##enname", Tr("Name", "Название"), &enchName_);
				const bool was = std::exchange(enchNaming_, ImGui::IsItemActive());
				if (ImGui::IsItemDeactivatedAfterEdit() && !enchName_.empty() && enchName_ != s.resultName) {
					em->RequestName(enchName_);
					enchNaming_ = true;  // until the new name is back
				}
				(void)was;
				ImGui::EndDisabled();
			} else {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Choose an item, an enchantment and a soul gem.", "Выберите вещь, чары и камень душ."));
			}
			for (const auto& r : s.rows) {
				if (r.kind != Kind::Effect || !r.chosen) continue;
				ImGui::PushID(r.index);
				ImGui::TextUnformatted(r.name.c_str());
				if (r.maxMagnitude > 1.0f) {
					float& v = enchMagnitude_[r.index];
					if (!enchSliding_.contains(r.index)) v = r.magnitude;
					ImGui::SetNextItemWidth(-1);
					ImGui::SliderFloat("##enmag", &v, 1.0f, r.maxMagnitude, Tr("Strength %.0f", "Сила %.0f"), ImGuiSliderFlags_AlwaysClamp);
					if (ImGui::IsItemActive()) enchSliding_.insert(r.index);
					else if (enchSliding_.erase(r.index)) em->RequestMagnitude(r.index, std::round(v));
				}
				ImGui::PopID();
			}
			if (!s.resultEffects.empty()) {
				ImGui::Separator();
				for (const auto& e : s.resultEffects) ImGui::TextUnformatted(e.c_str());
				if (s.weapon && s.cost > 0.0f && s.hasGem) {
					ImGui::TextColored(Theme::kMuted, "%s %.0f", Tr("Uses:", "Зарядов:"), std::floor(s.charge / s.cost));
				}
				if (s.resultValue > 0) ImGui::TextColored(Theme::kMuted, "%s %d", Tr("Value", "Цена"), s.resultValue);
			}
			ImGui::Spacing();
			const char* lacks = !s.hasItem ? Tr("Choose an item", "Выберите вещь") : s.effects == 0 ? Tr("Choose an enchantment", "Выберите чары") : !s.hasGem ? Tr("Choose a soul gem", "Выберите камень душ") : nullptr;
			if (lacks) enchAsk_ = 0;
			if (enchAsk_ == 1) {
				const auto* gem = row([](const Game::EnchantRow& x) { return x.kind == Kind::SoulGem && x.chosen; });
				const std::string gemName = gem ? gem->name : std::string{};
				const std::string& made = s.resultName;
				if (question(Fill(Tr("Make \"{0}\"? This uses up: {1}.", "Создать «{0}»? Будет израсходовано: {1}."), made, gemName), Tr("Enchant", "Зачаровать"))) em->RequestEnchant(true);
			} else {
				ImGui::BeginDisabled(lacks != nullptr || s.busy);
				Theme::PushActiveButtonStyle();
				if (ImGui::Button(lacks ? lacks : Tr("Enchant...", "Зачаровать..."), ImVec2(-1, 36.0f * Big()))) {
					if (gameAsks) em->RequestEnchant();
					else enchAsk_ = 1;
				}
				Theme::PopActiveButtonStyle();
				ImGui::EndDisabled();
			}
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Strength, charge, perks and experience are the game's own.", "Силу, заряд, перки и опыт считает сама игра."));
		}
		if (!s.message.empty()) {
			ImGui::Spacing();
			ImGui::TextColored(kGold, "%s", s.message.c_str());
		}
		ImGui::PopTextWrapPos();
		ImGui::EndChild();
	}
}
