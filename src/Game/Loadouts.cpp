#include "Game/Loadouts.h"
#include "API/EleriumApiServer.h"
#include "Core/MainTask.h"
#include "Game/InventoryModel.h"
#include "Game/PlayerPreview.h"
#include "UI/Localization.h"
#include "Utils/FormUtils.h"
#include <RE/S/SendHUDMessage.h>

namespace Elerium::Game
{
	namespace
	{
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
		using Kind = LoadoutEntry::Kind;

		std::uint64_t Key(RE::FormID a_id, std::uint32_t a_sig) { return static_cast<std::uint64_t>(a_id) | (static_cast<std::uint64_t>(a_sig) << 32); }

		bool IsShield(RE::TESBoundObject* a_obj)
		{
			auto* armo = a_obj ? a_obj->As<RE::TESObjectARMO>() : nullptr;
			return armo && (armo->IsShield() || armo->GetSlotMask().any(Slot::kShield));
		}

		RE::BGSEquipSlot* DefaultSlot(RE::DEFAULT_OBJECT a_id)
		{
			auto* dom = RE::BGSDefaultObjectManager::GetSingleton();
			return dom ? dom->GetObject<RE::BGSEquipSlot>(a_id) : nullptr;
		}
		RE::BGSEquipSlot* HandSlot(bool a_left) { return DefaultSlot(a_left ? RE::DEFAULT_OBJECT::kLeftHandEquip : RE::DEFAULT_OBJECT::kRightHandEquip); }

		using FormUtils::UnEquipShout;
		using FormUtils::UnEquipSpell;

		bool IsWornList(RE::ExtraDataList* a_xl, int a_hand)
		{
			if (!a_xl) return false;
			if (a_hand == 1) return a_xl->HasType(RE::ExtraDataType::kWorn);
			if (a_hand == 2) return a_xl->HasType(RE::ExtraDataType::kWornLeft);
			return a_xl->HasType(RE::ExtraDataType::kWorn) || a_xl->HasType(RE::ExtraDataType::kWornLeft);
		}

		// One inventory entry, read out while the inventory map that GetInventory() returns is still
		// alive: its entries are copies owned by that map, so a pointer to one must not outlive it.
		// The extra lists themselves are the actor's own and stay valid.
		struct Live
		{
			RE::TESBoundObject*             obj{ nullptr };
			std::int32_t                    count{ 0 };
			std::vector<RE::ExtraDataList*> lists;
		};

		Live ReadEntry(RE::TESBoundObject* a_obj, std::int32_t a_count, RE::InventoryEntryData* a_entry)
		{
			Live out{ a_obj, a_count, {} };
			if (a_entry && a_entry->extraLists) {
				for (auto* xl : *a_entry->extraLists) {
					if (xl) out.lists.push_back(xl);
				}
			}
			return out;
		}

		template <class F>
		void ForEachEntry(RE::PlayerCharacter* a_p, F&& a_fn)
		{
			auto inv = a_p->GetInventory();
			for (auto& [obj, data] : inv) {
				if (obj && data.first > 0) a_fn(ReadEntry(obj, data.first, data.second.get()));
			}
		}

		Live LiveOf(RE::PlayerCharacter* a_p, RE::FormID a_id)
		{
			Live out{};
			auto inv = a_p->GetInventory([a_id](RE::TESBoundObject& a_o) { return a_o.GetFormID() == a_id; });
			for (auto& [obj, data] : inv) {
				out = ReadEntry(obj, data.first, data.second.get());
				break;
			}
			return out;
		}

