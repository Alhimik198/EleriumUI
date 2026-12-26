#include "Game/EnchantModel.h"
#include "API/EleriumApiServer.h"
#include "Core/MainTask.h"
#include "Game/CraftConfirm.h"
#include "UI/Localization.h"
#include "UI/OverlayRenderer.h"
#include "Utils/FormUtils.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		using Menu_t = RE::CraftingSubMenus::EnchantConstructMenu;
		using Flag = Menu_t::FilterFlag;
		using Kind = EnchantRow::Kind;

		RE::CraftingMenu* VanillaMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) return nullptr;
			auto menu = ui->GetMenu<RE::CraftingMenu>();
			return menu.get();
		}

		std::optional<Kind> KindOf(const Menu_t::CategoryListEntry& a_e)
		{
			if (a_e.filterFlag.any(Flag::EnchantWeapon, Flag::EnchantArmor)) return Kind::Item;
			if (a_e.filterFlag.any(Flag::DisenchantWeapon, Flag::DisenchantArmor)) return Kind::Learn;
			if (a_e.filterFlag.any(Flag::EffectWeapon, Flag::EffectArmor)) return Kind::Effect;
			if (a_e.filterFlag.any(Flag::SoulGem)) return Kind::SoulGem;
			return std::nullopt;
		}

		// the movie's category of a kind (its list has a divider between the two halves)
		int CategoryOf(Kind a_k)
		{
			switch (a_k) {
			case Kind::Learn: return 0;
			case Kind::Item: return 2;
			case Kind::Effect: return 3;
			default: return 4;
			}
		}

		const char* Soul(RE::SOUL_LEVEL a_l)
		{
			switch (a_l) {
			case RE::SOUL_LEVEL::kPetty: return UI::Tr("Petty", "Ничтожная");
			case RE::SOUL_LEVEL::kLesser: return UI::Tr("Lesser", "Малая");
			case RE::SOUL_LEVEL::kCommon: return UI::Tr("Common", "Обычная");
			case RE::SOUL_LEVEL::kGreater: return UI::Tr("Greater", "Большая");
			case RE::SOUL_LEVEL::kGrand: return UI::Tr("Grand", "Великая");
			default: return "";
			}
		}

		std::string EffectLine(const RE::Effect& a_e)
		{
			if (!a_e.baseEffect) return {};
			std::string s = FormUtils::GetDisplayName(a_e.baseEffect);
			if (a_e.effectItem.magnitude > 0.0f) s += std::format(" {:.0f}", a_e.effectItem.magnitude);
			if (a_e.effectItem.duration > 0) s += std::format(", {} {}", a_e.effectItem.duration, UI::Tr("s", "с"));
			return s;
		}

		// an armour effect goes on pieces of some kinds only: the list of their keywords is the enchantment's
		bool WornFits(const Menu_t::EnchantmentEntry& a_effect, const Menu_t::ItemChangeEntry& a_item)
		{
			const auto* armor = a_item.data && a_item.data->object ? a_item.data->object->As<RE::TESObjectARMO>() : nullptr;
			if (!armor) return true;
			const auto* list = a_effect.data ? a_effect.data->data.wornRestrictions : nullptr;
			return list && std::ranges::any_of(armor->GetKeywords(), [&](const RE::BGSKeyword* k) { return k && list->HasForm(k); });
		}

		// Would the menu take this row now? Its own rule, read off what is chosen. Not its enabledFilters: that is
		// worked out only when something is chosen and stays as it was after an item is enchanted
		bool Goes(const Menu_t& a_menu, const Menu_t::CategoryListEntry& a_e)
		{
			const auto& chosen = a_menu.selected;
			const auto* item = chosen.item.get();
			const auto* first = chosen.effects.empty() ? nullptr : chosen.effects[0].get();
			if (a_e.filterFlag.any(Flag::EnchantWeapon)) return !first || first->filterFlag.any(Flag::EffectWeapon);
			if (a_e.filterFlag.any(Flag::EffectWeapon)) return !item || item->filterFlag.any(Flag::EnchantWeapon);
			if (a_e.filterFlag.any(Flag::EnchantArmor)) {
				if (first && !first->filterFlag.any(Flag::EffectArmor)) return false;
				return std::ranges::all_of(chosen.effects, [&](const auto& e) { return !e.get() || WornFits(*e, static_cast<const Menu_t::ItemChangeEntry&>(a_e)); });
			}
			if (a_e.filterFlag.any(Flag::EffectArmor)) {
				if (!item) return true;
				return item->filterFlag.any(Flag::EnchantArmor) && WornFits(static_cast<const Menu_t::EnchantmentEntry&>(a_e), *item);
			}
			return true;  // soul gems go with everything
		}

		std::int32_t CountOf(RE::TESBoundObject* a_o)
		{
			auto* p = RE::PlayerCharacter::GetSingleton();
			return p && a_o ? p->GetItemCount(a_o) : 0;
		}
	}

	EnchantModel* EnchantModel::GetSingleton()
	{
		static EnchantModel instance;
		return &instance;
	}

	Menu_t* EnchantModel::Menu() const
	{
		auto* menu = VanillaMenu();
		auto* sub = menu ? menu->GetCraftingSubMenu() : nullptr;
		return sub ? skyrim_cast<Menu_t*>(sub) : nullptr;
	}

	bool EnchantModel::Call(const char* a_name, std::initializer_list<RE::GFxValue> a_args)
	{
		auto* menu = VanillaMenu();
		if (!menu || !menu->uiMovie) return false;
		RE::GFxValue args[2];
		args[0] = a_name;
		menu->uiMovie->CreateArray(&args[1]);
		for (const auto& v : a_args) args[1].PushBack(v);
		return menu->uiMovie->Invoke("gfx.io.GameDelegate.call", nullptr, args, 2);
	}

	bool EnchantModel::Attach()
	{
		auto* sm = Menu();
		if (!sm) {
			logger::warn("[Enchant] no enchanting sub-menu to attach to.");
			active_ = false;
			return false;
		}
		benchName_ = sm->furniture ? FormUtils::GetDisplayName(sm->furniture) : std::string(UI::Tr("Enchanting", "Зачарование"));
		message_.clear();
		pending_ = Pending::None;
		agreed_ = false;
		active_ = true;
		if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		Refresh(true);
		const auto s = Snapshot();
		std::array<int, static_cast<int>(Kind::COUNT)> n{};
		for (const auto& r : s->rows) ++n[static_cast<std::size_t>(r.kind)];
		logger::info("[Enchant] attached to '{}': {} item(s), {} effect(s), {} soul gem(s), {} to learn from.", benchName_, n[0], n[1], n[2], n[3]);
		return true;
	}

	void EnchantModel::Detach()
	{
		active_ = false;
		pending_ = Pending::None;
		agreed_ = false;
		std::scoped_lock lk(mtx_);
		shown_ = std::make_shared<const EnchantSnapshot>();
	}

	void EnchantModel::Refresh(bool a_force)
	{
		if (!Active()) return;
		const std::uint64_t now = ::GetTickCount64();
		if (!a_force && now - lastRefresh_ < 250) return;
		lastRefresh_ = now;
		EnchantSnapshot s;
		s.benchName = benchName_;
		const bool ok = Utils::SafeStage("Enchant.Refresh", 0, [&]() {
			auto* sm = Menu();
			if (!sm) return;
			s.effectsAllowed = std::max(1, static_cast<int>(sm->selected.numEnchantmentsAllowed));
			s.hasItem = sm->selected.item.get() != nullptr;
			s.hasGem = sm->selected.soulGem.get() != nullptr;
			s.effects = static_cast<int>(sm->selected.effects.size());
			for (std::uint32_t i = 0; i < sm->listEntries.size(); ++i) {
				auto* e = sm->listEntries[i].get();
				if (!e) continue;
				const auto kind = KindOf(*e);
				if (!kind) continue;
				EnchantRow r;
				r.index = static_cast<int>(i);
				r.kind = *kind;
				r.chosen = e->selected;
				r.usable = *kind == Kind::Learn ? e->enabled : e->selected || Goes(*sm, *e);
				if (*kind == Kind::Effect) {
					const auto* ee = static_cast<const Menu_t::EnchantmentEntry*>(e);
					r.name = FormUtils::GetDisplayName(ee->data);
					r.magnitude = ee->magnitude;
					r.maxMagnitude = ee->maxMagnitude;
				} else if (auto* data = static_cast<const Menu_t::ItemChangeEntry*>(e)->data) {
					r.obj = data->object;
					const char* n = data->GetDisplayName();
					r.name = n && *n ? n : FormUtils::GetDisplayName(data->object);
					if (*kind == Kind::Learn) {
						if (const auto* ench = data->GetEnchantment()) r.teaches = FormUtils::GetDisplayName(ench->data.baseEnchantment ? ench->data.baseEnchantment : ench);
					}
					if (*kind == Kind::SoulGem) r.soul = Soul(data->GetSoulLevel());
					if (r.chosen && *kind == Kind::Item) s.weapon = data->object && data->object->IsWeapon();
				}
				if (r.name.empty()) {
					const char* n = e->GetName();
					r.name = n ? n : "";
				}
				s.rows.push_back(std::move(r));
			}
			if (s.hasItem && s.effects > 0) {
				for (const auto& fx : sm->createEffectFunctor.createdEffects) {
					if (auto line = EffectLine(fx); !line.empty() && s.resultEffects.size() < 8) s.resultEffects.push_back(std::move(line));
				}
				s.charge = sm->chargeAmount;
				s.cost = sm->enchantmentCost;
			}
			if (auto* preview = sm->craftItemPreview; preview && s.hasItem) {
				const char* n = preview->GetDisplayName();
				s.resultName = n ? n : "";
				s.resultValue = preview->GetValue();
			}
		});
		if (!ok) s.rows.clear();
		Judge(s);
		s.busy = Busy();
		s.message = message_;
		auto copy = std::make_shared<const EnchantSnapshot>(std::move(s));
		std::scoped_lock lk(mtx_);
		shown_ = std::move(copy);
	}

	// What came of the last "Enchant" / "Learn": the game asks in a box of its own first, so it may take a while.
	void EnchantModel::Judge(const EnchantSnapshot& a_s)
	{
		if (pending_ == Pending::None) return;
		if (UI::OverlayRenderer::GameMessageBoxUp()) {
			asked_ = true;
			pendingAt_ = ::GetTickCount64();
			return;
		}
		const auto since = ::GetTickCount64() - pendingAt_;
		if (since < 400) return;
		if (pending_ == Pending::Enchant) {
			if (!a_s.hasItem) {  // the game lets everything go once it is done
				message_ = std::format("{}: {}", UI::Tr("Enchanted", "Зачаровано"), pendingName_);
				API::EmitUiEvent(EleriumAPI::UiEventType::ItemCrafted, pendingObj_ ? pendingObj_->GetFormID() : 0, -1, 1);
			} else if (since < 1500 && !asked_) {
				return;
			} else {
				message_ = asked_ ? UI::Tr("Not enchanted.", "Не зачаровано.") : UI::Tr("The game did not enchant it (something is missing).", "Игра не зачаровала вещь (чего-то не хватает).");
			}
		} else {
			if (CountOf(pendingObj_) < pendingCount_) {
				message_ = CraftConfirm::TakeText();  // the game's own words, when its box was not shown
				if (message_.empty()) message_ = std::format("{}: {}", UI::Tr("Enchantment learnt from", "Чары изучены, вещь уничтожена"), pendingName_);
			} else if (since < 1500 && !asked_) {
				return;
			} else {
				message_ = asked_ ? UI::Tr("Not destroyed.", "Вещь не тронута.") : UI::Tr("The game did not take it (is the enchantment known already?).", "Игра не приняла вещь (чары уже известны?).");
			}
		}
		logger::info("[Enchant] result: {}", message_);
		pending_ = Pending::None;
		agreed_ = false;
	}

	// the vanilla menu shows what is chosen in 3D: taken out again, our page has its own pictures
	void EnchantModel::After()
	{
		if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		Refresh(true);
	}

	bool EnchantModel::TakeAgreed(bool a_learn)
	{
		return std::exchange(agreed_, false) && StillAt(a_learn);
	}

	bool EnchantModel::Learning() const { return Active() && pending_ == Pending::Learn; }

	bool EnchantModel::StillAt(bool a_learn) const
	{
		if (!Active() || pending_ != (a_learn ? Pending::Learn : Pending::Enchant)) return false;
		auto* sm = Menu();
		if (!sm) return false;
		if (!a_learn) return sm->selected.item.get() && sm->selected.item->data && sm->selected.item->data->object == pendingObj_;
		// what the game destroys is the row under its cursor
		if (pendingIndex_ < 0 || sm->highlightIndex != static_cast<std::uint32_t>(pendingIndex_) || sm->highlightIndex >= sm->listEntries.size()) return false;
		auto*      e = sm->listEntries[sm->highlightIndex].get();
		const auto kind = e ? KindOf(*e) : std::nullopt;
		if (kind != Kind::Learn) return false;
		const auto* data = static_cast<const Menu_t::ItemChangeEntry*>(e)->data;
		return data && pendingObj_ && data->object == pendingObj_;
	}

	void EnchantModel::RequestChoose(int a_index, bool a_agreed, std::string a_name)
	{
		Core::QueueMainTask([this, a_index, a_agreed, agreedTo = std::move(a_name)]() {
			auto* sm = Menu();
			if (!Active() || Busy() || !sm || a_index < 0 || static_cast<std::uint32_t>(a_index) >= sm->listEntries.size()) return;
			auto*      e = sm->listEntries[static_cast<std::uint32_t>(a_index)].get();
			const auto kind = e ? KindOf(*e) : std::nullopt;
			if (!kind || (*kind == Kind::Learn && !e->enabled)) return;
			if (*kind == Kind::Learn) {
				auto*       data = static_cast<const Menu_t::ItemChangeEntry*>(e)->data;
				const char* n = data && data->object ? data->GetDisplayName() : nullptr;
				if (a_agreed && agreedTo != (n ? n : "")) {
					logger::warn("[Enchant] agreed to '{}', but '{}' is there now: nothing done.", agreedTo, n ? n : "");
					return;
				}
				agreed_ = a_agreed;
				pendingIndex_ = a_index;
				pending_ = Pending::Learn;
				pendingAt_ = ::GetTickCount64();
				asked_ = false;
				pendingObj_ = data ? data->object : nullptr;
				pendingCount_ = CountOf(pendingObj_);
				pendingName_ = n ? n : "";
				message_.clear();
			}
			// as the movie does it: the category, the row under the cursor, the choice
			Call("SetSelectedCategory", { RE::GFxValue(static_cast<double>(CategoryOf(*kind))) });
			Call("SetSelectedItem", { RE::GFxValue(static_cast<double>(a_index)) });
			const bool chose = Call("ChooseItem", { RE::GFxValue(static_cast<double>(a_index)) });
			// a chosen effect with a strength opens the movie's slider, and the menu waits for it: the strength is
			// set on our page, so it is closed at once with the value it has
			if (sm->sliderShown) Call("SliderClose", { RE::GFxValue(true) });
			logger::info("[Enchant] choose #{} (kind {}): {}.", a_index, static_cast<int>(*kind), chose);
			After();
		});
	}

	void EnchantModel::RequestMagnitude(int a_index, float a_v)
	{
		Core::QueueMainTask([this, a_index, a_v]() {
			auto* sm = Menu();
			if (!Active() || Busy() || !sm || a_index < 0 || static_cast<std::uint32_t>(a_index) >= sm->listEntries.size()) return;
			auto* e = sm->listEntries[static_cast<std::uint32_t>(a_index)].get();
			if (!e || KindOf(*e) != Kind::Effect || !e->selected) return;
			const float most = static_cast<const Menu_t::EnchantmentEntry*>(e)->maxMagnitude;
			if (!(most > 1.0f)) return;
			// the menu's slider as it would stand on this effect; it refuses what the soul cannot pay for itself
			sm->sliderEnchantmentIndex = a_index;
			Call("CalculateCharge", { RE::GFxValue(static_cast<double>(std::clamp(a_v, 1.0f, most))) });
			Call("SliderClose", { RE::GFxValue(true) });
			After();
		});
	}

	void EnchantModel::RequestName(std::string a_name)
	{
		Core::QueueMainTask([this, name = FormUtils::TruncateUtf8(FormUtils::Trim(a_name), 120, "")]() {
			auto* sm = Menu();
			if (!Active() || Busy() || !sm || !sm->craftItemPreview || name.empty()) return;
			sm->RenameItem(name.c_str());
			After();
		});
	}

	void EnchantModel::RequestEnchant(bool a_agreed)
	{
		Core::QueueMainTask([this, a_agreed]() {
			const auto s = Snapshot();
			auto*      sm = Menu();
			if (!Active() || Busy() || !sm || !s->Ready()) return;
			agreed_ = a_agreed;
			pending_ = Pending::Enchant;
			pendingAt_ = ::GetTickCount64();
			asked_ = false;
			pendingName_ = s->resultName;
			pendingObj_ = sm->selected.item.get() && sm->selected.item->data ? sm->selected.item->data->object : nullptr;
			message_.clear();
			const bool pressed = Call("CraftButtonPress", {});
			logger::info("[Enchant] enchant '{}': CraftButtonPress {}.", pendingName_, pressed);
			Refresh(true);
		});
	}
}
