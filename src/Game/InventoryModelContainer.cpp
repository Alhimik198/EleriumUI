#include "Game/InventoryModel.h"
#include "InventoryModelInternal.h"
#include "Core/MainTask.h"
#include "Game/PlayerPreview.h"
#include "Game/Loadouts.h"
#include "Game/QuickSlots.h"
#include "Game/Barter.h"
#include <RE/S/SendHUDMessage.h>
#include "UI/Localization.h"
#include "UI/InventoryMenu.h"
#include "Utils/FormUtils.h"

// The model's other half: the container being looted, trading, gifts and pickpocketing
// (split from InventoryModel.cpp, which keeps the player's own bag).

namespace Elerium::Game
{
	using namespace detail;

	// ------------------------------------------------------------------ container being looted

	bool InventoryModel::IsLootable(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted() || !a_ref->Is3DLoaded()) return false;
		if (a_ref->IsActivationBlocked()) return false;  // scripted (quest chests, displays): the game's own activation
		if (auto* actor = a_ref->As<RE::Actor>(); actor) {
			return actor->IsDead() && !actor->IsPlayerRef() && !actor->IsSummoned();
		}
		auto* base = a_ref->GetBaseObject();
		if (!base || base->GetFormType() != RE::FormType::Container) return false;
		return !a_ref->IsLocked();
	}

	bool InventoryModel::IsOpenableContainer(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || a_ref->IsDeleted() || a_ref->IsPlayerRef()) return false;
		if (a_ref->As<RE::Actor>()) return true;
		return a_ref->GetContainer() != nullptr;
	}

	void InventoryModel::SetContainer(RE::TESObjectREFR* a_ref)
	{
		ContainerSnapshot cont_ = contPub_.Get();
		const RE::FormID id = a_ref ? a_ref->GetFormID() : 0;
		if (id == cont_.refId && id != 0) return;
		const auto rev = cont_.revision;
		const bool wasBarter = cont_.barter;
		cont_ = {};
		cont_.revision = rev + 1;
		barterMods_[0].clear();
		barterMods_[1].clear();
		if (wasBarter) MarkDirty();  // the bag's prices go
		cont_.refId = id;
		if (a_ref) cont_.ref = a_ref->GetHandle();
		contRefId_.store(id, std::memory_order_release);
		contDirty_.store(id != 0, std::memory_order_release);
		contPub_.Set(std::move(cont_));
	}

	const ContainerSnapshot& InventoryModel::RefreshContainer(bool a_force)
	{
		ContainerSnapshot cont_ = contPub_.Get();
		if (cont_.refId == 0) return contPub_.Get();
		if (!a_force && !contDirty_.exchange(false, std::memory_order_acq_rel)) return contPub_.Get();
		contDirty_.store(false, std::memory_order_release);
		auto  refPtr = cont_.ref.get();
		auto* ref = refPtr.get();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!ref || !player) {
			SetContainer(nullptr);
			return contPub_.Get();
		}
		cont_.items.clear();
		const char* nm = ref->GetDisplayFullName();
		cont_.name = (nm && *nm) ? nm : FormUtils::GetDisplayName(ref->GetBaseObject());
		cont_.corpse = !cont_.barter && !cont_.pickpocket && !cont_.follower && cont_.gift == 0 && ref->As<RE::Actor>() != nullptr;
		if (cont_.follower) {
			if (auto* mate = ref->As<RE::Actor>()) {
				cont_.carry = ref->GetWeightInContainer();
				cont_.carryMax = mate->AsActorValueOwner()->GetActorValue(RE::ActorValue::kCarryWeight);
			}
		}
		cont_.owned = !cont_.barter && !cont_.corpse && !cont_.pickpocket && !cont_.follower && cont_.gift == 0 && ref->GetOwner() && !ref->IsAnOwner(player, true, false);
		cont_.giftValue = giftValue_.load(std::memory_order_acquire);
		const bool perfectTouch = cont_.pickpocket && HasPerkId(player, 0x00058205);  // Perfect Touch: worn gear too
		if (cont_.barter) {
			cont_.merchantGold = 0;
			auto mPtr = cont_.merchant.get();
			if (auto* m = mPtr ? mPtr->As<RE::Actor>() : nullptr) {
				const char* mn = m->GetDisplayFullName();
				cont_.name = (mn && *mn) ? mn : cont_.name;
			}
		}
		auto inv = ref->GetInventory();
		cont_.items.reserve(inv.size());
		for (auto& [obj, data] : inv) {
			if (!obj || data.first <= 0) continue;
			if (cont_.barter && obj->GetFormID() == kGoldId) {
				cont_.merchantGold += data.first;  // the till
				continue;
			}
			if (obj->GetFormID() != kGoldId && !obj->GetPlayable()) continue;
			const char* on = obj->GetName();
			if (!on || !*on) continue;
			for (const auto& g : SplitEntry(data.second.get(), data.first)) {
				if (cont_.pickpocket) {
					// a mark's pockets: not quest items, not what they wear (unless the perk says so)
					const std::int32_t avail = perfectTouch ? g.count : g.count - g.wornCount;
					if (avail <= 0) continue;
					InvItem item;
					BuildItem(obj, avail, data.second.get(), item, false, &g);
					if (item.quest) continue;
					item.count = avail;
					item.stolen = true;
					item.pickChance = PickChance(player, ref->As<RE::Actor>(), obj, 1, data.second.get());
					cont_.items.push_back(std::move(item));
					continue;
				}
				InvItem item;
				BuildItem(obj, g.count, data.second.get(), item, false, &g);
				if (cont_.gift == 1) {
					// giving: the pane shows only what was given here (it can be taken back)
					const auto it = giftGiven_.find(item.key);
					if (it == giftGiven_.end() || it->second <= 0) continue;
					item.count = std::min(item.count, it->second);
					item.stolen = false;
					cont_.items.push_back(std::move(item));
					continue;
				}
				if (cont_.gift == 2) {
					// taking a gift: only what the script offers, not what the giver wears
					item.count -= g.wornCount;
					item.worn = item.wornLeft = false;
					item.wornCount = 0;
					if (item.count <= 0 || item.quest || !GiftAllows(item)) continue;
					item.stolen = false;
					cont_.items.push_back(std::move(item));
					continue;
				}
				// Taking from an owned container is stealing, unless the piece is the player's own.
				// From a corpse it is not (only a piece that has an owner of its own is).
				if (cont_.barter) item.stolen = false;  // bought, not taken
				else if (cont_.owned) item.stolen = !item.ownedByPlayer;
				else if (cont_.corpse) item.stolen = item.stolen && item.hasOwner;
				cont_.items.push_back(std::move(item));
			}
		}
		if (cont_.barter) {
			// What the merchant carries and deals in is for sale too (unique wares without a chest
			// of their own) - not what they wear, nor quest items.
			auto  mPtr = cont_.merchant.get();
			auto* m = mPtr ? mPtr->As<RE::Actor>() : nullptr;
			auto* fac = m ? m->GetVendorFaction() : nullptr;
			if (m && m != ref && fac) {
				for (auto& [obj, data] : m->GetInventory()) {
					if (!obj || data.first <= 0 || obj->GetFormID() == kGoldId || !obj->GetPlayable()) continue;
					const char* on = obj->GetName();
					if (!on || !*on || !Barter::Deals(fac, obj)) continue;
					for (const auto& g : SplitEntry(data.second.get(), data.first)) {
						const std::int32_t avail = g.count - g.wornCount;
						if (avail <= 0) continue;
						InvItem item;
						BuildItem(obj, avail, data.second.get(), item, false, &g);
						if (item.quest) continue;
						item.count = avail;
						item.worn = item.wornLeft = false;
						item.wornCount = 0;
						item.stolen = false;
						auto same = std::ranges::find(cont_.items, item.key, &InvItem::key);
						if (same != cont_.items.end()) same->count += avail;
						else cont_.items.push_back(std::move(item));
					}
				}
			}
			FillBarterPrices(cont_.items, true);
		}
		// a corpse's weapon or shield knocked out of its hands lies in the world beside it
		if (cont_.corpse) {
			if (auto* dropped = ref->extraList.GetByType<RE::ExtraDroppedItemList>()) {
				for (const auto& h : dropped->droppedItemList) {
					auto  dropPtr = h.get();
					auto* d = dropPtr.get();
					auto* base = d ? d->GetBaseObject() : nullptr;
					if (!d || d->IsDisabled() || d->IsDeleted() || !base || !base->GetPlayable()) continue;
					auto* bound = base->As<RE::TESBoundObject>();
					if (!bound || !bound->GetName() || !*bound->GetName()) continue;
					InvItem item;
					BuildItem(bound, std::max<std::int32_t>(1, d->extraList.GetCount()), nullptr, item, false);
					item.worldRef = d->GetHandle();
					item.sig = 0xD0000000u | (d->GetFormID() & 0x0FFFFFFFu);  // its own cell
					item.key = MakeItemKey(item.formId, item.sig);
					item.stolen = false;
					cont_.items.push_back(std::move(item));
				}
			}
		}
		// gold first, then quest items, then the most valuable stacks
		std::ranges::stable_sort(cont_.items, [](const InvItem& a, const InvItem& b) {
			if ((a.formId == kGoldId) != (b.formId == kGoldId)) return a.formId == kGoldId;
			if (a.quest != b.quest) return a.quest;
			return a.value * a.count > b.value * b.count;
		});
		++cont_.revision;
		contPub_.Set(std::move(cont_));
		return contPub_.Get();
	}

	namespace
	{
		struct ContainerEntry
		{
			RE::TESBoundObject* obj{ nullptr };
			std::int32_t        count{ 0 };
			RE::ExtraDataList*  extra{ nullptr };
			std::int32_t        value{ 0 };
			std::vector<RE::ExtraDataList*> lists;  // every list of the entry
			std::int32_t        plain{ 0 };         // units without a list
			std::shared_ptr<RE::InventoryEntryData> entry;  // the game's entry (for its own choice of list)
		};

		std::vector<ContainerEntry> CollectEntries(RE::TESObjectREFR* a_ref, RE::FormID a_only);

		// The vanilla container menu's own choice of the extra list to move (QuickLoot IE does the same).
		RE::ExtraDataList* ListForRemoval(RE::InventoryEntryData* a_entry, std::int32_t a_count)
		{
			using func_t = RE::ExtraDataList* (*)(RE::InventoryEntryData*, std::int32_t, bool);
			static REL::Relocation<func_t> func{ RELOCATION_ID(50948, 51825) };
			return a_entry ? func(a_entry, a_count, true) : nullptr;
		}

		// Move units out of a container to the player as the vanilla container menu does: the "added to
		// your inventory" event (how: from a body, a container, stolen, bought), the move itself as a store
		// (not a plain remove), then the item's own after-removal handling. Without these the game did not
		// keep, in the save, that a dead NPC's worn outfit piece had been taken: on load it was given back
		// to the body while the player kept the taken one (a copy).
		void MoveOut(RE::PlayerCharacter* a_player, RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_obj, RE::ExtraDataList* a_xl, std::int32_t a_n, bool a_steal,
			RE::AQUIRE_TYPE a_how)
		{
			if (!a_player || !a_ref || !a_obj || a_n <= 0) return;
			auto* actor = a_ref->As<RE::Actor>();
			if (a_how == RE::AQUIRE_TYPE::kNone) {
				a_how = a_steal ? RE::AQUIRE_TYPE::kSteal : (actor && actor->IsDead() ? RE::AQUIRE_TYPE::kDeadBody : RE::AQUIRE_TYPE::kContainer);
			}
			a_player->AddPlayerAddItemEvent(a_obj, a_ref->GetOwner(), a_ref, a_how);
			a_ref->RemoveItem(a_obj, a_n, a_steal ? RE::ITEM_REMOVE_REASON::kSteal : RE::ITEM_REMOVE_REASON::kStoreInContainer, a_xl, a_player);
			a_obj->HandleRemoveItemFromContainer(a_ref);
			if (actor && a_obj->IsAmmo()) actor->ClearExtraArrows();
			logger::info("[Loot] took {} x {:08X} from {:08X} ({}{}).", a_n, a_obj->GetFormID(), a_ref->GetFormID(), a_xl ? "a list" : "plain", actor && actor->IsDead() ? ", a body" : "");
		}

			// Move a_count of one copy (sig) of an entry to the player. A plain copy (sig 0) goes as the
			// vanilla menu moves it (its own choice of list); a particular copy (enchanted, tempered...)
			// by its own lists.
			std::int32_t TakeCopy(RE::PlayerCharacter* a_player, RE::TESObjectREFR* a_ref, const ContainerEntry& a_e, std::uint32_t a_sig, std::int32_t a_count, bool a_steal,
				bool a_skipWorn = false, bool a_alarm = true, RE::AQUIRE_TYPE a_how = RE::AQUIRE_TYPE::kNone)
			{
				std::int32_t moved = 0;
				if (a_sig == 0 && !a_skipWorn) {
					// how many plain units there are: those without a list and those whose list is a plain one
					std::int32_t avail = a_e.plain;
					for (auto* xl : a_e.lists) {
						if (InstanceSig(xl) == 0) avail += std::max(1, xl->GetCount());
					}
					const std::int32_t n = std::min(a_count, avail);
					if (n > 0) {
						MoveOut(a_player, a_ref, a_e.obj, ListForRemoval(a_e.entry.get(), n), n, a_steal, a_how);
						moved = n;
					}
				} else {
					std::int32_t left = a_count;
					for (auto* xl : a_e.lists) {
						if (left <= 0) break;
						if (InstanceSig(xl) != a_sig) continue;
						if (a_skipWorn && (xl->HasType<RE::ExtraWorn>() || xl->HasType<RE::ExtraWornLeft>())) continue;  // a merchant's own clothes
						const std::int32_t n = std::min(left, std::max(1, xl->GetCount()));
						MoveOut(a_player, a_ref, a_e.obj, xl, n, a_steal, a_how);
						left -= n;
						moved += n;
					}
					if (a_sig == 0 && left > 0) {
						const std::int32_t n = std::min(left, a_e.plain);
						if (n > 0) {
							MoveOut(a_player, a_ref, a_e.obj, nullptr, n, a_steal, a_how);
							moved += n;
						}
					}
				}
				if (a_steal && a_alarm && moved > 0) a_player->StealAlarm(a_ref, a_e.obj, moved, a_e.value * moved, a_ref->GetOwner(), true);
				return moved;
			}

			void TakeAll(RE::PlayerCharacter* a_player, RE::TESObjectREFR* a_ref, const ContainerEntry& a_e, bool a_owned)
			{
				if (!a_owned) {
					// all of it as the vanilla menu takes a stack
					MoveOut(a_player, a_ref, a_e.obj, ListForRemoval(a_e.entry.get(), a_e.count), a_e.count, false, RE::AQUIRE_TYPE::kNone);
					return;
				}
				// in an owned container only what is not the player's own is stolen
				for (auto* xl : a_e.lists) {
					const auto* owner = xl->GetOwner();
					const bool  mine = owner && (owner == a_player || owner == a_player->GetActorBase());
					const bool  steal = !mine;
					MoveOut(a_player, a_ref, a_e.obj, xl, std::max(1, xl->GetCount()), steal, RE::AQUIRE_TYPE::kNone);
					if (steal) a_player->StealAlarm(a_ref, a_e.obj, 1, a_e.value, a_ref->GetOwner(), true);
				}
				if (a_e.plain > 0) {
					MoveOut(a_player, a_ref, a_e.obj, nullptr, a_e.plain, true, RE::AQUIRE_TYPE::kNone);
					a_player->StealAlarm(a_ref, a_e.obj, a_e.plain, a_e.value * a_e.plain, a_ref->GetOwner(), true);
				}
			}

		std::vector<ContainerEntry> CollectEntries(RE::TESObjectREFR* a_ref, RE::FormID a_only)
		{
			std::vector<ContainerEntry> out;
			auto inv = a_ref->GetInventory([a_only](RE::TESBoundObject& a_o) { return a_only == 0 || a_o.GetFormID() == a_only; });
			for (auto& [obj, data] : inv) {
				if (!obj || data.first <= 0) continue;
				if (obj->GetFormID() != kGoldId && !obj->GetPlayable()) continue;
				const char* nm = obj->GetName();
				if (!nm || !*nm) continue;
				ContainerEntry e{ obj, data.first, nullptr, obj->GetGoldValue() };
				e.plain = data.first;
				if (auto* entry = data.second.get(); entry) {
					e.value = entry->GetValue();
					if (entry->extraLists) {
						for (auto* xl : *entry->extraLists) {
							if (!xl) continue;
							e.lists.push_back(xl);
							e.plain -= std::max(1, xl->GetCount());
						}
					}
					e.plain = std::max(0, e.plain);
					if (!e.lists.empty()) e.extra = e.lists.front();
				}
				e.entry = std::shared_ptr<RE::InventoryEntryData>(std::move(data.second));
				out.push_back(std::move(e));
			}
			return out;
		}
	}

	// ------------------------------------------------------------------ trading

	namespace
	{
		std::int32_t GoldOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) return 0;
			std::int32_t n = 0;
			for (auto& [obj, data] : a_ref->GetInventory([](RE::TESBoundObject& a_o) { return a_o.GetFormID() == kGoldId; })) n += data.first;
			return n;
		}

		RE::TESBoundObject* GoldForm() { return RE::TESForm::LookupByID<RE::TESBoundObject>(kGoldId); }

		void Notify(const char* a_msg)
		{
			if (a_msg) RE::SendHUDMessage::ShowHUDMessage(a_msg);
			RE::PlaySound("UIMenuCancel");
		}
	}

	void InventoryModel::SetBarter(RE::Actor* a_merchant)
	{
		SetContainer(nullptr);
		if (!a_merchant) return;
		auto*              fac = a_merchant->GetVendorFaction();
		RE::TESObjectREFR* till = fac && fac->vendorData.merchantContainer ? fac->vendorData.merchantContainer : a_merchant;
		SetContainer(till);
		ContainerSnapshot cont_ = contPub_.Get();
		cont_.barter = true;
		cont_.merchant = a_merchant->GetHandle();
		cont_.takesStolen = Barter::TakesStolen(fac);
		cont_.takesClean = fac ? Barter::TakesClean(fac) : true;
		const char* mn = a_merchant->GetDisplayFullName();
		cont_.merchantName = mn ? mn : "";
		logger::info("[Barter] trading with {:08X} '{}': till {:08X}{}, vendor faction {:08X}, buys stolen {} / clean {}.", a_merchant->GetFormID(), cont_.merchantName,
			till->GetFormID(), till == a_merchant ? " (no vendor chest)" : "", fac ? fac->GetFormID() : 0, cont_.takesStolen, cont_.takesClean);
		contPub_.Set(std::move(cont_));
		MarkDirty();  // the bag gets its prices
	}

	void InventoryModel::FillBarterPrices(std::vector<InvItem>& a_items, bool a_buy)
	{
		const auto& cont_ = contPub_.Get();
		auto  mPtr = cont_.merchant.get();
		auto* m = mPtr ? mPtr->As<RE::Actor>() : nullptr;
		auto* fac = m ? m->GetVendorFaction() : nullptr;
		auto& cache = barterMods_[a_buy ? 1 : 0];
		for (auto& it : a_items) {
			auto f = cache.find(it.key);
			if (f == cache.end()) f = cache.emplace(it.key, Barter::PerkMod(m, it.obj, a_buy)).first;
			it.barterMod = f->second;
			it.price = Barter::Total(it.value, 1, it.barterMod, a_buy);
			if (!a_buy) {
				it.tradable = !it.quest && it.value > 0 && it.formId != kGoldId && Barter::Deals(fac, it.obj) &&
				              (it.stolen ? cont_.takesStolen : cont_.takesClean);
			}
		}
	}

	std::int32_t InventoryModel::BuyTotal(const InvItem& a_item, std::int32_t a_count) { return Barter::Total(a_item.value, a_count, a_item.barterMod, true); }
	std::int32_t InventoryModel::SellTotal(const InvItem& a_item, std::int32_t a_count) { return Barter::Total(a_item.value, a_count, a_item.barterMod, false); }

	const char* InventoryModel::BarterBlock(const InvItem& a_item, std::int32_t a_count, bool a_buy) const
	{
		const auto& cont_ = contPub_.Get();
		const auto& snap_ = snapPub_.Get();
		if (!cont_.barter) return nullptr;
		if (a_buy) {
			if (snap_.gold < BuyTotal(a_item, a_count)) return UI::Tr("You don't have enough gold.", "Не хватает золота.");
			return nullptr;
		}
		if (a_item.quest) return UI::Tr("Quest items can't be sold.", "Квестовые предметы не продаются.");
		if (!a_item.tradable) {
			if (a_item.stolen && !cont_.takesStolen) return UI::Tr("This merchant doesn't buy stolen goods.", "Этот торговец не берёт краденое.");
			return UI::Tr("This merchant doesn't deal in this.", "Этот торговец такое не покупает.");
		}
		if (cont_.merchantGold < SellTotal(a_item, a_count)) return UI::Tr("The merchant hasn't enough gold.", "У торговца не хватает золота.");
		return nullptr;
	}

	void InventoryModel::ExecuteDeal(std::vector<DealLine> a_buy, std::vector<DealLine> a_sell, std::int32_t a_goldFromPlayer, std::int32_t a_goldFromMerchant)
	{
		const auto& cont_ = contPub_.Get();
		if (!cont_.barter) return;
		const auto till = cont_.ref;
		const auto merchant = cont_.merchant;
		Core::QueueMainTask([till, merchant, buy = std::move(a_buy), sell = std::move(a_sell), a_goldFromPlayer, a_goldFromMerchant]() {
			auto  tPtr = till.get();
			auto  mPtr = merchant.get();
			auto* t = tPtr.get();
			auto* m = mPtr.get();
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* gold = GoldForm();
			if (!t || !player || !gold) return;
			// the gold is checked again now: things may have changed since the offer was made
			std::int32_t pay = std::max(0, a_goldFromPlayer);
			std::int32_t get = std::clamp(a_goldFromMerchant, 0, GoldOf(t));
			if (GoldOf(player) < pay) {
				Notify(UI::Tr("You don't have enough gold.", "Не хватает золота."));
				return;
			}
			float xpBase = 0.0f;
			std::int32_t sold = 0, bought = 0;
			// what did not change hands after all (gone since the offer was made): its gold does not either
			std::int64_t sellShort = 0, buyShort = 0;
			// what the player sells: into the till (kSelling clears the stolen mark and ownership, as vanilla)
			for (const auto& l : sell) {
				const auto live = FindLive(player, l.id, l.sig);
				if (!live.obj || live.count <= 0) {
					sellShort += l.price;  // gone altogether since the offer: none of its gold either
					continue;
				}
				const std::int32_t n = std::min(l.count, live.count);
				player->RemoveItem(live.obj, n, RE::ITEM_REMOVE_REASON::kSelling, live.freeExtra ? live.freeExtra : (l.sig != 0 ? live.extra : nullptr), t);
				xpBase += static_cast<float>(l.value * n);
				sold += n;
				if (n < l.count && l.count > 0) sellShort += static_cast<std::int64_t>(l.price) * (l.count - n) / l.count;
			}
			// what the player buys: from the chest, then what the merchant carries
			for (const auto& l : buy) {
				std::int32_t moved = 0;
				for (const auto& e : CollectEntries(t, l.id)) moved += TakeCopy(player, t, e, l.sig, l.count - moved, false, t->As<RE::Actor>() != nullptr, true, RE::AQUIRE_TYPE::kBuy);
				if (moved < l.count && m && m != t) {
					for (const auto& e : CollectEntries(m, l.id)) moved += TakeCopy(player, m, e, l.sig, l.count - moved, false, true, true, RE::AQUIRE_TYPE::kBuy);
				}
				xpBase += static_cast<float>(l.value * moved);
				bought += moved;
				if (moved < l.count && l.count > 0) buyShort += static_cast<std::int64_t>(l.price) * (l.count - moved) / l.count;
			}
			// the player is not charged for goods that did not come, nor paid for goods that did not go
			if (const std::int64_t net = buyShort - sellShort; net > 0) {
				const std::int64_t cut = std::min<std::int64_t>(net, pay);
				pay -= static_cast<std::int32_t>(cut);
				get = static_cast<std::int32_t>(std::min<std::int64_t>(get + (net - cut), GoldOf(t)));
			} else if (net < 0) {
				const std::int64_t cut = std::min<std::int64_t>(-net, get);
				get -= static_cast<std::int32_t>(cut);
				pay += static_cast<std::int32_t>(std::min<std::int64_t>(-net - cut, std::max(0, GoldOf(player) - pay)));
			}
			if (buyShort || sellShort) logger::info("[Barter] deal: part of it was gone (buy {}, sell {} gold short); the gold follows.", buyShort, sellShort);
			if (pay > 0) player->RemoveItem(gold, pay, RE::ITEM_REMOVE_REASON::kRemove, nullptr, t);
			if (get > 0) t->RemoveItem(gold, get, RE::ITEM_REMOVE_REASON::kRemove, nullptr, player);
			if (xpBase > 0.0f) player->AddSkillExperience(RE::ActorValue::kSpeech, Barter::SpeechXP(static_cast<std::int32_t>(xpBase)));
			RE::PlaySound(pay > 0 || get > 0 ? "ITMGoldUp" : "ITMGenericUp");
			logger::info("[Barter] deal: bought {}, sold {}, paid {}, got {} gold.", bought, sold, pay, get);
			auto* model = InventoryModel::GetSingleton();
			model->MarkDirty();
			model->MarkContainerDirty();
		});
	}

	void InventoryModel::TakeFromContainer(const InvItem& a_item, std::int32_t a_count)
	{
		const auto& cont_ = contPub_.Get();
		if (cont_.barter) {
			// buy: the chest first, then what the merchant carries; the gold goes into the till
			if (a_count <= 0) return;
			if (const char* why = BarterBlock(a_item, a_count, true)) {
				Notify(why);
				return;
			}
			const auto       till = cont_.ref;
			const auto       merchant = cont_.merchant;
			const RE::FormID id = a_item.formId;
			const auto       sig = a_item.sig;
			const auto       value = a_item.value;
			const float      mod = a_item.barterMod;
			Core::QueueMainTask([till, merchant, id, sig, value, mod, a_count]() {
				auto  tPtr = till.get();
				auto  mPtr = merchant.get();
				auto* t = tPtr.get();
				auto* m = mPtr.get();
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* gold = GoldForm();
				if (!t || !player || !gold) return;
				if (GoldOf(player) < Barter::Total(value, a_count, mod, true)) {
					Notify(UI::Tr("You don't have enough gold.", "Не хватает золота."));
					return;
				}
				std::int32_t moved = 0;
				for (const auto& e : CollectEntries(t, id)) moved += TakeCopy(player, t, e, sig, a_count - moved, false, t->As<RE::Actor>() != nullptr, true, RE::AQUIRE_TYPE::kBuy);
				if (moved < a_count && m && m != t) {
					for (const auto& e : CollectEntries(m, id)) moved += TakeCopy(player, m, e, sig, a_count - moved, false, true, true, RE::AQUIRE_TYPE::kBuy);
				}
				if (moved <= 0) return;
				const std::int32_t pay = Barter::Total(value, moved, mod, true);
				player->RemoveItem(gold, pay, RE::ITEM_REMOVE_REASON::kRemove, nullptr, t);
				player->AddSkillExperience(RE::ActorValue::kSpeech, Barter::SpeechXP(value * moved));
				RE::PlaySound("ITMGoldDown");
				logger::info("[Barter] bought {} x {:08X} for {} gold.", moved, id, pay);
				auto* model = InventoryModel::GetSingleton();
				model->MarkDirty();
				model->MarkContainerDirty();
			});
			return;
		}
		if (cont_.pickpocket) {
			PickpocketTake(a_item, a_count);
			return;
		}
		if (cont_.gift != 0) {
			// giving: taking back what was given here; taking a gift: what the script offers
			if (a_count <= 0) return;
			const bool giving = cont_.gift == 1;
			if (!giving && !GiftAllows(a_item)) {
				Notify(UI::Tr("That is not part of the gift.", "Это не часть подарка."));
				return;
			}
			const auto       handle = cont_.ref;
			const RE::FormID id = a_item.formId;
			const auto       sig = a_item.sig;
			const auto       key = a_item.key;
			const auto       value = a_item.value;
			Core::QueueMainTask([handle, id, sig, key, value, a_count, giving]() {
				auto  refPtr = handle.get();
				auto* ref = refPtr.get();
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* model = InventoryModel::GetSingleton();
				if (!ref || !player) return;
				std::int32_t want = a_count;
				if (giving) {
					const auto it = model->giftGiven_.find(key);
					want = it == model->giftGiven_.end() ? 0 : std::min(want, it->second);
				}
				std::int32_t moved = 0;
				for (const auto& e : CollectEntries(ref, id)) {
					if (moved >= want) break;
					moved += TakeCopy(player, ref, e, sig, want - moved, false, true, false);
				}
				if (moved <= 0) return;
				if (giving) {
					model->giftGiven_[key] -= moved;
					model->AddGiftValue(-value * moved);
				} else {
					model->AddGiftValue(value * moved);
				}
				RE::PlaySound("ITMGenericUp");
				model->MarkDirty();
				model->MarkContainerDirty();
			});
			return;
		}
		const auto       handle = cont_.ref;
		const bool       steal = a_item.stolen;
		const RE::FormID id = a_item.formId;
		const auto       sig = a_item.sig;
		const auto       world = a_item.worldRef;
		Core::QueueMainTask([handle, id, sig, world, a_count, steal]() {
			auto  refPtr = handle.get();
			auto* ref = refPtr.get();
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!ref || !player) return;
			if (world) {
				// dropped beside the corpse: picked up from the world
				auto  wPtr = world.get();
				if (auto* w = wPtr.get(); w && !w->IsDisabled()) player->PickUpObject(w, std::max<std::int32_t>(1, w->extraList.GetCount()), false, true);
			} else {
				// the copies may lie in several entries: what one gave counts against the rest, one sound
				std::int32_t moved = 0;
				bool         gold = false;
				for (const auto& e : CollectEntries(ref, id)) {
					if (moved >= a_count) break;
					moved += TakeCopy(player, ref, e, sig, a_count - moved, steal);
					gold = gold || e.obj->GetFormID() == kGoldId;
				}
				if (moved > 0) RE::PlaySound(gold ? "ITMGoldUp" : "ITMGenericUp");
			}
			auto* model = InventoryModel::GetSingleton();
			model->MarkDirty();
			model->MarkContainerDirty();
		});
	}

	void InventoryModel::TakeAllFromContainer()
	{
		const auto& cont_ = contPub_.Get();
		if (cont_.barter || cont_.pickpocket) return;  // nothing is free in a shop; a pocket is lifted piece by piece
		if (cont_.gift != 0) {
			const auto items = cont_.items;
			for (const auto& it : items) TakeFromContainer(it, it.count);
			return;
		}
		const auto handle = cont_.ref;
		const bool owned = cont_.owned;
		Core::QueueMainTask([handle, owned]() {
			auto  refPtr = handle.get();
			auto* ref = refPtr.get();
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!ref || !player) return;
			const auto entries = CollectEntries(ref, 0);
			for (const auto& e : entries) TakeAll(player, ref, e, owned);
			// and what a corpse dropped
			if (auto* dropped = ref->As<RE::Actor>() ? ref->extraList.GetByType<RE::ExtraDroppedItemList>() : nullptr) {
				std::vector<RE::ObjectRefHandle> hs(dropped->droppedItemList.begin(), dropped->droppedItemList.end());
				for (const auto& h : hs) {
					auto wPtr = h.get();
					if (auto* w = wPtr.get(); w && !w->IsDisabled() && w->GetBaseObject() && w->GetBaseObject()->GetPlayable()) {
						player->PickUpObject(w, std::max<std::int32_t>(1, w->extraList.GetCount()), false, false);
					}
				}
			}
			if (!entries.empty()) RE::PlaySound("ITMGenericUp");
			auto* model = InventoryModel::GetSingleton();
			model->MarkDirty();
			model->MarkContainerDirty();
		});
	}

	void InventoryModel::StoreInContainer(const InvItem& a_item, std::int32_t a_count)
	{
		const auto& cont_ = contPub_.Get();
		if (a_item.quest || a_count <= 0) return;
		if (cont_.barter) {
			// sell: the item into the till, its price out of it
			if (const char* why = BarterBlock(a_item, a_count, false)) {
				Notify(why);
				return;
			}
			const auto       till = cont_.ref;
			const RE::FormID id = a_item.formId;
			const auto       sig = a_item.sig;
			const auto       value = a_item.value;
			const float      mod = a_item.barterMod;
			Core::QueueMainTask([till, id, sig, value, mod, a_count]() {
				auto  tPtr = till.get();
				auto* t = tPtr.get();
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* gold = GoldForm();
				if (!t || !player || !gold) return;
				const auto live = FindLive(player, id, sig);
				if (!live.obj || live.count <= 0) return;
				const std::int32_t n = std::min(a_count, live.count);
				const std::int32_t pay = Barter::Total(value, n, mod, false);
				if (GoldOf(t) < pay) {
					Notify(UI::Tr("The merchant hasn't enough gold.", "У торговца не хватает золота."));
					return;
				}
				// kSelling: the game clears the stolen mark and ownership
				player->RemoveItem(live.obj, n, RE::ITEM_REMOVE_REASON::kSelling, live.freeExtra ? live.freeExtra : (sig != 0 ? live.extra : nullptr), t);
				t->RemoveItem(gold, pay, RE::ITEM_REMOVE_REASON::kRemove, nullptr, player);
				player->AddSkillExperience(RE::ActorValue::kSpeech, Barter::SpeechXP(value * n));
				RE::PlaySound("ITMGoldUp");
				logger::info("[Barter] sold {} x {:08X} for {} gold.", n, id, pay);
				auto* model = InventoryModel::GetSingleton();
				model->MarkDirty();
				model->MarkContainerDirty();
			});
			return;
		}
		if (cont_.pickpocket) {
			PickpocketPlant(a_item, a_count);
			return;
		}
		if (cont_.gift == 2) {
			Notify(UI::Tr("This is a gift to you: nothing goes back.", "Это подарок вам: отдать обратно нельзя."));
			return;
		}
		if (cont_.gift == 1) {
			if (!GiftAllows(a_item)) {
				Notify(UI::Tr("They won't take that as a gift.", "Это не примут в подарок."));
				return;
			}
			const auto       handle = cont_.ref;
			const RE::FormID id = a_item.formId;
			const auto       sig = a_item.sig;
			const auto       key = a_item.key;
			const auto       value = a_item.value;
			Core::QueueMainTask([handle, id, sig, key, value, a_count]() {
				auto  refPtr = handle.get();
				auto* ref = refPtr.get();
				auto* player = RE::PlayerCharacter::GetSingleton();
				if (!ref || !player) return;
				const auto live = FindLive(player, id, sig);
				if (!live.obj || live.count <= 0) return;
				const std::int32_t n = std::min(a_count, live.count);
				player->RemoveItem(live.obj, n, RE::ITEM_REMOVE_REASON::kStoreInContainer, live.freeExtra ? live.freeExtra : (sig != 0 ? live.extra : nullptr), ref);
				auto* model = InventoryModel::GetSingleton();
				model->giftGiven_[key] += n;
				model->AddGiftValue(value * n);
				RE::PlaySound("ITMGenericDown");
				logger::info("[Gift] gave {} x {:08X}.", n, id);
				model->MarkDirty();
				model->MarkContainerDirty();
			});
			return;
		}
		const auto       handle = cont_.ref;
		const RE::FormID id = a_item.formId;
		const std::uint32_t sig = a_item.sig;
		const bool       mate = cont_.follower;
		Core::QueueMainTask([handle, id, sig, a_count, mate]() {
			auto  refPtr = handle.get();
			auto* ref = refPtr.get();
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!ref || !player) return;
			const auto live = FindLive(player, id, sig);
			if (!live.obj || live.count <= 0) return;
			std::int32_t n = std::min(a_count, live.count);
			if (mate) {
				// a follower takes only what they can carry (as the vanilla menu refuses more)
				auto*       a = ref->As<RE::Actor>();
				const float maxW = a ? a->AsActorValueOwner()->GetActorValue(RE::ActorValue::kCarryWeight) : 0.0f;
				const float room = maxW - ref->GetWeightInContainer();
				const float w = live.obj->GetWeight();
				if (w > 0.0f) n = std::min(n, static_cast<std::int32_t>(std::floor(room / w)));
				if (n <= 0) {
					Notify(UI::Tr("Your follower can't carry any more.", "Спутник больше не унесёт."));
					return;
				}
			}
			player->RemoveItem(live.obj, n, mate ? RE::ITEM_REMOVE_REASON::kStoreInTeammate : RE::ITEM_REMOVE_REASON::kStoreInContainer,
				live.freeExtra ? live.freeExtra : (sig != 0 ? live.extra : nullptr), ref);
			RE::PlaySound("ITMGenericDown");
			auto* model = InventoryModel::GetSingleton();
			model->MarkDirty();
			model->MarkContainerDirty();
		});
	}
	// ------------------------------------------------------------------ pickpocketing
	// Every take and every plant is the game's own attempt (PlayerCharacter::AttemptPickpocket): the
	// roll, detection, the crime and the bounty, the skill XP and the perks all stay the game's. A failed
	// attempt closes the window (the mark has noticed). The approach - judge first, let the engine roll,
	// move the piece only if the attempt left it in place - follows Grid Inventory (GPL-3, see
	// docs/THIRD_PARTY.md).

	bool InventoryModel::HasPerkId(RE::PlayerCharacter* a_p, RE::FormID a_perk)
	{
		auto* perk = RE::TESForm::LookupByID<RE::BGSPerk>(a_perk);
		return a_p && perk && a_p->HasPerk(perk);
	}

	std::int32_t InventoryModel::PickChance(RE::PlayerCharacter* a_p, RE::Actor* a_mark, RE::TESBoundObject* a_obj, std::int32_t a_count, RE::InventoryEntryData* a_entry)
	{
		if (!a_p || !a_mark || !a_obj) return 0;
		const float thief = a_p->AsActorValueOwner()->GetActorValue(RE::ActorValue::kPickpocket);
		const float mark = a_mark->AsActorValueOwner()->GetActorValue(RE::ActorValue::kPickpocket);
		const int   unit = a_entry ? a_entry->GetValue() : a_obj->GetGoldValue();
		const auto  value = static_cast<std::uint32_t>(std::max(0, unit * a_count));
		const float weight = a_obj->GetWeight() * static_cast<float>(a_count);
		const bool  detected = a_mark->RequestDetectionLevel(a_p) > 0;
		return std::clamp(RE::AIFormulas::ComputePickpocketSuccess(thief, mark, value, weight, a_p, a_mark, detected, a_obj), 0, 100);
	}

	void InventoryModel::SetFollower(RE::Actor* a_mate)
	{
		ContainerSnapshot cont_ = contPub_.Get();
		cont_.follower = a_mate != nullptr && cont_.refId == a_mate->GetFormID();
		contDirty_.store(true, std::memory_order_release);
		if (cont_.follower) logger::info("[Follower] {:08X} '{}'.", a_mate->GetFormID(), a_mate->GetDisplayFullName() ? a_mate->GetDisplayFullName() : "");
		contPub_.Set(std::move(cont_));
	}

	void InventoryModel::SetGift(RE::Actor* a_other, bool a_giving, RE::BGSListForm* a_filter, bool a_showStolen)
	{
		ContainerSnapshot cont_ = contPub_.Get();
		const bool        on = a_other != nullptr && cont_.refId == a_other->GetFormID();
		cont_.gift = on ? (a_giving ? 1 : 2) : 0;
		giftGiven_.clear();
		giftFilter_ = on && a_filter ? a_filter->GetFormID() : 0;
		giftStolen_ = a_showStolen;
		giftValue_.store(0, std::memory_order_release);
		cont_.giftValue = 0;
		contDirty_.store(true, std::memory_order_release);
		if (on) logger::info("[Gift] {} {:08X} '{}', filter {:08X}, stolen {}.", a_giving ? "to" : "from", a_other->GetFormID(),
			a_other->GetDisplayFullName() ? a_other->GetDisplayFullName() : "", giftFilter_, a_showStolen);
		contPub_.Set(std::move(cont_));
	}

	void InventoryModel::AddGiftValue(std::int32_t a_v)
	{
		giftValue_.fetch_add(a_v, std::memory_order_acq_rel);
	}

	bool InventoryModel::GiftAllows(const InvItem& a_item) const
	{
		if (a_item.quest || a_item.formId == 0) return false;
		if (a_item.stolen && !giftStolen_) return false;
		if (giftFilter_ != 0) {
			auto* list = RE::TESForm::LookupByID<RE::BGSListForm>(giftFilter_);
			auto* form = RE::TESForm::LookupByID(a_item.formId);
			if (!list || !form || !FormUtils::FormListMatches(list, form)) return false;  // keyword lists too (Hearthfire's children)
		}
		return true;
	}

	void InventoryModel::SetPickpocket(RE::Actor* a_mark)
	{
		ContainerSnapshot cont_ = contPub_.Get();
		cont_.pickpocket = a_mark != nullptr && cont_.refId == a_mark->GetFormID();
		contDirty_.store(true, std::memory_order_release);
		if (cont_.pickpocket) logger::info("[Pickpocket] {:08X} '{}'.", a_mark->GetFormID(), a_mark->GetDisplayFullName() ? a_mark->GetDisplayFullName() : "");
		contPub_.Set(std::move(cont_));
	}

	void InventoryModel::PickpocketTake(const InvItem& a_item, std::int32_t a_count)
	{
		const auto& cont_ = contPub_.Get();
		const auto       handle = cont_.ref;
		const RE::FormID id = a_item.formId;
		const auto       sig = a_item.sig;
		Core::QueueMainTask([handle, id, sig, a_count]() {
			auto  refPtr = handle.get();
			auto* mark = refPtr ? refPtr->As<RE::Actor>() : nullptr;
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!mark || !player || a_count <= 0) return;
			auto inv = mark->GetInventory([id](RE::TESBoundObject& a_o) { return a_o.GetFormID() == id; });
			if (inv.empty()) return;
			auto& [obj, data] = *inv.begin();
			const std::int32_t before = data.first;
			const std::int32_t n = std::min(a_count, before);
			if (n <= 0) return;
			const bool won = player->AttemptPickpocket(mark, data.second.get(), n, true);
			auto*      model = InventoryModel::GetSingleton();
			if (!won) {
				logger::info("[Pickpocket] caught taking {} x {:08X}.", n, id);
				UI::InventoryMenu::RequestClose();
				return;
			}
			// some attempts move the piece themselves: only take it if it is still on the mark
			std::int32_t now = 0;
			for (auto& [o, d] : mark->GetInventory([id](RE::TESBoundObject& a_o) { return a_o.GetFormID() == id; })) now += d.first;
			if (now >= before) {
				std::int32_t moved = 0;
				for (const auto& e : CollectEntries(mark, id)) moved += TakeCopy(player, mark, e, sig, n - moved, true, false, false, RE::AQUIRE_TYPE::kPickPocket);
			}
			RE::PlaySound(id == kGoldId ? "ITMGoldUp" : "ITMGenericUp");
			logger::info("[Pickpocket] took {} x {:08X}.", n, id);
			model->MarkDirty();
			model->MarkContainerDirty();
		});
	}

	void InventoryModel::PickpocketPlant(const InvItem& a_item, std::int32_t a_count)
	{
		const auto& cont_ = contPub_.Get();
		const auto       handle = cont_.ref;
		const RE::FormID id = a_item.formId;
		const auto       sig = a_item.sig;
		Core::QueueMainTask([handle, id, sig, a_count]() {
			auto  refPtr = handle.get();
			auto* mark = refPtr ? refPtr->As<RE::Actor>() : nullptr;
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!mark || !player || a_count <= 0) return;
			const auto live = FindLive(player, id, sig);
			if (!live.obj || live.count <= 0) return;
			const std::int32_t n = std::min(a_count, live.count);
			auto inv = player->GetInventory([id](RE::TESBoundObject& a_o) { return a_o.GetFormID() == id; });
			if (inv.empty()) return;
			auto&              data = inv.begin()->second;
			const std::int32_t before = data.first;
			const bool         won = player->AttemptPickpocket(mark, data.second.get(), n, false);
			if (!won) {
				logger::info("[Pickpocket] caught planting {} x {:08X}.", n, id);
				UI::InventoryMenu::RequestClose();
				return;
			}
			std::int32_t now = 0;
			for (auto& [o, d] : player->GetInventory([id](RE::TESBoundObject& a_o) { return a_o.GetFormID() == id; })) now += d.first;
			if (now >= before) {
				const auto again = FindLive(player, id, sig);  // the attempt ran game code: look again
				if (again.obj && again.count > 0) {
					player->RemoveItem(again.obj, std::min(n, again.count), RE::ITEM_REMOVE_REASON::kStoreInContainer,
						again.freeExtra ? again.freeExtra : (sig != 0 ? again.extra : nullptr), mark);
				}
			}
			// the Poisoned perk: a planted poison works on the mark (the vanilla menu does this outside the attempt)
			if (auto* poison = live.obj->As<RE::AlchemyItem>(); poison && poison->IsPoison() && HasPerkId(player, 0x00105F28)) {
				if (auto* caster = mark->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant)) {
					caster->CastSpellImmediate(poison, false, mark, 1.0f, false, 0.0f, nullptr);
				}
				mark->RemoveItem(live.obj, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			}
			RE::PlaySound("ITMGenericDown");
			logger::info("[Pickpocket] planted {} x {:08X}.", n, id);
			auto* model = InventoryModel::GetSingleton();
			model->MarkDirty();
			model->MarkContainerDirty();
		});
	}
}
