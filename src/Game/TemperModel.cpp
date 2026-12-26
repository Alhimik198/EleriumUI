#include "Game/TemperModel.h"
#include "API/EleriumApiServer.h"
#include "Core/MainTask.h"
#include "Utils/FormUtils.h"
#include "UI/Localization.h"
#include "UI/OverlayRenderer.h"

namespace Elerium::Game
{
	namespace
	{
		RE::CraftingMenu* VanillaMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) return nullptr;
			auto menu = ui->GetMenu<RE::CraftingMenu>();
			return menu.get();
		}

		// SmithingItemEntry::item is declared TESForm* in CommonLib, but for tempering it holds the
		// player's InventoryEntryData* (its first member is the object). Reading it as a form gave garbage
		// form ids and a bad pointer the window drew from (a crash on opening the armour workbench).
		// The movie's own entry carries the form id: prefer that, and take the entry's object only when it agrees.
		RE::TESBoundObject* EntryObject(const RE::CraftingSubMenus::SmithingMenu::SmithingItemEntry& a_e, const RE::GFxValue* a_movieEntry)
		{
			RE::TESBoundObject* fromMovie = nullptr;
			if (a_movieEntry && a_movieEntry->IsObject()) {
				RE::GFxValue id;
				if (a_movieEntry->GetMember("formId", &id) && id.IsNumber()) {
					fromMovie = RE::TESForm::LookupByID<RE::TESBoundObject>(static_cast<RE::FormID>(static_cast<std::uint64_t>(id.GetNumber())));
				}
			}
			if (fromMovie) return fromMovie;
			const auto* ied = reinterpret_cast<const RE::InventoryEntryData*>(a_e.item);
			auto*       obj = ied ? ied->object : nullptr;
			// only trust it when it really is a form of the game
			return obj && RE::TESForm::LookupByID<RE::TESBoundObject>(obj->GetFormID()) == obj ? obj : nullptr;
		}
	}

	TemperModel* TemperModel::GetSingleton()
	{
		static TemperModel instance;
		return &instance;
	}

	RE::CraftingSubMenus::SmithingMenu* TemperModel::Menu() const
	{
		auto* menu = VanillaMenu();
		auto* sub = menu ? menu->GetCraftingSubMenu() : nullptr;
		return sub ? skyrim_cast<RE::CraftingSubMenus::SmithingMenu*>(sub) : nullptr;
	}

	void TemperModel::Publish()
	{
		auto copy = std::make_shared<const std::vector<TemperRow>>(rows_);
		std::scoped_lock lk(mtx_);
		shown_ = std::move(copy);
	}

	bool TemperModel::Attach()
	{
		auto* sm = Menu();
		if (!sm || !sm->furniture) {
			logger::warn("[Temper] no smithing sub-menu to attach to.");
			active_ = false;
			return false;
		}
		const auto type = sm->furniture->workBenchData.benchType.get();
		armor_ = type == RE::TESFurniture::WorkBenchData::BenchType::kSmithingArmor;
		const auto av = sm->furniture->workBenchData.usesSkill.get();
		skill_ = static_cast<std::uint32_t>(av) < static_cast<std::uint32_t>(RE::ActorValue::kTotal) ? av : RE::ActorValue::kSmithing;
		{
			std::scoped_lock lk(mtx_);
			benchName_ = FormUtils::GetDisplayName(sm->furniture);
		}
		active_ = true;
		// the vanilla menu shows the chosen item in 3D: take it out, our page has its own pictures
		if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		{
			std::scoped_lock lk(mtx_);
			lastMessage_.clear();
		}
		pendingIndex_ = -1;
		Refresh(true);
		logger::info("[Temper] attached to '{}' ({}): {} item(s) in the game's list.", benchName_, armor_ ? "armour" : "weapons", rows_.size());
		// what the game's list holds per entry (for diagnosing): the movie's fields and the native ones
		for (std::uint32_t i = 0; i < sm->recipes.size() && i < 3; ++i) {
			const auto& e = sm->recipes[i];
			std::string fields;
			RE::GFxValue entry;
			if (sm->entryList.IsArray() && i < sm->entryList.GetArraySize() && sm->entryList.GetElement(i, &entry) && entry.IsObject()) {
				entry.VisitMembers([&](const char* a_name, const RE::GFxValue& a_v) {
					fields += std::format(" {}=", a_name ? a_name : "?");
					if (a_v.IsString()) fields += a_v.GetString();
					else if (a_v.IsNumber()) fields += std::format("{}", a_v.GetNumber());
					else if (a_v.IsBool()) fields += a_v.GetBool() ? "true" : "false";
					else fields += "...";
				});
			}
			const auto* obj = EntryObject(e, entry.IsObject() ? &entry : nullptr);
			logger::info("[Temper]  #{} {:08X} health? {} skill? {} {} {} flags {} {} {} |{}", i, obj ? obj->GetFormID() : 0, e.unk18, e.unk1C, e.unk20, e.unk24,
				static_cast<int>(e.unk28), static_cast<int>(e.unk29), static_cast<int>(e.unk2A), fields);
		}
		return true;
	}

	void TemperModel::Detach()
	{
		active_ = false;
		rows_.clear();
		Publish();
	}

	void TemperModel::Refresh(bool a_force)
	{
		if (!active_) return;
		const std::uint64_t now = ::GetTickCount64();
		if (!a_force && now - lastRefresh_ < 300) return;
		lastRefresh_ = now;
		auto* sm = Menu();
		auto* p = RE::PlayerCharacter::GetSingleton();
		if (!sm || !p) {
			rows_.clear();
			Publish();
			return;
		}
		const auto counts = p->GetInventoryCounts([](RE::TESBoundObject&) { return true; });
		auto have = [&](RE::TESBoundObject* a_o) -> std::int32_t {
			const auto it = counts.find(a_o);
			return it != counts.end() ? std::max(0, it->second) : 0;
		};
		// the list the game made, in its order (the order the vanilla movie shows and is addressed by)
		std::vector<TemperRow> out;
		const std::uint32_t    n = sm->recipes.size();
		const std::uint32_t    shown = sm->entryList.IsArray() ? sm->entryList.GetArraySize() : 0;
		for (std::uint32_t i = 0; i < n; ++i) {
			const auto& e = sm->recipes[i];
			TemperRow   r;
			r.index = static_cast<int>(i);
			RE::GFxValue entry;
			const bool   haveEntry = i < shown && sm->entryList.GetElement(i, &entry) && entry.IsObject();
			if (haveEntry) {
				RE::GFxValue text, enabled;
				if (entry.GetMember("text", &text) && text.IsString()) r.text = text.GetString();
				if (entry.GetMember("enabled", &enabled) && enabled.IsBool()) r.enabled = enabled.GetBool();
			}
			r.item = EntryObject(e, haveEntry ? &entry : nullptr);
			if (r.text.empty()) r.text = FormUtils::GetDisplayName(r.item);
			if (auto* cobj = e.constructibleObject) {
				r.conditionsOk = !sm->furniture || cobj->CanBeCreatedOnWorkbench(sm->furniture, true);
				for (std::uint32_t k = 0; k < cobj->requiredItems.numContainerObjects; ++k) {
					const auto* c = cobj->requiredItems.containerObjects[k];
					if (!c || !c->obj) continue;
					TemperNeed nd;
					nd.obj = c->obj;
					nd.name = FormUtils::GetDisplayName(c->obj);
					nd.need = std::abs(c->count);
					nd.have = have(c->obj);
					if (nd.have < nd.need) r.haveAll = false;
					r.needs.push_back(std::move(nd));
				}
			}
			out.push_back(std::move(r));
		}
		rows_ = std::move(out);
		// after an "Improve": did the game change the item's line (a better quality)?
		if (pendingIndex_ >= 0 && UI::OverlayRenderer::GameMessageBoxUp()) {
			pendingAsked_ = true;  // it asks first: nothing is judged, and nothing pressed again, before the answer
			pendingAt_ = now;
		}
		if (pendingIndex_ >= 0 && now - pendingAt_ >= 350) {
			std::int32_t mats = 0;
			for (auto* o : pendingNeeds_) mats += have(o);
			const bool changed = pendingNeeds_.empty() ? pendingIndex_ >= static_cast<int>(rows_.size()) || rows_[pendingIndex_].text != pendingText_ : mats < pendingMats_;
			if (!changed && pendingTry_ == 0 && !pendingAsked_) {
				// not improved by the direct call: press the movie's own craft button as the player would
				pendingTry_ = 1;
				pendingAt_ = now;
				Call("ChooseItem", { static_cast<double>(pendingIndex_) });
				const bool pressed = Call("CraftButtonPress", {});
				logger::info("[Temper] no change after CraftSelectedItem; CraftButtonPress {}.", pressed);
				Publish();
				return;
			}
			// the line that was not there before: one of a stack improved stands apart from it
			std::string now_ = pendingText_;
			for (const auto& r : rows_) {
				if (r.item == pendingItem_ && std::ranges::find(pendingTexts_, r.text) == pendingTexts_.end()) now_ = r.text;
			}
			std::string msg = changed ? std::format("{}: {}", UI::Tr("Improved", "Улучшено"), now_)
			                       : pendingAsked_ ? std::string(UI::Tr("Not improved.", "Не улучшено."))
			                       : std::string(UI::Tr("The game did not improve it (a perk is missing, or it is as good as your skill allows).",
			                                            "Игра не улучшила предмет (не хватает перка или качество уже предельное для вашего навыка)."));
			logger::info("[Temper] result: {}", msg);
			if (changed && pendingItem_) API::EmitUiEvent(EleriumAPI::UiEventType::ItemTempered, pendingItem_->GetFormID());
			{
				std::scoped_lock lk(mtx_);
				lastMessage_ = std::move(msg);
			}
			pendingIndex_ = -1;
		}
		Publish();
	}

	bool TemperModel::Call(const char* a_name, std::initializer_list<double> a_args)
	{
		auto* menu = VanillaMenu();
		if (!menu || !menu->uiMovie) return false;
		RE::GFxValue args[2];
		args[0] = a_name;
		menu->uiMovie->CreateArray(&args[1]);
		for (const double v : a_args) args[1].PushBack(RE::GFxValue(v));
		return menu->uiMovie->Invoke("gfx.io.GameDelegate.call", nullptr, args, 2);
	}

	void TemperModel::RequestImprove(int a_index)
	{
		Core::QueueMainTask([a_index]() { TemperModel::GetSingleton()->DoImprove(a_index); });
	}

	void TemperModel::DoImprove(int a_index)
	{
		auto* sm = Menu();
		auto* menu = VanillaMenu();
		if (Busy() || !sm || !menu || !menu->uiMovie || a_index < 0 || static_cast<std::uint32_t>(a_index) >= sm->recipes.size()) return;
		// what the vanilla movie does when the player picks the item and presses the craft button
		sm->selectedIndex = a_index;
		sm->currentIndex = static_cast<std::uint32_t>(a_index);
		auto call = [&](const char* a_name, std::initializer_list<double> a_args) {
			RE::GFxValue args[2];
			args[0] = a_name;
			menu->uiMovie->CreateArray(&args[1]);
			for (const double v : a_args) args[1].PushBack(RE::GFxValue(v));
			return menu->uiMovie->Invoke("gfx.io.GameDelegate.call", nullptr, args, 2);
		};
		pendingIndex_ = a_index;
		pendingAt_ = ::GetTickCount64();
		pendingText_ = a_index < static_cast<int>(rows_.size()) ? rows_[a_index].text : std::string{};
		pendingTry_ = 0;
		pendingAsked_ = false;
		pendingItem_ = nullptr;
		pendingTexts_.clear();
		pendingNeeds_.clear();
		pendingMats_ = 0;
		for (const auto& r : rows_) pendingTexts_.push_back(r.text);
		if (a_index < static_cast<int>(rows_.size())) {
			pendingItem_ = rows_[a_index].item;
			auto* p = RE::PlayerCharacter::GetSingleton();
			for (const auto& n : rows_[a_index].needs) {
				pendingNeeds_.push_back(n.obj);
				if (p) pendingMats_ += p->GetItemCount(n.obj);
			}
		}
		const bool chose = call("ChooseItem", { static_cast<double>(a_index) });
		const bool made = call("CraftSelectedItem", {});
		logger::info("[Temper] improve #{} '{}': choose {}, craft {}.", a_index, a_index < static_cast<int>(rows_.size()) ? rows_[a_index].text : std::string{}, chose, made);
		if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		// the menu rebuilds its list after the improvement: read it again next frame
		// (the periodic refresh judges the result once the movie has rebuilt its list)
	}
}