		// Copies of (obj, sig) that are not worn now, and a list to equip one of them by (nullptr = a plain unit).
		std::int32_t FreeCopies(const Live& a_l, std::uint32_t a_sig, RE::ExtraDataList*& a_list)
		{
			a_list = nullptr;
			if (!a_l.obj) return 0;
			std::int32_t withList = 0, freeSame = 0;
			if (!a_l.lists.empty()) {
				for (auto* xl : a_l.lists) {
					if (!xl) continue;
					const std::int32_t c = std::max(1, xl->GetCount());
					withList += c;
					if (InstanceSig(xl) != a_sig || IsWornList(xl, 0)) continue;
					freeSame += c;
					if (!a_list) a_list = xl;
				}
			}
			if (a_sig != 0) return freeSame;
			return freeSame + std::max(0, a_l.count - withList);  // plain units without a list
		}

		std::string NameOf(RE::TESForm* a_form)
		{
			return a_form ? FormUtils::GetDisplayName(a_form) : std::string("?");
		}
	}

	Loadouts* Loadouts::GetSingleton()
	{
		static Loadouts instance;
		return &instance;
	}

	int Loadouts::Active(LoadoutRow a_row) const
	{
		std::scoped_lock lk(lock_);
		return active_[static_cast<std::size_t>(a_row)];
	}

	bool Loadouts::IsEmpty(LoadoutRow a_row, int a_index) const
	{
		std::scoped_lock lk(lock_);
		return sets_[static_cast<std::size_t>(a_row)][static_cast<std::size_t>(std::clamp(a_index, 0, Profiles(a_row) - 1))].empty();
	}

	namespace
	{
		// What the row is wearing right now.
		std::vector<LoadoutEntry> Capture(RE::PlayerCharacter* a_p, LoadoutRow a_row)
		{
			std::vector<LoadoutEntry> out;
			if (a_row == LoadoutRow::Outfit) {
				ForEachEntry(a_p, [&](const Live& a_l) {
					if (!a_l.obj->IsArmor() || IsShield(a_l.obj) || a_l.lists.empty()) return;
					for (auto* xl : a_l.lists) {
						if (IsWornList(xl, 0)) out.push_back({ a_l.obj->GetFormID(), InstanceSig(xl), Kind::Item, 0 });
					}
				});
				return out;
			}
			auto* right = a_p->GetEquippedObject(false);
			auto* left = a_p->GetEquippedObject(true);
			bool  twoHanded = false;
			if (right && right == left) {
				if (auto* w = right->As<RE::TESObjectWEAP>()) {
					using W = RE::WEAPON_TYPE;
					const auto t = w->GetWeaponType();
					twoHanded = t == W::kTwoHandSword || t == W::kTwoHandAxe || t == W::kBow || t == W::kCrossbow;
				}
			}
			auto hand = [&](RE::TESForm* a_form, std::uint8_t a_hand) {
				if (!a_form) return;
				if (a_form->Is(RE::FormType::Spell)) {
					out.push_back({ a_form->GetFormID(), 0, Kind::Spell, a_hand });
					return;
				}
				auto* obj = a_form->As<RE::TESBoundObject>();
				if (!obj || IsShield(obj)) return;  // the shield is taken below
				std::uint32_t sig = 0;
				const auto    l = LiveOf(a_p, obj->GetFormID());
				if (!l.lists.empty()) {
					for (auto* xl : l.lists) {
						if (IsWornList(xl, a_hand)) {
							sig = InstanceSig(xl);
							break;
						}
					}
				}
				out.push_back({ obj->GetFormID(), sig, Kind::Item, a_hand });
			};
			hand(right, 1);
			if (!twoHanded) hand(left, 2);
			ForEachEntry(a_p, [&](const Live& a_l) {
				if (!IsShield(a_l.obj) || a_l.lists.empty()) return;
				for (auto* xl : a_l.lists) {
					if (IsWornList(xl, 0)) out.push_back({ a_l.obj->GetFormID(), InstanceSig(xl), Kind::Item, 0 });
				}
			});
			if (auto* ammo = a_p->GetCurrentAmmo()) out.push_back({ ammo->GetFormID(), 0, Kind::Ammo, 0 });
			if (auto* voice = a_p->GetActorRuntimeData().selectedPower) out.push_back({ voice->GetFormID(), 0, Kind::Voice, 0 });
			return out;
		}

