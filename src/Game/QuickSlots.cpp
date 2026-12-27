#include "Game/QuickSlots.h"
#include "HUD/ItemCapture.h"
#include "API/EleriumApiServer.h"
#include "Core/MainTask.h"
#include <RE/S/SendHUDMessage.h>
#include "Game/MagicModel.h"
#include "Game/InventoryModel.h"
#include "Core/Config.h"
#include "UI/Localization.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game
{
	namespace
	{
		bool IsMagic(const RE::TESForm* a_f)
		{
			if (!a_f) return false;
			if (a_f->Is(RE::FormType::Shout)) return true;
			const auto* sp = a_f->As<RE::SpellItem>();
			if (!sp) return false;
			using ST = RE::MagicSystem::SpellType;
			const auto t = sp->GetSpellType();
			return t == ST::kSpell || t == ST::kPower || t == ST::kLesserPower || t == ST::kVoicePower;
		}

		bool IsGear(const RE::TESForm* a_f)
		{
			return a_f && a_f->Is(RE::FormType::Weapon, RE::FormType::Armor, RE::FormType::Ammo, RE::FormType::Light);
		}

		bool IsWorn(RE::PlayerCharacter* a_p, RE::TESForm* a_f)
		{
			if (!a_p || !a_f) return false;
			if (a_f->Is(RE::FormType::Weapon, RE::FormType::Light)) return a_p->GetEquippedObject(false) == a_f || a_p->GetEquippedObject(true) == a_f;
			if (auto* ammo = a_f->As<RE::TESAmmo>()) return a_p->GetCurrentAmmo() == ammo;
			if (auto* armo = a_f->As<RE::TESObjectARMO>()) {
				if (armo->IsShield()) return a_p->GetEquippedObject(true) == a_f;
				return a_p->GetWornArmor(armo->GetFormID()) == armo;
			}
			return false;
		}
	}

	QuickSlots* QuickSlots::GetSingleton()
	{
		static QuickSlots instance;
		return &instance;
	}

	bool QuickSlots::IsStack(const RE::TESForm* a_form)
	{
		return a_form && a_form->Is(RE::FormType::AlchemyItem, RE::FormType::Ingredient, RE::FormType::Scroll);
	}

	bool QuickSlots::Holds(RE::FormID a_id) const
	{
		if (!a_id) return false;
		{
			std::scoped_lock lk(lock_);
			if (std::ranges::find(slots_, a_id) == slots_.end()) return false;  // the cheap test first: most items aren't on a slot
		}
		return IsStack(RE::TESForm::LookupByID(a_id)) && Core::ConfigManager::GetSingleton()->Get().quickSlotsHoldItems;
	}

	RE::FormID QuickSlots::Slot(int a_i) const
	{
		if (a_i < 0 || a_i >= kCount) return 0;
		std::scoped_lock lk(lock_);
		return slots_[static_cast<std::size_t>(a_i)];
	}

	bool QuickSlots::Accepts(const RE::TESForm* a_form) const
	{
		if (!a_form) return false;
		if (IsMagic(a_form) || IsGear(a_form)) return true;
		return a_form->Is(RE::FormType::AlchemyItem, RE::FormType::Ingredient, RE::FormType::Scroll);
	}

	void QuickSlots::Set(int a_i, RE::FormID a_id)
	{
		if (a_i < 0 || a_i >= kCount) return;
		{
			std::scoped_lock lk(lock_);
			if (a_id != 0) {
				for (auto& s : slots_) {
					if (s == a_id) s = 0;  // one slot per thing: it moves
				}
			}
			slots_[static_cast<std::size_t>(a_i)] = a_id;
			lastCount_[static_cast<std::size_t>(a_i)] = 0;
		}
		lastRefresh_ = 0;
		RequestRefresh();
		InventoryModel::GetSingleton()->MarkDirty();  // a held stack leaves / comes back to the bag
	}

	void QuickSlots::Swap(int a_a, int a_b)
	{
		if (a_a < 0 || a_b < 0 || a_a >= kCount || a_b >= kCount || a_a == a_b) return;
		{
			std::scoped_lock lk(lock_);
			std::swap(slots_[static_cast<std::size_t>(a_a)], slots_[static_cast<std::size_t>(a_b)]);
			std::swap(views_[static_cast<std::size_t>(a_a)], views_[static_cast<std::size_t>(a_b)]);
			std::swap(lastCount_[static_cast<std::size_t>(a_a)], lastCount_[static_cast<std::size_t>(a_b)]);
		}
		RequestRefresh();
	}

	std::array<QuickView, QuickSlots::kCount> QuickSlots::Views() const
	{
		std::scoped_lock lk(lock_);
		return views_;
	}

	void QuickSlots::RequestRefresh()
	{
		const std::uint64_t now = ::GetTickCount64();
		std::uint64_t       last = lastRefresh_.load(std::memory_order_relaxed);
		if (now - last < 250) return;
		if (!lastRefresh_.compare_exchange_strong(last, now)) return;
		Core::QueueMainTask([]() { QuickSlots::GetSingleton()->Update(); });
	}

	void QuickSlots::Update()
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		if (!p) return;
		std::array<RE::FormID, kCount> ids;
		{
			std::scoped_lock lk(lock_);
			ids = slots_;
		}
		std::unordered_set<RE::FormID> items;
		for (const auto id : ids) {
			if (id) items.insert(id);
		}
		const auto counts = items.empty() ? std::map<RE::TESBoundObject*, std::int32_t>{}
		                                  : p->GetInventoryCounts([&](RE::TESBoundObject& a_o) { return items.contains(a_o.GetFormID()); });
		const auto& rt = p->GetActorRuntimeData();

		const bool icons = Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast();
		std::array<QuickView, kCount> out{};
		for (int i = 0; i < kCount; ++i) {
			const RE::FormID id = ids[static_cast<std::size_t>(i)];
			auto&            v = out[static_cast<std::size_t>(i)];
			v.id = id;
			if (!id) continue;
			auto* f = RE::TESForm::LookupByID(id);
			if (!f) {
				v.missing = true;
				continue;
			}
			v.name = FormUtils::GetDisplayName(f);
			v.icon = HUD::ClassifyFormIcon(f);
			if (IsMagic(f)) {
				v.magic = true;
				if (auto* sp = f->As<RE::SpellItem>()) {
					v.art = sp->menuDispObject;
					v.equipped = rt.selectedSpells[RE::Actor::SlotTypes::kLeftHand] == sp || rt.selectedSpells[RE::Actor::SlotTypes::kRightHand] == sp || rt.selectedPower == sp;
					if (sp->GetSpellType() == RE::MagicSystem::SpellType::kSpell) v.cost = sp->CalculateMagickaCost(p);
				} else if (auto* sh = f->As<RE::TESShout>()) {
					v.art = sh->menuDispObject;
					v.equipped = rt.selectedPower == sh;
				}
				if (icons) v.sprite = HUD::ItemCapture::GetSingleton()->Want(v.art);
				continue;
			}
			auto* bound = f->As<RE::TESBoundObject>();
			v.art = bound;
			if (icons) v.sprite = HUD::ItemCapture::GetSingleton()->Want(bound);
			v.count = 0;
			for (const auto& [obj, n] : counts) {
				if (obj == bound) v.count = std::max(0, n);
			}
			v.missing = v.count <= 0;
			v.equipped = IsGear(f) && IsWorn(p, f);
		}
		// a held stack that has just run out (the last potion drunk) leaves its slot
		const bool hold = Core::ConfigManager::GetSingleton()->Get().quickSlotsHoldItems;
		bool       cleared = false;
		std::scoped_lock lk(lock_);
		for (int i = 0; i < kCount; ++i) {
			auto&       v = out[static_cast<std::size_t>(i)];
			auto&       last = lastCount_[static_cast<std::size_t>(i)];
			const auto* f = v.id ? RE::TESForm::LookupByID(v.id) : nullptr;
			if (hold && f && IsStack(f) && last > 0 && v.count == 0 && slots_[static_cast<std::size_t>(i)] == v.id) {
				slots_[static_cast<std::size_t>(i)] = 0;
				v = QuickView{};
				cleared = true;
			}
			last = v.count;
		}
		views_ = std::move(out);
		if (cleared) InventoryModel::GetSingleton()->MarkDirty();
	}

	void QuickSlots::RequestUse(int a_i)
	{
		Core::QueueMainTask([a_i]() { QuickSlots::GetSingleton()->DoUse(a_i); });
	}

	void QuickSlots::DoUse(int a_i)
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		auto* aem = RE::ActorEquipManager::GetSingleton();
		const RE::FormID id = Slot(a_i);
		auto* f = id ? RE::TESForm::LookupByID(id) : nullptr;
		if (!p || !aem || !f || p->IsDead()) return;
		API::EmitUiEvent(EleriumAPI::UiEventType::QuickSlotUsed, id, a_i);
		if (IsMagic(f)) {
			// a spell taken away since it was put on the slot (a quest, a mod, the console) is not cast
			if (auto* sp = f->As<RE::SpellItem>(); sp && !p->HasSpell(sp)) {
				RE::PlaySound("UIMenuCancel");
				return;
			}
			// a spell goes to the right hand (as a double click in the magic list), a power / shout to the voice
			MagicModel::GetSingleton()->RequestEquip(id, 1);
		} else if (auto* obj = f->As<RE::TESBoundObject>()) {
			std::int32_t have = 0;
			for (const auto& [o, n] : p->GetInventoryCounts([obj](RE::TESBoundObject& a_o) { return &a_o == obj; })) have += n;
			if (have <= 0) {
				RE::PlaySound("UIMenuCancel");
				RE::SendHUDMessage::ShowHUDMessage(std::format("{}: {}", FormUtils::GetDisplayName(f), UI::Tr("none left", "больше нет")).c_str());
				return;
			}
			if (IsGear(f) && IsWorn(p, f)) {
				aem->UnequipObject(p, obj);
			} else {
				// potions and food are drunk / eaten, scrolls and gear go into the hands or on
				aem->EquipObject(p, obj, nullptr, f->Is(RE::FormType::Ammo) ? have : 1);
			}
		}
		lastRefresh_ = 0;
		RequestRefresh();
	}

	void QuickSlots::Save(SKSE::SerializationInterface* a_intfc)
	{
		std::scoped_lock lk(lock_);
		if (!a_intfc->OpenRecord(kRecord, kVersion)) return;
		const std::uint32_t n = kCount;
		a_intfc->WriteRecordData(n);
		for (const auto id : slots_) a_intfc->WriteRecordData(id);
	}

	void QuickSlots::Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version)
	{
		if (a_version == 0 || a_version > kVersion) {
			logger::warn("[QuickSlots] record v{} is not readable by this build (v{}); slots left empty.", a_version, kVersion);
			return;
		}
		std::uint32_t n = 0;
		if (a_intfc->ReadRecordData(n) != sizeof(n)) return;
		std::scoped_lock lk(lock_);
		slots_.fill(0);
		int kept = 0, lost = 0;
		for (std::uint32_t i = 0; i < n; ++i) {
			RE::FormID id = 0;
			if (a_intfc->ReadRecordData(id) != sizeof(id)) break;
			if (i >= static_cast<std::uint32_t>(kCount) || id == 0) continue;
			RE::FormID now = 0;
			if (a_intfc->ResolveFormID(id, now)) {
				slots_[i] = now;
				++kept;
			} else {
				++lost;
			}
		}
		views_ = {};
		lastRefresh_ = 0;
		logger::info("[QuickSlots] loaded {} slot(s) ({} from removed plugins dropped).", kept, lost);
	}

	void QuickSlots::Revert()
	{
		std::scoped_lock lk(lock_);
		slots_.fill(0);
		views_ = {};
		lastCount_ = {};
	}
}
