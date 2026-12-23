#include "Game/CraftModel.h"
#include "API/EleriumApiServer.h"
#include "Core/MainTask.h"
#include "UI/Localization.h"
#include "UI/OverlayRenderer.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game
{
	namespace
	{
		using UI::Tr;

		// "WeapMaterialIron" / "ArmorMaterialSteelPlate" / "DLC2ArmorMaterialStalhrimHeavy" -> "Iron" ...
		std::string MaterialOf(const RE::TESForm* a_item)
		{
			const auto* kwf = a_item ? a_item->As<RE::BGSKeywordForm>() : nullptr;
			if (!kwf) return {};
			for (std::uint32_t i = 0; i < kwf->numKeywords; ++i) {
				const auto* kw = kwf->keywords[i];
				if (!kw) continue;
				std::string_view id = kw->GetFormEditorID();
				for (std::string_view pre : { "WeapMaterial", "ArmorMaterial", "DLC1WeapMaterial", "DLC1ArmorMaterial", "DLC2WeapMaterial", "DLC2ArmorMaterial" }) {
					if (id.starts_with(pre) && id.size() > pre.size()) {
						std::string m(id.substr(pre.size()));
						for (std::string_view suf : { "Heavy", "Light" }) {
							if (m.size() > suf.size() && std::string_view(m).ends_with(suf)) m.resize(m.size() - suf.size());
						}
						return m;
					}
				}
			}
			return {};
		}

		RE::CraftingMenu* VanillaMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMenu<RE::CraftingMenu>().get() : nullptr;
		}

		// the vanilla constructible-object sub-menu open (unseen) under ours
		RE::CraftingSubMenus::ConstructibleObjectMenu* Menu()
		{
			auto* menu = VanillaMenu();
			auto* sub = menu ? menu->GetCraftingSubMenu() : nullptr;
			return sub ? skyrim_cast<RE::CraftingSubMenus::ConstructibleObjectMenu*>(sub) : nullptr;
		}

		bool Call(const char* a_name, std::initializer_list<double> a_args)
		{
			auto* menu = VanillaMenu();
			if (!menu || !menu->uiMovie) return false;
			RE::GFxValue args[2];
			args[0] = a_name;
			menu->uiMovie->CreateArray(&args[1]);
			for (const double v : a_args) args[1].PushBack(RE::GFxValue(v));
			return menu->uiMovie->Invoke("gfx.io.GameDelegate.call", nullptr, args, 2);
		}

		void Unload3D()
		{
			// the vanilla menu shows the chosen recipe in 3D: our page has its own pictures
			if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		}

		CraftKind KindOf(const RE::TESForm* a_item)
		{
			if (!a_item) return CraftKind::Other;
			if (a_item->Is(RE::FormType::Weapon)) return CraftKind::Weapons;
			if (a_item->Is(RE::FormType::Ammo)) return CraftKind::Ammo;
			if (const auto* armo = a_item->As<RE::TESObjectARMO>()) {
				using S = RE::BGSBipedObjectForm::BipedObjectSlot;
				const auto slots = armo->GetSlotMask();
				if (slots.any(S::kRing, S::kAmulet, S::kCirclet) && armo->armorRating == 0) return CraftKind::Jewelry;
				return CraftKind::Armor;
			}
			if (const auto* alch = a_item->As<RE::AlchemyItem>()) return alch->IsFood() ? CraftKind::Food : CraftKind::Other;
			if (a_item->Is(RE::FormType::Misc, RE::FormType::Ingredient, RE::FormType::SoulGem)) return CraftKind::Materials;
			return CraftKind::Other;
		}
	}

	CraftModel* CraftModel::GetSingleton()
	{
		static CraftModel instance;
		return &instance;
	}

	bool CraftModel::Handles(const RE::TESFurniture* a_bench)
	{
		// recipes from constructible objects; tempering, alchemy and enchanting stay vanilla
		return a_bench && a_bench->workBenchData.benchType.get() == RE::TESFurniture::WorkBenchData::BenchType::kCreateObject;
	}

	RE::TESFurniture* CraftModel::OccupiedBench()
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		auto* proc = p ? p->GetActorRuntimeData().currentProcess : nullptr;
		if (!proc) return nullptr;
		const auto ref = proc->GetOccupiedFurniture().get();
		auto*      base = ref ? ref->GetBaseObject() : nullptr;
		return base ? base->As<RE::TESFurniture>() : nullptr;
	}

	const char* CraftModel::KindName(CraftKind a_k)
	{
		switch (a_k) {
		case CraftKind::All: return Tr("All", "Всё");
		case CraftKind::Available: return Tr("Can make now", "Можно сделать");
		case CraftKind::Favorites: return Tr("Favourites", "Избранное");
		case CraftKind::Weapons: return Tr("Weapons", "Оружие");
		case CraftKind::Armor: return Tr("Armour", "Броня");
		case CraftKind::Jewelry: return Tr("Jewellery", "Украшения");
		case CraftKind::Ammo: return Tr("Ammo", "Боеприпасы");
		case CraftKind::Materials: return Tr("Materials", "Материалы");
		case CraftKind::Food: return Tr("Food", "Еда");
		default: return Tr("Other", "Прочее");
		}
	}

	void CraftModel::Publish()
	{
		auto s = std::make_shared<CraftSnapshot>();
		s->recipes = recipes_;
		std::copy(std::begin(kindCounts_), std::end(kindCounts_), std::begin(s->kindCounts));
		s->benchName = benchName_;
		s->message = message_;
		s->busy = pending_.cobj != nullptr;
		std::scoped_lock lk(mtx_);
		shown_ = std::move(s);
	}

	void CraftModel::SetBench(RE::TESFurniture* a_bench)
	{
		bench_ = a_bench;
		recipes_.clear();
		pending_ = {};
		message_.clear();
		fromMenu_ = false;
		benchName_.clear();
		skill_ = RE::ActorValue::kNone;
		std::fill(std::begin(kindCounts_), std::end(kindCounts_), 0);
		if (!bench_) {
			Publish();
			return;
		}
		benchName_ = FormUtils::GetDisplayName(bench_);
		// "no skill" is stored as 0xFF (cooking pot, tanning rack, smelter), not as kNone
		const auto av = bench_->workBenchData.usesSkill.get();
		skill_ = static_cast<std::uint32_t>(av) < static_cast<std::uint32_t>(RE::ActorValue::kTotal) ? av : RE::ActorValue::kNone;
		Rebuild();
	}

	namespace
	{
		std::string RecipeKey(const RE::TESForm* a_f)
		{
			const auto* file = a_f ? a_f->GetFile(0) : nullptr;
			if (!file) return {};
			return FormUtils::ToLower(std::format("{}|0x{:06X}", file->GetFilename(), a_f->GetLocalFormID()));
		}

		std::filesystem::path FavoritesPath() { return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "craft_favorites.json"; }
	}

	void CraftModel::LoadFavorites()
	{
		favoritesLoaded_ = true;
		favorites_.clear();
		std::error_code ec;
		if (!std::filesystem::exists(FavoritesPath(), ec)) return;
		try {
			std::ifstream in(FavoritesPath(), std::ios::binary);
			const auto    j = nlohmann::json::parse(in, nullptr, true, true);
			if (j.contains("recipes") && j["recipes"].is_array()) {
				for (const auto& e : j["recipes"]) {
					if (e.is_string()) favorites_.insert(FormUtils::ToLower(e.get<std::string>()));
				}
			}
		} catch (const std::exception& e) {
			logger::warn("[Craft] craft_favorites.json not read: {}", e.what());
		}
	}

	void CraftModel::SaveFavorites() const
	{
		std::vector<std::string> list(favorites_.begin(), favorites_.end());
		std::ranges::sort(list);
		nlohmann::json j;
		j["recipes"] = list;
		FormUtils::WriteTextFileAtomicAsync(FavoritesPath(), j.dump(2));
	}

	void CraftModel::ToggleFavorite(const RE::BGSConstructibleObject* a_cobj)
	{
		// the recipes are the game thread's: toggled there
		if (!a_cobj) return;
		const RE::FormID id = a_cobj->GetFormID();
		Core::QueueMainTask([id]() {
			auto* m = CraftModel::GetSingleton();
			if (auto* c = RE::TESForm::LookupByID<RE::BGSConstructibleObject>(id)) m->DoToggleFavorite(c);
		});
	}

	void CraftModel::DoToggleFavorite(const RE::BGSConstructibleObject* a_cobj)
	{
		const auto key = RecipeKey(a_cobj);
		if (key.empty()) return;
		if (!favoritesLoaded_) LoadFavorites();
		if (!favorites_.erase(key)) favorites_.insert(key);
		for (auto& r : recipes_) {
			if (r.cobj == a_cobj) r.favorite = favorites_.contains(key);
		}
		SaveFavorites();
		Refresh(true);
	}

	void CraftModel::Rebuild()
	{
		if (!favoritesLoaded_) LoadFavorites();
		recipes_.clear();
		if (!bench_) return;
		// the vanilla menu's own list when it is there (mods that change it count), else our own pick
		std::vector<std::pair<RE::BGSConstructibleObject*, int>> source;
		auto* sm = Menu();
		fromMenu_ = sm && (!sm->furniture || sm->furniture == bench_) && !sm->recipes.empty();
		if (fromMenu_) {
			for (std::uint32_t i = 0; i < sm->recipes.size(); ++i) {
				if (auto* c = sm->recipes[i].constructibleObject) source.emplace_back(c, static_cast<int>(i));
			}
		} else if (auto* dh = RE::TESDataHandler::GetSingleton()) {
			for (auto* cobj : dh->GetFormArray<RE::BGSConstructibleObject>()) {
				if (cobj && cobj->benchKeyword && cobj->CanBeCreatedOnWorkbench(bench_, true)) source.emplace_back(cobj, -1);
			}
		}
		for (const auto& [cobj, menuIndex] : source) {
			if (!cobj->createdItem) continue;
			auto* item = cobj->createdItem->As<RE::TESBoundObject>();
			if (!item) continue;
			CraftRecipe r;
			r.cobj = cobj;
			r.menuIndex = menuIndex;
			r.item = item;
			r.name = FormUtils::GetDisplayName(item);
			r.kind = static_cast<int>(KindOf(item));
			r.count = std::max<std::int32_t>(1, cobj->data.numConstructed);
			r.value = RE::TESValueForm::GetFormValue(item);
			r.weight = std::max(0.0f, item->GetWeight());
			if (const auto* w = item->As<RE::TESObjectWEAP>()) r.damage = static_cast<float>(w->GetAttackDamage());
			if (auto* a = item->As<RE::TESObjectARMO>()) r.armor = a->GetArmorRating();
			r.favorite = favorites_.contains(RecipeKey(cobj));
			r.group = MaterialOf(item);
			if (r.group.empty()) r.group = KindName(static_cast<CraftKind>(r.kind));
			for (std::uint32_t i = 0; i < cobj->requiredItems.numContainerObjects; ++i) {
				const auto* e = cobj->requiredItems.containerObjects[i];
				if (!e || !e->obj) continue;
				CraftNeed n;
				n.obj = e->obj;
				n.name = FormUtils::GetDisplayName(e->obj);
				n.need = std::abs(e->count);
				r.needs.push_back(std::move(n));
			}
			recipes_.push_back(std::move(r));
		}
		std::ranges::sort(recipes_, [](const CraftRecipe& a, const CraftRecipe& b) {
			if (a.kind != b.kind) return a.kind < b.kind;
			if (a.group != b.group) return a.group < b.group;
			if (a.value != b.value) return a.value < b.value;
			return a.name < b.name;
		});
		logger::info("[Craft] bench '{}' ({:08X}): {} recipe(s), {}.", benchName_, bench_->GetFormID(), recipes_.size(),
			fromMenu_ ? "the vanilla menu's list" : "own list (no vanilla menu)");
		Refresh(true);
	}

	void CraftModel::Refresh(bool a_force)
	{
		if (bench_ && !fromMenu_ && !pending_.cobj) {
			// the vanilla menu may build its list a moment after ours opened: switch to it then
			if (auto* sm = Menu(); sm && !sm->recipes.empty() && (!sm->furniture || sm->furniture == bench_)) {
				Rebuild();
				return;
			}
		}
		CheckPending();
		const std::uint64_t now = ::GetTickCount64();
		if (!a_force && now - lastRefresh_ < 300) return;
		lastRefresh_ = now;
		auto* p = RE::PlayerCharacter::GetSingleton();
		if (!p || !bench_) return;
		const auto counts = p->GetInventoryCounts([](RE::TESBoundObject&) { return true; });
		auto have = [&](RE::TESBoundObject* a_o) -> std::int32_t {
			const auto it = counts.find(a_o);
			return it != counts.end() ? std::max(0, it->second) : 0;
		};
		std::fill(std::begin(kindCounts_), std::end(kindCounts_), 0);
		for (auto& r : recipes_) {
			r.have = have(r.item);
			std::int32_t times = r.needs.empty() ? 99 : INT32_MAX;
			for (auto& n : r.needs) {
				n.have = have(n.obj);
				times = std::min(times, n.need > 0 ? n.have / n.need : times);
			}
			r.canMake = times == INT32_MAX ? 0 : times;
			++kindCounts_[r.kind];
			++kindCounts_[static_cast<int>(CraftKind::All)];
			if (r.canMake > 0) ++kindCounts_[static_cast<int>(CraftKind::Available)];
			if (r.favorite) ++kindCounts_[static_cast<int>(CraftKind::Favorites)];
		}
		Publish();
	}

	void CraftModel::RequestCraft(RE::FormID a_cobj, std::int32_t a_times)
	{
		Core::QueueMainTask([a_cobj, a_times]() { CraftModel::GetSingleton()->DoCraft(a_cobj, a_times); });
	}

	void CraftModel::DoCraft(RE::FormID a_cobj, std::int32_t a_times)
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		auto* cobj = RE::TESForm::LookupByID<RE::BGSConstructibleObject>(a_cobj);
		if (!p || !cobj || !bench_ || pending_.cobj) return;
		if (fromMenu_ && Menu()) {
			// the game's own way: the recipe chosen in its menu, its craft button pressed
			pending_ = {};
			pending_.cobj = cobj;
			pending_.left = std::clamp(a_times, 1, 999) - 1;
			if (!PressCraft()) EndPending(UI::Tr("The game's crafting menu did not take this recipe: nothing made.", "Меню крафта игры не приняло этот рецепт: ничего не сделано."));
			Publish();
			return;
		}
		if (!cobj->CanBeCreatedOnWorkbench(bench_, true)) return;
		int made = 0;
		for (std::int32_t i = 0; i < std::clamp(a_times, 1, 999); ++i) {
			if (!cobj->CreateItem()) break;
			++made;
			if (skill_ != RE::ActorValue::kNone) p->AddSkillExperience(skill_, cobj->CalcSkillUse());
		}
		if (made > 0) {
			API::EmitUiEvent(EleriumAPI::UiEventType::ItemCrafted, cobj->createdItem ? cobj->createdItem->GetFormID() : 0, -1, made);
			if (auto* item = cobj->createdItem ? cobj->createdItem->As<RE::TESBoundObject>() : nullptr) p->PlayPickUpSound(item, true, false);
			logger::info("[Craft] made {} x {:08X} ({}).", made, cobj->createdItem ? cobj->createdItem->GetFormID() : 0, FormUtils::GetDisplayName(cobj->createdItem));
		}
		// a perk / quest condition may now pass for more recipes (or no longer): list again
		Rebuild();
	}

	std::int32_t CraftModel::PendingSignal() const
	{
		// made: the item comes (unless the recipe makes a leveled list), the materials go
		auto* p = RE::PlayerCharacter::GetSingleton();
		const auto* c = pending_.cobj;
		if (!p || !c) return 0;
		std::unordered_set<const RE::TESBoundObject*> mats;
		for (std::uint32_t i = 0; i < c->requiredItems.numContainerObjects; ++i) {
			if (const auto* e = c->requiredItems.containerObjects[i]; e && e->obj) mats.insert(e->obj);
		}
		const auto* made = c->createdItem ? c->createdItem->As<RE::TESBoundObject>() : nullptr;
		const auto counts = p->GetInventoryCounts([&](RE::TESBoundObject& a_o) { return &a_o == made || mats.contains(&a_o); });
		std::int32_t sig = 0;
		for (const auto& [obj, n] : counts) {
			if (obj == made) sig += n;
			else sig -= n;
		}
		return sig;
	}

	bool CraftModel::PressCraft()
	{
		auto* sm = Menu();
		if (!sm || !pending_.cobj) return false;
		int idx = -1;
		for (std::uint32_t i = 0; i < sm->recipes.size(); ++i) {
			if (sm->recipes[i].constructibleObject == pending_.cobj) {
				idx = static_cast<int>(i);
				break;
			}
		}
		if (idx < 0) {
			logger::warn("[Craft] {:08X} is not in the vanilla menu's list now.", pending_.cobj->GetFormID());
			return false;
		}
		pending_.before = PendingSignal();
		sm->currentIndex = static_cast<std::uint32_t>(idx);
		const bool chose = Call("ChooseItem", { static_cast<double>(idx) });
		if (sm->currentIndex != static_cast<std::uint32_t>(idx)) {
			// the movie (a list mod) maps its rows differently: pressing now could make another recipe
			logger::warn("[Craft] the vanilla menu chose row {} for {}: not pressed.", sm->currentIndex, idx);
			Unload3D();
			return false;
		}
		const bool pressed = Call("CraftButtonPress", {});
		Unload3D();
		pending_.at = ::GetTickCount64();
		pending_.tries = 0;
		logger::info("[Craft] make {:08X} '{}' (row {}): choose {}, craft button {}.", pending_.cobj->GetFormID(),
			FormUtils::GetDisplayName(pending_.cobj->createdItem), idx, chose, pressed);
		return pressed;
	}

	void CraftModel::CheckPending()
	{
		if (!pending_.cobj) return;
		const std::uint64_t now = ::GetTickCount64();
		if (UI::OverlayRenderer::GameMessageBoxUp()) {
			pending_.at = now;  // the game asks (an improved / enchanted piece used up): its answer counts
			return;
		}
		if (now - pending_.at < 100) return;
		if (PendingSignal() != pending_.before) {
			++pending_.made;
			if (pending_.left > 0) {
				--pending_.left;
				if (!PressCraft()) EndPending({});
			} else {
				EndPending({});
			}
			return;
		}
		if (now - pending_.at < 700) return;
		if (pending_.tries == 0) {
			// nothing after the button: the movie's direct call, as the temper page does
			pending_.tries = 1;
			pending_.at = now;
			const bool r = Call("CraftSelectedItem", {});
			Unload3D();
			logger::info("[Craft] nothing made after the craft button; CraftSelectedItem {}.", r);
			return;
		}
		EndPending(pending_.made > 0 ? std::string{} : std::string(UI::Tr("The game made nothing (declined, or something is missing).", "Игра ничего не сделала (отказ или чего-то не хватает).")));
	}

	void CraftModel::EndPending(std::string a_msg)
	{
		const auto* c = pending_.cobj;
		const int   made = pending_.made;
		if (c && made > 0) {
			const int n = made * std::max<std::int32_t>(1, c->data.numConstructed);
			API::EmitUiEvent(EleriumAPI::UiEventType::ItemCrafted, c->createdItem ? c->createdItem->GetFormID() : 0, -1, made);
			logger::info("[Craft] made {} x {:08X} ({}) through the vanilla menu.", made, c->createdItem ? c->createdItem->GetFormID() : 0, FormUtils::GetDisplayName(c->createdItem));
			if (a_msg.empty()) a_msg = std::format("{}: {} ×{}", UI::Tr("Made", "Сделано"), FormUtils::GetDisplayName(c->createdItem), n);
		}
		message_ = std::move(a_msg);
		pending_ = {};
		// a perk / quest condition may now pass for more recipes (or no longer): list again
		Rebuild();
	}
}