		void TakeOffRow(RE::PlayerCharacter* a_p, LoadoutRow a_row)
		{
			auto* aem = RE::ActorEquipManager::GetSingleton();
			if (!aem) return;
			if (a_row == LoadoutRow::Outfit) {
				std::vector<std::pair<RE::TESBoundObject*, RE::ExtraDataList*>> worn;
				ForEachEntry(a_p, [&](const Live& a_l) {
					if (!a_l.obj->IsArmor() || IsShield(a_l.obj) || a_l.lists.empty()) return;
					for (auto* xl : a_l.lists) {
						if (IsWornList(xl, 0)) worn.emplace_back(a_l.obj, xl);
					}
				});
				// the lists are read first: taking a piece off changes them
				for (auto& [obj, xl] : worn) aem->UnequipObject(a_p, obj, xl, 1, nullptr, false, false, false, true);
				return;
			}
			for (const bool left : { false, true }) {
				auto* form = a_p->GetEquippedObject(left);
				if (!form) continue;
				if (auto* spell = form->As<RE::SpellItem>()) {
					UnEquipSpell(a_p, spell, left ? 0 : 1);
				} else if (auto* obj = form->As<RE::TESBoundObject>(); obj && !IsShield(obj)) {
					RE::ExtraDataList* xl = nullptr;
					const auto         l = LiveOf(a_p, obj->GetFormID());
					if (!l.lists.empty()) {
						for (auto* x : l.lists) {
							if (IsWornList(x, left ? 2 : 1)) {
								xl = x;
								break;
							}
						}
					}
					aem->UnequipObject(a_p, obj, xl, 1, HandSlot(left), false, false, false, true);
				}
			}
			std::vector<std::pair<RE::TESBoundObject*, RE::ExtraDataList*>> shields;
			ForEachEntry(a_p, [&](const Live& a_l) {
				if (!IsShield(a_l.obj) || a_l.lists.empty()) return;
				for (auto* xl : a_l.lists) {
					if (IsWornList(xl, 0)) shields.emplace_back(a_l.obj, xl);
				}
			});
			for (auto& [obj, xl] : shields) aem->UnequipObject(a_p, obj, xl, 1, nullptr, false, false, false, true);
			if (auto* ammo = a_p->GetCurrentAmmo()) {
				const auto l = LiveOf(a_p, ammo->GetFormID());
				aem->UnequipObject(a_p, ammo, nullptr, static_cast<std::uint32_t>(std::max(1, l.count)), nullptr, false, false, false, true);
			}
			if (auto* voice = a_p->GetActorRuntimeData().selectedPower) {
				if (auto* shout = voice->As<RE::TESShout>()) UnEquipShout(a_p, shout);
				else if (auto* power = voice->As<RE::SpellItem>()) UnEquipSpell(a_p, power, 2);
			}
		}
	}

	std::vector<std::string> Loadouts::Describe(LoadoutRow a_row, int a_index) const
	{
		std::vector<LoadoutEntry> set;
		auto* p = RE::PlayerCharacter::GetSingleton();
		{
			std::scoped_lock lk(lock_);
			if (a_index == active_[static_cast<std::size_t>(a_row)]) {
				if (!p) return {};
			} else {
				set = sets_[static_cast<std::size_t>(a_row)][static_cast<std::size_t>(std::clamp(a_index, 0, Profiles(a_row) - 1))];
			}
		}
		if (p && a_index == Active(a_row)) {
			// read from the player at most four times a second (a full inventory walk each time)
			const auto          r = static_cast<std::size_t>(a_row);
			const std::uint64_t now = ::GetTickCount64();
			std::scoped_lock    lk(lock_);
			if (liveAt_[r] == 0 || now - liveAt_[r] > 250) {
				liveCache_[r] = Capture(p, a_row);
				liveAt_[r] = now;
			}
			set = liveCache_[r];
		}
		std::vector<std::string> out;
		for (const auto& e : set) out.push_back(NameOf(RE::TESForm::LookupByID(e.id)));
		return out;
	}

