#include "UI/CraftWindow.h"
#include "CraftWindowInternal.h"
#include "Game/AlchemyModel.h"
#include "Utils/FormUtils.h"
#include "UI/Localization.h"
#include "UI/Theme.h"
#include "UI/WheelCombo.h"

// The alchemy page of the crafting window: the vanilla alchemy menu mixes underneath, unseen (what is
// chosen, what fits, the potion and its strength, perks, experience: all the game's).

namespace Elerium::UI
{
	using namespace CraftDetail;

	// Alchemy: the ingredients as cells (chosen ones framed in gold, the ones the game greys out dim);
	// the chosen ones, what the potion will be (the game's own result), "Create".
	void CraftWindow::RenderAlchemy()
	{
		auto*       am = Game::AlchemyModel::GetSingleton();
		const auto& s = am->Get();
		const auto& sk = MS();
		const float availW = ImGui::GetContentRegionAvail().x;
		ImGui::TextColored(kGold, "%s", s.benchName.c_str());
		if (auto* info = RE::ActorValueList::GetActorValueInfo(RE::ActorValue::kAlchemy)) {
			ImGui::SameLine(0, 16);
			ImGui::TextColored(Theme::kMuted, "%s %.0f", info->GetFullName(), PlayerSkill(RE::ActorValue::kAlchemy));
		}
		ImGui::SameLine(0, 16);
		ImGui::TextColored(Theme::kMuted, "%s", Tr("The game mixes: results, perks and experience as in vanilla.", "Смешивает сама игра: результат, перки и опыт как в ванили."));
		ImGui::Spacing();
		const float h = ImGui::GetContentRegionAvail().y;
		const float detW = std::floor(std::clamp(availW * 0.34f, 260.0f, 400.0f));

		// the ingredients
		ImGui::PushStyleColor(ImGuiCol_ChildBg, MS().paneBg);
		ImGui::BeginChild("##alchlist", ImVec2(availW - detW - 10.0f, h), ImGuiChildFlags_Borders);
		for (int t = 0; t < 2; ++t) {
			if (t) ImGui::SameLine(0, 4);
			const bool on = alchTab_ == t;
			if (on) Theme::PushActiveButtonStyle();
			if (ImGui::Button(t == 0 ? Tr("Ingredients", "Ингредиенты") : Tr("Recipes", "Рецепты"), ImVec2(120.0f * Big(), 0))) alchTab_ = t;
			if (on) Theme::PopActiveButtonStyle();
		}
		ImGui::SameLine(0, 12);
		ImGui::SetNextItemWidth(std::min(220.0f, ImGui::GetContentRegionAvail().x * 0.4f));
		ImGui::InputTextWithHint("##alchsearch", Tr("Ingredient or effect...", "Ингредиент или эффект..."), &alchSearch_);
		ImGui::SameLine();
		{
			// the effects the player knows, as the vanilla menu's categories
			std::vector<std::string> effects;
			for (const auto& r : s.items) {
				for (const auto& e : r.effects) {
					if (e.known && std::ranges::find(effects, e.name) == effects.end()) effects.push_back(e.name);
				}
			}
			std::ranges::sort(effects);
			ImGui::SetNextItemWidth(std::min(220.0f, ImGui::GetContentRegionAvail().x * 0.6f));
			if (UI::BeginComboW("##alcheffect", alchEffect_.empty() ? Tr("All effects", "Все эффекты") : alchEffect_.c_str())) {
				if (UI::ComboItem(Tr("All effects", "Все эффекты"), alchEffect_.empty())) alchEffect_.clear();
				for (const auto& e : effects) {
					if (UI::ComboItem(e.c_str(), e == alchEffect_)) alchEffect_ = e;
				}
				UI::EndComboW();
			}
		}
		if (alchTab_ == 0) {
			ImGui::SameLine();
			ImGui::Checkbox(Tr("Only what fits", "Только подходящие"), &alchUsableOnly_);
		}
		const std::string q = FormUtils::ToLower(FormUtils::Trim(alchSearch_));
		if (alchTab_ == 1) {
			RenderAlchemyRecipes(s, ImGui::GetContentRegionAvail().x);
			ImGui::EndChild();
			ImGui::PopStyleColor();
			ImGui::SameLine(0, 10);
		}
		auto*       dl = ImGui::GetWindowDrawList();
		const float cell = std::floor(MS().craftCell * 1.1f), gap = 5.0f;
		const float w = ImGui::GetContentRegionAvail().x;
		const int   cols = std::max(1, static_cast<int>((w + gap) / (cell + gap)));
		int         col = 0;
		if (alchTab_ == 0) {
		for (const auto& r : s.items) {
			if (alchUsableOnly_ && !r.usable && !r.selected) continue;
			if (!alchEffect_.empty() && std::ranges::none_of(r.effects, [&](const Game::AlchemyEffect& e) { return e.known && e.name == alchEffect_; })) continue;
			if (!q.empty()) {
				bool hit = FormUtils::ToLower(r.name).contains(q);
				for (const auto& e : r.effects) hit = hit || (e.known && FormUtils::ToLower(e.name).contains(q));
				if (!hit) continue;
			}
			if (col) ImGui::SameLine(0, gap);
			ImGui::PushID(r.index);
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const ImVec2 p1(p0.x + cell, p0.y + cell);
			ImGui::InvisibleButton("##ing", ImVec2(cell, cell));
			const bool   hov = ImGui::IsItemHovered();
			const bool   dim = !r.usable && !r.selected;
			const ImVec4 tc = hov ? sk.cellTopHover : sk.cellTop;
			dl->AddRectFilledMultiColor(p0, p1, SkinCol(tc), SkinCol(tc), SkinBottom(tc, sk.cellBottom), SkinBottom(tc, sk.cellBottom));
			dl->AddRect(p0, p1, r.selected ? SkinCol(sk.gold) : SkinCol(hov ? sk.cellEdgeHover : sk.cellEdge, dim ? 0.5f : 1.0f), sk.cellRounding, 0,
				sk.borderWidth * (r.selected ? 2.0f : 1.0f));
			DrawIcon(dl, r.obj, ImVec2(p0.x + 5, p0.y + 4), ImVec2(p1.x - 5, p1.y - 8), dim);
			const std::string c = std::to_string(r.count);
			const ImVec2      ts = ImGui::CalcTextSize(c.c_str());
			dl->AddRectFilled(ImVec2(p1.x - ts.x - 6, p1.y - ts.y - 3), ImVec2(p1.x - 1, p1.y - 1), IM_COL32(0, 0, 0, 190), 3.0f);
			dl->AddText(ImVec2(p1.x - ts.x - 4, p1.y - ts.y - 2), SkinCol(sk.title), c.c_str());
			if (hov) {
				ImGui::BeginTooltip();
				ImGui::TextColored(kGold, "%s", r.name.c_str());
				for (const auto& e : r.effects) ImGui::TextColored(e.known ? Theme::kText : Theme::kMuted, "%s", e.known ? e.name.c_str() : Tr("(unknown effect)", "(неизвестный эффект)"));
				ImGui::TextColored(Theme::kMuted, "%s", r.selected ? Tr("LMB: take it out", "ЛКМ: убрать") : Tr("LMB: add", "ЛКМ: добавить"));
				ImGui::EndTooltip();
				if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) am->RequestToggle(r.index);
			}
			ImGui::PopID();
			col = (col + 1) % cols;
		}
		ImGui::EndChild();
		ImGui::PopStyleColor();
		ImGui::SameLine(0, 10);
		}

