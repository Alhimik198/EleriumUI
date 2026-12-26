#include "Game/AlchemyModel.h"
#include "API/EleriumApiServer.h"
#include "Core/MainTask.h"
#include "Game/CraftConfirm.h"
#include "UI/Localization.h"
#include "UI/OverlayRenderer.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game
{
	namespace
	{
		using AlchemyMenu = RE::CraftingSubMenus::CraftingSubMenus::AlchemyMenu;

		RE::CraftingMenu* VanillaMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) return nullptr;
			auto menu = ui->GetMenu<RE::CraftingMenu>();
			return menu.get();
		}

		std::string EffectLine(const RE::Effect* a_e)
		{
			if (!a_e || !a_e->baseEffect) return {};
			std::string s = FormUtils::GetDisplayName(a_e->baseEffect);
			const float m = a_e->effectItem.magnitude;
			const auto  d = a_e->effectItem.duration;
			if (m > 0.0f) s += std::format(" {:.0f}", m);
			if (d > 0) s += std::format(" {} {}", d, UI::Tr("s", "с"));
			return s;
		}
	}

	AlchemyModel* AlchemyModel::GetSingleton()
	{
		static AlchemyModel instance;
		return &instance;
	}

	AlchemyMenu* AlchemyModel::Menu() const
	{
		auto* menu = VanillaMenu();
		auto* sub = menu ? menu->GetCraftingSubMenu() : nullptr;
		return sub ? skyrim_cast<AlchemyMenu*>(sub) : nullptr;
	}

	bool AlchemyModel::Call(const char* a_name, std::initializer_list<double> a_args)
	{
		auto* menu = VanillaMenu();
		if (!menu || !menu->uiMovie) return false;
		RE::GFxValue args[2];
		args[0] = a_name;
		menu->uiMovie->CreateArray(&args[1]);
		for (const double v : a_args) args[1].PushBack(RE::GFxValue(v));
		return menu->uiMovie->Invoke("gfx.io.GameDelegate.call", nullptr, args, 2);
	}

	bool AlchemyModel::Attach()
	{
		auto* sm = Menu();
		if (!sm) {
			logger::warn("[Alchemy] no alchemy sub-menu to attach to.");
			active_ = false;
			return false;
		}
		benchName_ = sm->furniture ? FormUtils::GetDisplayName(sm->furniture) : std::string(UI::Tr("Alchemy", "Алхимия"));
		lastMessage_.clear();
		pendingCount_ = -1;
		active_ = true;
		if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		Refresh(true);
		{
			// for diagnosing an empty Recipes tab: what the player has and knows of it
			// (read from the game: on this thread Published::Get() may hand back the frame's pinned copy)
			int carried = 0, known = 0;
			for (const auto& e : sm->ingredientEntries) {
				auto* ing = e.ingredient && e.ingredient->object ? e.ingredient->object->As<RE::IngredientItem>() : nullptr;
				if (!ing) continue;
				if (e.ingredient->countDelta > 0) ++carried;
				known += std::popcount(static_cast<unsigned>(ing->gamedata.knownEffectFlags & 0xF));
			}
			logger::info("[Alchemy] attached to '{}': {} ingredient(s) in the game's list ({} carried, {} known effect(s)), purity perk {}.",
				benchName_, sm->ingredientEntries.size(), carried, known, sm->playerHasPurityPerk);
		}
		return true;
	}

	void AlchemyModel::Detach()
	{
		active_ = false;
		snap_.Set(AlchemySnapshot{});
	}

	void AlchemyModel::Refresh(bool a_force)
	{
		if (!active_) return;
		const std::uint64_t now = ::GetTickCount64();
		if (!a_force && now - lastRefresh_ < 250) return;
		lastRefresh_ = now;
		auto* sm = Menu();
		auto* p = RE::PlayerCharacter::GetSingleton();
		AlchemySnapshot s;
		s.benchName = benchName_;
		if (!sm || !p) {
			snap_.Set(std::move(s));
			return;
		}
		const auto counts = p->GetInventoryCounts([](RE::TESBoundObject& a_o) { return a_o.Is(RE::FormType::Ingredient); });
		std::int32_t chosenCount = 0;
		// the magic effects of the chosen ingredients, counted: one shared by two of them makes a potion
		std::unordered_map<const RE::EffectSetting*, int> chosenFx;
		for (std::uint32_t i = 0; i < sm->ingredientEntries.size(); ++i) {
			const auto& e = sm->ingredientEntries[i];
			auto*       obj = e.ingredient ? e.ingredient->object : nullptr;
			auto*       ing = obj ? obj->As<RE::IngredientItem>() : nullptr;
			if (!ing) continue;
			AlchemyIngredient r;
			r.index = static_cast<int>(i);
			r.obj = obj;
			r.name = FormUtils::GetDisplayName(obj);
			const auto it = counts.find(obj);
			r.count = it != counts.end() ? it->second : 0;
			r.selected = e.isSelected != 0;
			r.usable = e.isNotGreyed != 0;
			for (std::uint32_t k = 0; k < ing->effects.size() && k < 4; ++k) {
				const auto* fx = ing->effects[k];
				AlchemyEffect ae;
				ae.known = (ing->gamedata.knownEffectFlags & (1u << k)) != 0;
				ae.fx = fx ? fx->baseEffect : nullptr;
				ae.name = ae.known && fx && fx->baseEffect ? FormUtils::GetDisplayName(fx->baseEffect) : std::string("?");
				r.effects.push_back(std::move(ae));
			}
			if (r.selected) {
				++s.chosen;
				chosenCount += r.count;
				for (const auto* fx : ing->effects) {
					if (fx && fx->baseEffect) ++chosenFx[fx->baseEffect];
				}
			}
			s.items.push_back(std::move(r));
		}
		{
			// the rest of the ingredients the player knows something of (for the Recipes tab)
			std::unordered_set<const RE::TESBoundObject*> carried;
			for (const auto& r : s.items) carried.insert(r.obj);
			if (auto* dh = RE::TESDataHandler::GetSingleton()) {
				for (auto* ing : dh->GetFormArray<RE::IngredientItem>()) {
					if (!ing || carried.contains(ing) || (ing->gamedata.knownEffectFlags & 0xF) == 0) continue;
					const char* name = ing->GetName();
					if (!name || !name[0]) continue;
					AlchemyIngredient r;
					r.obj = ing;
					r.name = FormUtils::GetDisplayName(ing);
					r.usable = false;
					for (std::uint32_t k = 0; k < ing->effects.size() && k < 4; ++k) {
						const auto*   fx = ing->effects[k];
						AlchemyEffect ae;
						ae.known = (ing->gamedata.knownEffectFlags & (1u << k)) != 0;
						ae.fx = fx ? fx->baseEffect : nullptr;
						ae.name = ae.known && fx && fx->baseEffect ? FormUtils::GetDisplayName(fx->baseEffect) : std::string("?");
						r.effects.push_back(std::move(ae));
					}
					s.known.push_back(std::move(r));
				}
			}
		}
		// what the game will make of the chosen ones (its own computation, perks included)
		// the game keeps its "unknown potion" placeholder set at all times: it only stands for a potion when
		// the chosen ones really share an effect (else "These share no effect" and no Create)
		const bool shared = std::ranges::any_of(chosenFx, [](const auto& a_kv) { return a_kv.second >= 2; });
		const RE::AlchemyItem* potion = sm->resultPotion ? sm->resultPotion : (s.chosen >= 2 && shared ? sm->unknownPotion : nullptr);
		if (potion && s.chosen >= 2) {
			s.result = FormUtils::GetDisplayName(potion);
			for (const auto* fx : potion->effects) {
				if (auto line = EffectLine(fx); !line.empty()) s.resultEffects.push_back(std::move(line));
			}
		}
		// after "Create": the chosen ingredients were used up -> a potion was made
		bool retryCraft = false;
		std::unique_lock lk(mtx_);
		if (pendingCount_ >= 0 && UI::OverlayRenderer::GameMessageBoxUp()) pendingAt_ = now;  // it asks or tells first
		if (pendingCount_ >= 0 && now - pendingAt_ >= 300) {
			if (chosenCount < pendingCount_ || s.chosen == 0) {
				lastMessage_ = CraftConfirm::TakeText();  // what the game's box said (made, learnt)
				if (lastMessage_.empty()) lastMessage_ = UI::Tr("Made a potion.", "Зелье создано.");
				logger::info("[Alchemy] made a potion ({} -> {} ingredient(s) chosen).", pendingCount_, chosenCount);
				API::EmitUiEvent(EleriumAPI::UiEventType::ItemCrafted, pendingPotion_, -1, 1);
				pendingCount_ = -1;
			} else if (pendingTry_ == 0) {
				pendingTry_ = 1;
				pendingAt_ = now;
				retryCraft = true;  // called below, once mtx_ is let go
			} else {
				lastMessage_ = UI::Tr("The game made nothing (these do not share a known effect?).", "Игра ничего не создала (у них нет общего известного эффекта?).");
				logger::info("[Alchemy] nothing made.");
				pendingCount_ = -1;
			}
		}
		s.lastMessage = lastMessage_;
		lk.unlock();
		snap_.Set(std::move(s));
		if (retryCraft) {
			const bool r = Call("CraftSelectedItem", {});
			logger::info("[Alchemy] nothing made after CraftButtonPress; CraftSelectedItem {}.", r);
		}
	}

	void AlchemyModel::RequestToggle(int a_index)
	{
		Core::QueueMainTask([a_index]() { AlchemyModel::GetSingleton()->DoToggle(a_index); });
	}

	void AlchemyModel::RequestCreate()
	{
		Core::QueueMainTask([]() { AlchemyModel::GetSingleton()->DoCreate(); });
	}

	void AlchemyModel::DoToggle(int a_index)
	{
		auto* sm = Menu();
		if (!sm || a_index < 0 || static_cast<std::uint32_t>(a_index) >= sm->ingredientEntries.size()) return;
		sm->currentIngredientIdx = static_cast<std::uint32_t>(a_index);
		Call("SetSelectedItem", { static_cast<double>(a_index) });
		const bool ok = Call("ChooseItem", { static_cast<double>(a_index) });
		if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		logger::debug("[Alchemy] choose #{}: {}.", a_index, ok);
		std::scoped_lock lk(mtx_);
		lastMessage_.clear();
		lastRefresh_ = 0;
	}

	void AlchemyModel::DoCreate()
	{
		auto* sm = Menu();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!sm || !player) return;
		std::int32_t chosen = 0;
		const auto   counts = player->GetInventoryCounts([](RE::TESBoundObject& a_o) { return a_o.Is(RE::FormType::Ingredient); });
		for (const auto& e : sm->ingredientEntries) {
			if (!e.isSelected || !e.ingredient || !e.ingredient->object) continue;
			if (const auto it = counts.find(e.ingredient->object); it != counts.end()) chosen += it->second;
		}
		{
			std::scoped_lock lk(mtx_);
			pendingCount_ = chosen;
			pendingPotion_ = sm->resultPotion ? sm->resultPotion->GetFormID() : 0;
			pendingAt_ = ::GetTickCount64();
			pendingTry_ = 0;
		}
		// not under mtx_: the movie's call runs the game's crafting, which may call back into us
		const bool ok = Call("CraftButtonPress", {});
		logger::info("[Alchemy] create: CraftButtonPress {} ({} ingredient(s) chosen).", ok, chosen);
		if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
	}
}