	void Loadouts::RequestCycle(LoadoutRow a_row, int a_dir)
	{
		Core::QueueMainTask([a_row, a_dir]() {
			auto* self = Loadouts::GetSingleton();
			const int before = self->Active(a_row);
			self->DoCycle(a_row, a_dir);
			if (self->Active(a_row) != before) API::EmitUiEvent(EleriumAPI::UiEventType::LoadoutChanged, 0, static_cast<int>(a_row), self->Active(a_row));
		});
	}

	void Loadouts::RequestSelect(LoadoutRow a_row, int a_index)
	{
		if (a_index < 0 || a_index >= Profiles(a_row)) return;
		Core::QueueMainTask([a_row, a_index]() {
			auto* self = Loadouts::GetSingleton();
			const int before = self->Active(a_row);
			const int dir = a_index - before;
			if (dir != 0) self->DoCycle(a_row, dir);
			if (self->Active(a_row) != before) API::EmitUiEvent(EleriumAPI::UiEventType::LoadoutChanged, 0, static_cast<int>(a_row), self->Active(a_row));
		});
	}

	void Loadouts::DoCycle(LoadoutRow a_row, int a_dir)
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		auto* aem = RE::ActorEquipManager::GetSingleton();
		if (!p || !aem || !p->Is3DLoaded() || p->IsDead()) return;
		const auto r = static_cast<std::size_t>(a_row);

		std::unique_lock lk(lock_);
		liveAt_ = { 0, 0 };  // what is worn changes now
		const int from = active_[r];
		const int np = Profiles(a_row);
		const int to = ((from + a_dir) % np + np) % np;
		if (from == to) return;

		// 1. what is worn now is the leaving profile; a copy belongs to one profile only
		sets_[r][static_cast<std::size_t>(from)] = Capture(p, a_row);
		for (const auto& e : sets_[r][static_cast<std::size_t>(from)]) {
			if (e.kind != Kind::Item) continue;
			for (auto& row : sets_) {
				for (std::size_t i = 0; i < row.size(); ++i) {
					if (&row == &sets_[r] && i == static_cast<std::size_t>(from)) continue;
					auto& other = row[i];
					// more claims on this copy than copies owned: the other profile lets go of it
					std::int32_t claims = 0;
					for (const auto& rr : sets_) {
						for (const auto& s : rr) claims += static_cast<std::int32_t>(std::ranges::count_if(s, [&](const LoadoutEntry& x) { return x.kind == Kind::Item && x.id == e.id && x.sig == e.sig; }));
					}
					RE::ExtraDataList* dummy = nullptr;
					const auto         l = LiveOf(p, e.id);
					std::int32_t       owned = l.count;
					if (e.sig != 0) {
						owned = 0;
						if (!l.lists.empty()) {
							for (auto* xl : l.lists) {
								if (xl && InstanceSig(xl) == e.sig) owned += std::max(1, xl->GetCount());
							}
						}
					}
					(void)dummy;
					if (claims > owned) {
						auto it = std::ranges::find_if(other, [&](const LoadoutEntry& x) { return x.kind == Kind::Item && x.id == e.id && x.sig == e.sig; });
						if (it != other.end()) other.erase(it);
					}
				}
			}
		}

		// 2. the row comes off (virtually: those pieces stay with the leaving profile)
		TakeOffRow(p, a_row);
		active_[r] = to;
		RebuildReservedLocked();  // the leaving profile now holds its gear back