		// the chosen ones and the result
		ImGui::BeginChild("##alchdet", ImVec2(detW, h), ImGuiChildFlags_Borders);
		ImGui::TextColored(Theme::kMuted, "%s (%d / 3)", Tr("Chosen", "Выбрано"), s.chosen);
		for (const auto& r : s.items) {
			if (!r.selected) continue;
			ImGui::PushID(r.index + 100000);
			if (ImGui::SmallButton("✕")) am->RequestToggle(r.index);
			ImGui::PopID();
			ImGui::SameLine();
			ImGui::TextColored(Theme::kText, "%s", r.name.c_str());
		}
		ImGui::Separator();
		if (!s.result.empty()) {
			ImGui::TextColored(kGold, "%s", s.result.c_str());
			for (const auto& e : s.resultEffects) ImGui::BulletText("%s", e.c_str());
		} else {
			ImGui::TextColored(Theme::kMuted, "%s", s.chosen < 2 ? Tr("Choose two or three ingredients.", "Выберите два или три ингредиента.")
			                                                     : Tr("These share no effect.", "У них нет общего эффекта."));
		}
		ImGui::Spacing();
		ImGui::BeginDisabled(s.chosen < 2 || s.result.empty());
		Theme::PushActiveButtonStyle();
		if (ImGui::Button(Tr("Create", "Создать"), ImVec2(-1, 34.0f * Big()))) am->RequestCreate();
		Theme::PopActiveButtonStyle();
		ImGui::EndDisabled();
		if (!s.lastMessage.empty()) ImGui::TextColored(kGold, "%s", s.lastMessage.c_str());
		ImGui::EndChild();
	}

	// Recipes: the mixes of two or three ingredients that make a potion, by what the game does: an
	// effect goes in when two of the chosen have it (known or not). Listed are the effects the player
	// knows on at least one of them - "new" where brewing will show it on another too; an unknown one
	// stays a surprise, as in vanilla. A third ingredient is offered only when it adds an effect the
	// two do not make. As in the vanilla menu, a known mix missing an ingredient the player does not
	// carry shows greyed. Built again only when the ingredients or the filters change.
	namespace
	{
		// a recipe's member: the carried list first, then the known ones not carried
		const Game::AlchemyIngredient& Member(const Game::AlchemySnapshot& a_s, int a_i)
		{
			const auto n = static_cast<int>(a_s.items.size());
			return a_i < n ? a_s.items[static_cast<std::size_t>(a_i)] : a_s.known[static_cast<std::size_t>(a_i - n)];
		}
	}

	void CraftWindow::BuildAlchemyRecipes(const Game::AlchemySnapshot& a_s, const std::string& a_query)
	{
		alchRecipes_.clear();
		const int n = static_cast<int>(a_s.items.size() + a_s.known.size());
		auto      at = [&](int a_i) -> const Game::AlchemyIngredient& { return Member(a_s, a_i); };

		// the effects a mix makes that the player can see: in two of its members, known on one of them
		auto mixFx = [&](std::initializer_list<int> a_members, AlchRecipe& a_out) {
			a_out.fx.clear();
			a_out.fresh.clear();
			std::vector<const RE::EffectSetting*> seen;
			for (const int m : a_members) {
				for (const auto& e : at(m).effects) {
					if (!e.fx || std::ranges::find(seen, e.fx) != seen.end()) continue;
					seen.push_back(e.fx);
					int         have = 0, knownOn = 0;
					std::string name;
					for (const int o : a_members) {
						for (const auto& f : at(o).effects) {
							if (f.fx != e.fx) continue;
							++have;
							if (f.known) {
								++knownOn;
								name = f.name;
							}
						}
					}
					if (have < 2 || knownOn == 0) continue;
					a_out.fx.push_back(std::move(name));
					a_out.fresh.push_back(knownOn < have);
				}
			}
			return static_cast<int>(a_out.fx.size());
		};
		auto finish = [&](AlchRecipe& a_r) {
			a_r.times = INT32_MAX;
			for (int k = 0; k < a_r.size; ++k) a_r.times = std::min(a_r.times, std::max(0, at(a_r.idx[k]).count));
			if (alchCanMakeOnly_ && a_r.times <= 0) return false;
			if (!alchEffect_.empty() && std::ranges::find(a_r.fx, alchEffect_) == a_r.fx.end()) return false;
			if (a_query.empty()) return true;
			for (int k = 0; k < a_r.size; ++k) {
				if (FormUtils::ToLower(at(a_r.idx[k]).name).contains(a_query)) return true;
			}
			return std::ranges::any_of(a_r.fx, [&](const std::string& f) { return FormUtils::ToLower(f).contains(a_query); });
		};

		// pairs, and which pairs make anything (the threes are looked for only around those)
		std::vector<std::uint8_t>      pairFx(static_cast<std::size_t>(n) * n, 0);
		std::vector<std::vector<int>>  next(static_cast<std::size_t>(n));
		auto                           fxOf = [&](int a, int b) { return static_cast<int>(pairFx[static_cast<std::size_t>(a) * n + b]); };
		for (int i = 0; i < n; ++i) {
			for (int j = i + 1; j < n; ++j) {
				AlchRecipe r;
				r.idx = { i, j, -1 };
				r.size = 2;
				const int c = mixFx({ i, j }, r);
				if (c == 0) continue;
				pairFx[static_cast<std::size_t>(i) * n + j] = pairFx[static_cast<std::size_t>(j) * n + i] = static_cast<std::uint8_t>(c);
				next[static_cast<std::size_t>(i)].push_back(j);
				next[static_cast<std::size_t>(j)].push_back(i);
				if (finish(r)) alchRecipes_.push_back(std::move(r));
			}
		}
		// threes: every one of them takes part (two of the three pairs make something), and the three
		// make more than any two of them. Each is reached from the member the other two both pair with.
		std::unordered_set<std::uint64_t> done;
		for (int c = 0; c < n; ++c) {
			const auto& nb = next[static_cast<std::size_t>(c)];
			for (std::size_t x = 0; x < nb.size(); ++x) {
				for (std::size_t y = x + 1; y < nb.size(); ++y) {
					std::array<int, 3> t{ c, nb[x], nb[y] };
					std::ranges::sort(t);
					const std::uint64_t key = (static_cast<std::uint64_t>(t[0]) << 40) | (static_cast<std::uint64_t>(t[1]) << 20) | static_cast<std::uint64_t>(t[2]);
					if (!done.insert(key).second) continue;
					AlchRecipe r;
					r.idx = t;
					r.size = 3;
					const int fx3 = mixFx({ t[0], t[1], t[2] }, r);
					if (fx3 > std::max({ fxOf(t[0], t[1]), fxOf(t[0], t[2]), fxOf(t[1], t[2]) }) && finish(r)) alchRecipes_.push_back(std::move(r));
				}
			}
		}
		// what can be made first; then the most effects; of the same, fewer ingredients; the most brews
		std::ranges::sort(alchRecipes_, [](const AlchRecipe& x, const AlchRecipe& y) {
			if ((x.times > 0) != (y.times > 0)) return x.times > 0;
			if (x.fx.size() != y.fx.size()) return x.fx.size() > y.fx.size();
			if (x.size != y.size) return x.size < y.size;
			return x.times > y.times;
		});
	}

	void CraftWindow::RenderAlchemyRecipes(const Game::AlchemySnapshot& a_s, float a_w)
	{
		auto*             am = Game::AlchemyModel::GetSingleton();
		const std::string q = FormUtils::ToLower(FormUtils::Trim(alchSearch_));
		const int         total = static_cast<int>(a_s.items.size() + a_s.known.size());
		{
			// what the list is made of: rebuilt only when it changes (threes of many: many mixes)
			std::size_t h = std::hash<std::string>{}(q) ^ (std::hash<std::string>{}(alchEffect_) * 31u) ^ (alchCanMakeOnly_ ? 0x5bd1e995u : 0u);
			auto        mix = [&](std::size_t a_v) { h ^= a_v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); };
			mix(a_s.items.size());
			for (const auto* list : { &a_s.items, &a_s.known }) {
				for (const auto& it : *list) {
					mix(static_cast<std::size_t>(it.index));
					mix(static_cast<std::size_t>(it.count));
					mix(reinterpret_cast<std::uintptr_t>(it.obj));
					for (const auto& e : it.effects) mix(reinterpret_cast<std::uintptr_t>(e.fx) * 2u + (e.known ? 1u : 0u));
				}
			}
			if (h != alchRecipeHash_) {
				alchRecipeHash_ = h;
				BuildAlchemyRecipes(a_s, q);
			}
		}
		const int canMake = static_cast<int>(std::ranges::count_if(alchRecipes_, [](const AlchRecipe& r) { return r.times > 0; }));
		ImGui::TextColored(Theme::kMuted, "%s: %d / %d", Tr("Recipes you can make now / known", "Рецептов: можно сделать / известно"), canMake, static_cast<int>(alchRecipes_.size()));
		ImGui::SameLine(0, 16);
		ImGui::Checkbox(Tr("Only what I can make", "Только то, что могу сделать"), &alchCanMakeOnly_);
		ImGui::BeginChild("##alchrecipes", ImVec2(a_w, ImGui::GetContentRegionAvail().y), ImGuiChildFlags_None);
		auto*       dl = ImGui::GetWindowDrawList();
		const float rh = std::floor(46.0f * std::clamp(MS().listRow, 0.7f, 1.6f));
		const float w = ImGui::GetContentRegionAvail().x;
		ImGuiListClipper clip;
		clip.Begin(static_cast<int>(alchRecipes_.size()), rh + ImGui::GetStyle().ItemSpacing.y);
		while (clip.Step()) {
			for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
				const auto& r = alchRecipes_[static_cast<std::size_t>(row)];
				bool        valid = true;
				for (int k = 0; k < r.size; ++k) valid = valid && r.idx[k] >= 0 && r.idx[k] < total;
				ImGui::PushID(row);
				const ImVec2 p0 = ImGui::GetCursorScreenPos();
				ImGui::InvisibleButton("##rc", ImVec2(w, rh));
				if (!valid) {
					ImGui::PopID();
					continue;
				}
				const bool  hov = ImGui::IsItemHovered();
				const bool  active = r.times > 0;
				bool        chosen = active;
				std::string names, missing;
				for (int k = 0; k < r.size; ++k) {
					const auto& it = Member(a_s, r.idx[k]);
					chosen = chosen && it.selected;
					names += (k ? " + " : "") + it.name;
					if (it.count <= 0) missing += (missing.empty() ? "" : ", ") + it.name;
					const float x = p0.x + 4 + (rh - 6) * static_cast<float>(k);
					DrawIcon(dl, it.obj, ImVec2(x, p0.y + 4), ImVec2(x + rh - 10, p0.y + rh - 4), it.count <= 0);
				}
				if ((hov && active) || chosen) dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + rh), chosen ? Col(MS().select, 0.75f) : IM_COL32(255, 255, 255, 12), 3.0f);
				const float tx = p0.x + 8 + (rh - 6) * static_cast<float>(r.size);
				dl->PushClipRect(ImVec2(tx, p0.y), ImVec2(p0.x + w - 46, p0.y + rh), true);
				dl->AddText(ImVec2(tx, p0.y + 4), Col(active ? Theme::kText : Theme::kMuted, active ? 1.0f : 0.7f), names.c_str());
				std::string fx;
				for (std::size_t k = 0; k < r.fx.size(); ++k) {
					fx += (fx.empty() ? "" : ", ") + r.fx[k];
					if (r.fresh[k]) fx += std::format(" ({})", Tr("new", "новое"));
				}
				dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.9f, ImVec2(tx, p0.y + 6 + ImGui::GetFontSize()), active ? Col(kOk, 0.95f) : Col(Theme::kMuted, 0.6f), fx.c_str());
				dl->PopClipRect();
				if (active) {
					const std::string t = std::format("×{}", r.times);
					const float       tw = ImGui::CalcTextSize(t.c_str()).x;
					dl->AddText(ImVec2(p0.x + w - tw - 8, p0.y + 4), Col(Theme::kMuted), t.c_str());
				}
				if (hov) {
					ImGui::BeginTooltip();
					ImGui::TextUnformatted(names.c_str());
					if (active) {
						ImGui::TextUnformatted(Tr("Click: choose these (the result is the game's).", "Клик: выбрать их (результат посчитает игра)."));
					} else {
						ImGui::TextColored(kLack, "%s: %s", Tr("Not carried", "Нет при себе"), missing.c_str());
					}
					if (std::ranges::find(r.fresh, true) != r.fresh.end()) {
						ImGui::TextColored(Theme::kMuted, "%s", Tr("\"new\": known on only some of these ingredients; brewing shows it on the others as well.",
							"«новое»: эффект известен не у всех этих ингредиентов; после варки он откроется и у остальных."));
					}
					ImGui::EndTooltip();
					if (active && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
						// what is chosen and not in the mix goes; the mix comes in (queued in order)
						auto inMix = [&](int a_index) {
							for (int k = 0; k < r.size; ++k) {
								if (Member(a_s, r.idx[k]).index == a_index) return true;
							}
							return false;
						};
						for (const auto& it : a_s.items) {
							if (it.selected && !inMix(it.index)) am->RequestToggle(it.index);
						}
						for (int k = 0; k < r.size; ++k) {
							const auto& it = Member(a_s, r.idx[k]);
							if (!it.selected && it.index >= 0) am->RequestToggle(it.index);
						}
					}
				}
				ImGui::PopID();
			}
		}
		if (alchRecipes_.empty()) ImGui::TextColored(Theme::kMuted, "%s", Tr("No known recipe yet: eat ingredients or brew to find their effects.", "Известных рецептов пока нет: ешьте ингредиенты или варите, чтобы открыть эффекты."));
		ImGui::EndChild();
	}
}