		// 3. the new profile goes on; a piece no longer carried is skipped
		const auto target = sets_[r][static_cast<std::size_t>(to)];
		int        missing = 0;
		for (const auto& e : target) {
			auto* form = RE::TESForm::LookupByID(e.id);
			if (!form) {
				++missing;
				continue;
			}
			switch (e.kind) {
			case Kind::Item:
				{
					const auto         l = LiveOf(p, e.id);
					RE::ExtraDataList* xl = nullptr;
					const std::int32_t free = FreeCopies(l, e.sig, xl);
					const auto         held = reserved_.find(Key(e.id, e.sig));
					const std::int32_t others = held != reserved_.end() ? held->second : 0;
					if (!l.obj || free - others <= 0) {
						++missing;
						break;
					}
					const bool weapon = l.obj->IsWeapon() || l.obj->Is(RE::FormType::Light);
					aem->EquipObject(p, l.obj, xl, 1, weapon && e.hand ? HandSlot(e.hand == 2) : nullptr, false, false, false, true);
					break;
				}
			case Kind::Ammo:
				{
					const auto l = LiveOf(p, e.id);
					if (l.obj && l.count > 0) aem->EquipObject(p, l.obj, nullptr, static_cast<std::uint32_t>(l.count), nullptr, false, false, false, true);
					else ++missing;
					break;
				}
			case Kind::Spell:
				if (auto* spell = form->As<RE::SpellItem>(); spell && p->HasSpell(spell)) aem->EquipSpell(p, spell, HandSlot(e.hand == 2));
				else ++missing;
				break;
			case Kind::Voice:
				if (auto* shout = form->As<RE::TESShout>()) aem->EquipShout(p, shout);
				else if (auto* power = form->As<RE::SpellItem>(); power && p->HasSpell(power)) aem->EquipSpell(p, power, DefaultSlot(RE::DEFAULT_OBJECT::kVoiceEquip));
				break;
			}
		}
		const bool empty = target.empty();
		lk.unlock();

		auto* model = InventoryModel::GetSingleton();
		model->MarkDirty();
		model->RequestRefreshBurst();
		PlayerPreview::GetSingleton()->OnEquipChanged();
		RE::PlaySound(a_row == LoadoutRow::Outfit ? "ITMClothingUp" : "ITMWeaponUp");
		std::string msg = std::format("{} {}/{}", a_row == LoadoutRow::Outfit ? UI::Tr("Outfit", "Одежда") : UI::Tr("Weapons", "Оружие"), to + 1, Profiles(a_row));
		if (empty) msg += UI::Tr(" (empty)", " (пусто)");
		if (missing > 0) msg += std::format(" - {} {}", missing, UI::Tr("item(s) not found", "предм. не найдено"));
		RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
		logger::info("[Loadouts] {} {} -> {} ({} entries, {} missing).", a_row == LoadoutRow::Outfit ? "outfit" : "weapons", from + 1, to + 1, target.size(), missing);
	}

	void Loadouts::RebuildReservedLocked()
	{
		reserved_.clear();
		for (std::size_t r = 0; r < sets_.size(); ++r) {
			for (std::size_t i = 0; i < sets_[r].size(); ++i) {
				if (static_cast<int>(i) == active_[r]) continue;
				for (const auto& e : sets_[r][i]) {
					if (e.kind == Kind::Item) ++reserved_[Key(e.id, e.sig)];
				}
			}
		}
	}

	std::int32_t Loadouts::Reserved(RE::FormID a_id, std::uint32_t a_sig) const
	{
		std::scoped_lock lk(lock_);
		const auto       it = reserved_.find(Key(a_id, a_sig));
		return it != reserved_.end() ? it->second : 0;
	}

	void Loadouts::Save(SKSE::SerializationInterface* a_intfc)
	{
		std::scoped_lock lk(lock_);
		if (!a_intfc->OpenRecord(kRecord, kVersion)) return;
		for (const int a : active_) a_intfc->WriteRecordData(a);
		for (std::size_t r = 0; r < sets_.size(); ++r) {
			const auto count = static_cast<std::uint32_t>(Profiles(static_cast<LoadoutRow>(r)));
			a_intfc->WriteRecordData(count);
			for (std::uint32_t pi = 0; pi < count; ++pi) {
				const auto& set = sets_[r][pi];
				const auto  n = static_cast<std::uint32_t>(set.size());
				a_intfc->WriteRecordData(n);
				for (const auto& e : set) {
					a_intfc->WriteRecordData(e.id);
					a_intfc->WriteRecordData(e.sig);
					a_intfc->WriteRecordData(static_cast<std::uint8_t>(e.kind));
					a_intfc->WriteRecordData(e.hand);
				}
			}
		}
	}

	void Loadouts::Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version)
	{
		// a newer format than this build knows: leave the profiles empty rather than misread them
		// (an older one must be read here, field by field, whenever kVersion goes up)
		if (a_version == 0 || a_version > kVersion) {
			logger::warn("[Loadouts] profile record v{} is not readable by this build (v{}); profiles left empty.", a_version, kVersion);
			return;
		}
		std::scoped_lock lk(lock_);
		liveAt_ = { 0, 0 };
		for (auto& row : sets_) {
			for (auto& set : row) set.clear();
		}
		// every read is checked and every count bounded: a damaged co-save gives empty profiles, not a
		// loop over billions of entries (or the rest of the record read as the wrong fields)
		auto read = [&](auto& a_v) { return a_intfc->ReadRecordData(&a_v, sizeof(a_v)) == sizeof(a_v); };
		auto fail = [&](const char* a_what) {
			logger::warn("[Loadouts] the profile record is damaged ({}); profiles left empty.", a_what);
			for (auto& row : sets_) {
				for (auto& set : row) set.clear();
			}
			active_ = { 0, 0 };
			reserved_.clear();
		};
		for (auto& a : active_) {
			if (!read(a)) return fail("active");
		}
		for (std::size_t r = 0; r < active_.size(); ++r) active_[r] = std::clamp(active_[r], 0, Profiles(static_cast<LoadoutRow>(r)) - 1);
		constexpr std::uint32_t kMaxCount = 64, kMaxEntries = 4096;
		std::size_t kept = 0, lost = 0;
		for (std::size_t r = 0; r < sets_.size(); ++r) {
			// v1 had 5 profiles in each row; v2 says how many
			std::uint32_t count = 5;
			if (a_version >= 2 && !read(count)) return fail("count");
			if (count > kMaxCount) return fail("count out of range");
			const auto rowProfiles = static_cast<std::uint32_t>(Profiles(static_cast<LoadoutRow>(r)));
			for (std::uint32_t pi = 0; pi < count; ++pi) {
				Set  scratch;
				// a profile past what this row has (outfit 6..10 from a damaged record) is read past, not kept:
				// kept, it was held back from the bag for good
				Set& set = pi < rowProfiles ? sets_[r][pi] : scratch;
				std::uint32_t n = 0;
				if (!read(n)) return fail("entries");
				if (n > kMaxEntries) return fail("entries out of range");
				for (std::uint32_t i = 0; i < n; ++i) {  // every entry is read, so the next profile starts in the right place
					LoadoutEntry e;
					std::uint8_t kind = 0;
					if (!read(e.id) || !read(e.sig) || !read(kind) || !read(e.hand)) return fail("entry");
					e.kind = static_cast<Kind>(std::min<std::uint8_t>(kind, 3));
					RE::FormID now = 0;
					if (set.size() < kMaxEntries && a_intfc->ResolveFormID(e.id, now)) {  // load order may have changed
						e.id = now;
						set.push_back(e);
						++kept;
					} else {
						++lost;
					}
				}
			}
		}
		RebuildReservedLocked();
		logger::info("[Loadouts] loaded: outfit {}, weapons {}; {} entries ({} from removed plugins dropped).", active_[0] + 1, active_[1] + 1, kept, lost);
	}

	void Loadouts::Revert()
	{
		std::scoped_lock lk(lock_);
		for (auto& row : sets_) {
			for (auto& set : row) set.clear();
		}
		active_ = { 0, 0 };
		reserved_.clear();
	}
}
