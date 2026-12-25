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

namespace Elerium::Game
{
	using namespace detail;

	namespace
	{
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;

		std::string FormatNumber(float a_v)
		{
			if (std::fabs(a_v - std::round(a_v)) < 0.05f) return std::format("{:.0f}", a_v);
			return std::format("{:.1f}", a_v);
		}

		// "<mag>" / "<dur>" / "<area>" templates of the effect description, as the vanilla UI does.
		std::string DescribeEffect(const RE::Effect* a_eff)
		{
			if (!a_eff || !a_eff->baseEffect) return {};
			const auto* mgef = a_eff->baseEffect;
			std::string desc = mgef->magicItemDescription.c_str() ? mgef->magicItemDescription.c_str() : "";
			const std::string mag = FormatNumber(a_eff->GetMagnitude());
			const std::string dur = std::to_string(a_eff->GetDuration());
			const std::string area = std::to_string(a_eff->GetArea());
			if (desc.empty()) {
				desc = mgef->GetFullName() ? mgef->GetFullName() : "";
				if (a_eff->GetMagnitude() > 0.0f) desc += " " + mag;
				if (a_eff->GetDuration() > 0) desc += std::format(" ({}s)", dur);
				return desc;
			}
			auto replaceAll = [&](std::string_view a_tag, const std::string& a_with) {
				for (std::size_t p = desc.find(a_tag); p != std::string::npos; p = desc.find(a_tag, p + a_with.size())) {
					desc.replace(p, a_tag.size(), a_with);
				}
			};
			replaceAll("<mag>", mag);
			replaceAll("<dur>", dur);
			replaceAll("<area>", area);
			// <Global=...> filled in, any other markup dropped
			return FormUtils::ExpandTextMarkup(desc);
		}

		// a skill / an actor value as the game names it (its own language), else its enum name
		std::string AVName(RE::ActorValue a_av)
		{
			if (auto* info = RE::ActorValueList::GetActorValueInfo(a_av)) {
				if (const char* n = info->GetFullName(); n && *n) return n;
			}
			const char* e = RE::ActorValueList::GetActorValueName(a_av);
			return e ? e : "";
		}

		std::string DescribeMagicItem(const RE::MagicItem* a_item, std::uint16_t a_knownMask = 0xFFFF)
		{
			if (!a_item) return {};
			std::string out;
			int         idx = 0;
			for (const auto* eff : a_item->effects) {
				const bool known = (a_knownMask >> idx) & 1;
				++idx;
				if (!eff) continue;
				std::string line = known ? DescribeEffect(eff) : std::string("?");
				if (line.empty()) continue;
				if (!out.empty()) out += "\n";
				out += line;
			}
			return out;
		}

		const char* WeaponTypeName(RE::WEAPON_TYPE a_t)
		{
			using W = RE::WEAPON_TYPE;
			switch (a_t) {
			case W::kOneHandSword: return UI::Tr("Sword", "Меч");
			case W::kOneHandDagger: return UI::Tr("Dagger", "Кинжал");
			case W::kOneHandAxe: return UI::Tr("War Axe", "Топор");
			case W::kOneHandMace: return UI::Tr("Mace", "Булава");
			case W::kTwoHandSword: return UI::Tr("Greatsword", "Двуручный меч");
			case W::kTwoHandAxe: return UI::Tr("Battleaxe / Warhammer", "Секира / молот");
			case W::kBow: return UI::Tr("Bow", "Лук");
			case W::kStaff: return UI::Tr("Staff", "Посох");
			case W::kCrossbow: return UI::Tr("Crossbow", "Арбалет");
			default: return UI::Tr("Weapon", "Оружие");
			}
		}

		RE::BGSEquipSlot* HandSlot(bool a_left)
		{
			auto* dom = RE::BGSDefaultObjectManager::GetSingleton();
			if (!dom) return nullptr;
			return dom->GetObject<RE::BGSEquipSlot>(a_left ? RE::DEFAULT_OBJECT::kLeftHandEquip : RE::DEFAULT_OBJECT::kRightHandEquip);
		}

		std::uint32_t MaskOf(const RE::TESObjectARMO* a_armo) { return a_armo ? a_armo->GetSlotMask().underlying() : 0u; }

		// CommonLib's InventoryEntryData::IsEnchanted() reads every extra list without a null check.
		bool SafeIsEnchanted(const RE::InventoryEntryData* a_entry)
		{
			if (!a_entry) return false;
			if (auto* ench = a_entry->object ? a_entry->object->As<RE::TESEnchantableForm>() : nullptr; ench && ench->formEnchanting) return true;
			if (a_entry->extraLists) {
				for (auto* xl : *a_entry->extraLists) {
					if (!xl) continue;
					if (const auto* x = xl->GetByType<RE::ExtraEnchantment>(); x && x->enchantment) return true;
				}
			}
			return false;
		}

		// The game's own rule for armour: pieces can be worn together unless they share a body slot
		// (bit of the biped mask). Equipping normally takes off whatever shares one; this makes sure
		// nothing is left overlapping (mods that equip outside the equip manager), and nothing else.
		void UnequipOverlapping(RE::PlayerCharacter* a_player, RE::TESObjectARMO* a_new)
		{
			auto* aem = RE::ActorEquipManager::GetSingleton();
			const std::uint32_t mask = MaskOf(a_new);
			if (!a_player || !aem || !mask) return;
			auto inv = a_player->GetInventory([](RE::TESBoundObject& a_o) { return a_o.IsArmor(); });
			for (auto& [obj, data] : inv) {
				if (!obj || obj == a_new) continue;
				auto* entry = data.second.get();
				if (!entry || !entry->IsWorn()) continue;
				if ((MaskOf(obj->As<RE::TESObjectARMO>()) & mask) == 0) continue;
				RE::ExtraDataList* worn = nullptr;
				if (entry->extraLists) {
					for (auto* xl : *entry->extraLists) {
						if (xl && (xl->HasType(RE::ExtraDataType::kWorn) || xl->HasType(RE::ExtraDataType::kWornLeft))) {
							worn = xl;
							break;
						}
					}
				}
				logger::info("[Inventory] '{}' shared a body slot with '{}' and stayed on; taking it off.", obj->GetName(), a_new->GetName());
				aem->UnequipObject(a_player, obj, worn, 1, nullptr, false, false, true, true);
			}
		}

		std::mutex            g_afterCloseLock;
		std::function<void()> g_afterClose;

		const char* SoulName(RE::SOUL_LEVEL a_l)
		{
			switch (a_l) {
			case RE::SOUL_LEVEL::kPetty: return UI::Tr("Petty", "Ничтожная");
			case RE::SOUL_LEVEL::kLesser: return UI::Tr("Lesser", "Малая");
			case RE::SOUL_LEVEL::kCommon: return UI::Tr("Common", "Обычная");
			case RE::SOUL_LEVEL::kGreater: return UI::Tr("Greater", "Большая");
			case RE::SOUL_LEVEL::kGrand: return UI::Tr("Grand", "Великая");
			default: return nullptr;
			}
		}

		// The book's page, a few frames after it was used (EquipObject is queued): only if the engine raised
		// none, the book is still there, not held in the hands (the Elder Scroll), has text, and no other
		// window (a script's message box, a mod's menu) came up meanwhile.
		// the spell tome after its read: the engine's queued Use has landed by now (see Use)
		void SpendTomeLater(RE::FormID a_id, std::uint32_t a_sig, int a_heldBefore)
		{
			// by time, not by re-queueing: a task queued from a task may run in the same pass
			std::thread([a_id, a_sig, a_heldBefore]() {
				std::this_thread::sleep_for(std::chrono::milliseconds(300));
				Core::QueueMainTask([a_id, a_sig, a_heldBefore]() {
				auto*      p = RE::PlayerCharacter::GetSingleton();
				if (!p) return;
				const auto l = FindLive(p, a_id, a_sig);
				auto*      b = l.obj ? l.obj->As<RE::TESObjectBOOK>() : nullptr;
				if (!b || l.count <= 0 || l.count != a_heldBefore) return;  // taken already (or handed back)
				auto* sp = b->GetSpell();
				if (!sp || !p->HasSpell(sp)) return;
				p->RemoveItem(b, 1, RE::ITEM_REMOVE_REASON::kRemove, l.extra, nullptr);
				logger::info("[Inventory] spell tome {:08X} spent (the engine left it).", a_id);
				InventoryModel::GetSingleton()->MarkDirty();
				});
			}).detach();
		}

		void BookPageAfterUse(RE::FormID a_id, std::uint32_t a_sig, int a_frames)
		{
			Core::QueueMainTask([a_id, a_sig, a_frames]() {
				if (a_frames > 0) {
					BookPageAfterUse(a_id, a_sig, a_frames - 1);
					return;
				}
				auto* ui = RE::UI::GetSingleton();
				auto* p = RE::PlayerCharacter::GetSingleton();
				if (!ui || !p || ui->IsMenuOpen(RE::BookMenu::MENU_NAME)) return;
				if (ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME) || ui->GameIsPaused()) {
					logger::info("[Inventory] book {:08X}: another window came up on use - no page.", a_id);
					return;
				}
				const auto l = FindLive(p, a_id, a_sig);
				auto*      b = l.obj ? l.obj->As<RE::TESObjectBOOK>() : nullptr;
				if (!b || l.count <= 0 || l.worn || l.wornLeft) return;
				RE::BSString text;
				b->GetDescription(text, b);
				if (!text.c_str() || !*text.c_str()) {
					logger::info("[Inventory] book {:08X} has no text: its use was all of it.", a_id);
					return;
				}
				RE::NiMatrix3 rot{};
				rot.SetEulerAnglesXYZ(-0.05f, -0.05f, 1.50f);
				RE::BookMenu::OpenMenuFromBaseForm(b, l.extra, RE::NiPoint3{}, rot, 1.0f, true);
			});
		}
	}

	namespace detail
	{
		LiveEntry FindLive(RE::PlayerCharacter* a_player, RE::FormID a_id, std::uint32_t a_sig)
		{
			LiveEntry out{};
			if (!a_player) return out;
			auto inv = a_player->GetInventory([a_id](RE::TESBoundObject& a_o) { return a_o.GetFormID() == a_id; });
			for (auto& [obj, data] : inv) {
				out.obj = obj;
				out.count = data.first;
				if (auto* entry = data.second.get(); entry) {
					// only the lists of this copy; the plain copy's count is what the others leave
					std::int32_t others = 0;
					if (entry->extraLists) {
						RE::ExtraDataList* worn = nullptr;
						for (auto* xl : *entry->extraLists) {
							if (!xl) continue;
							const std::uint32_t s = InstanceSig(xl);
							if (s != a_sig) {
								if (s != 0) others += std::max(1, xl->GetCount());
								continue;
							}
							if (a_sig != 0 && !out.extra) out.count = 0;
							if (a_sig != 0) out.count += std::max(1, xl->GetCount());
							if (xl->HasType(RE::ExtraDataType::kWorn)) out.worn = true;
							if (xl->HasType(RE::ExtraDataType::kWornLeft)) out.wornLeft = true;
							if (!out.extra) out.extra = xl;
							if (xl->HasType(RE::ExtraDataType::kWorn) && !out.extraRight) out.extraRight = xl;
							if (xl->HasType(RE::ExtraDataType::kWornLeft) && !out.extraLeft) out.extraLeft = xl;
							if (xl->HasType(RE::ExtraDataType::kWorn) || xl->HasType(RE::ExtraDataType::kWornLeft)) {
								if (!worn) worn = xl;
							} else if (!out.freeExtra) {
								out.freeExtra = xl;
							}
						}
						if (worn) out.extra = worn;
					}
					if (a_sig == 0) out.count = std::max(0, data.first - others);
					else if (!out.extra) out.count = 0;  // that copy is gone
				}
				break;
			}
			return out;
		}

		std::int32_t RemoveCopies(RE::PlayerCharacter* a_player, RE::FormID a_id, std::uint32_t a_sig, std::int32_t a_count, RE::ITEM_REMOVE_REASON a_why,
			RE::TESObjectREFR* a_to, bool a_worn)
		{
			std::int32_t moved = 0;
			while (a_player && moved < a_count) {
				// looked at anew each time: a removal runs game code and may free the lists
				enum Rank : int { kFree, kLoose, kFavourite, kWorn, kNothing };
				RE::TESBoundObject* obj = nullptr;
				RE::ExtraDataList*  pick = nullptr;
				std::int32_t        have = 0;
				int                 rank = kNothing;
				auto inv = a_player->GetInventory([a_id](RE::TESBoundObject& a_o) { return a_o.GetFormID() == a_id; });
				if (!inv.empty()) {
					auto& [o, data] = *inv.begin();
					obj = o;
					std::int32_t loose = data.first;
					if (auto* entry = data.second.get(); entry && entry->extraLists) {
						for (auto* xl : *entry->extraLists) {
							if (!xl) continue;
							const std::int32_t c = std::max(1, xl->GetCount());
							loose -= c;
							if (InstanceSig(xl) != a_sig) continue;
							const int r = xl->HasType(RE::ExtraDataType::kWorn) || xl->HasType(RE::ExtraDataType::kWornLeft) ? kWorn
							              : xl->HasType(RE::ExtraDataType::kHotkey)                                          ? kFavourite
							                                                                                                 : kFree;
							if (r >= rank || (r == kWorn && !a_worn)) continue;
							rank = r;
							pick = xl;
							have = c;
						}
					}
					if (a_sig == 0 && loose > 0 && rank > kLoose) {
						rank = kLoose;
						pick = nullptr;
						have = loose;
					}
				}
				if (rank == kNothing) break;
				const std::int32_t n = std::min(a_count - moved, have);
				a_player->RemoveItem(obj, n, a_why, pick, a_to);
				moved += n;
			}
			return moved;
		}

		std::int32_t CopyValue(RE::TESBoundObject* a_obj, RE::ExtraDataList* a_xl)
		{
			if (!a_obj) return 0;
			if (!a_xl || InstanceSig(a_xl) == 0) return a_obj->GetGoldValue();
			RE::InventoryEntryData one(a_obj, 1);
			one.AddExtraList(a_xl);
			return one.GetValue();
		}
	}

	std::uint32_t InstanceSig(RE::ExtraDataList* a_xl)
	{
		if (!a_xl) return 0;
		std::uint32_t h = 2166136261u;
		bool          any = false;
		auto mix = [&](std::uint32_t a_v) {
			for (int i = 0; i < 4; ++i) {
				h = (h ^ ((a_v >> (i * 8)) & 0xFF)) * 16777619u;
			}
			any = true;
		};
		if (const auto* x = a_xl->GetByType<RE::ExtraEnchantment>(); x && x->enchantment) mix(x->enchantment->GetFormID());
		if (const auto* x = a_xl->GetByType<RE::ExtraHealth>(); x && std::fabs(x->health - 1.0f) > 0.001f) mix(std::bit_cast<std::uint32_t>(x->health));
		if (const auto* x = a_xl->GetByType<RE::ExtraTextDisplayData>(); x && x->displayName.c_str() && *x->displayName.c_str()) {
			for (const char* c = x->displayName.c_str(); *c; ++c) mix(static_cast<unsigned char>(*c));
		}
		if (const auto* x = a_xl->GetByType<RE::ExtraSoul>(); x && x->GetContainedSoul() != RE::SOUL_LEVEL::kNone) mix(0x50000u | static_cast<std::uint32_t>(x->GetContainedSoul()));
		if (const auto* x = a_xl->GetByType<RE::ExtraPoison>(); x && x->poison) mix(x->poison->GetFormID());
		if (!any) return 0;
		return h ? h : 1u;
	}

	// The copies of one inventory entry: the plain ones first, then each kind of special copy.
	std::vector<ItemGroup> SplitEntry(RE::InventoryEntryData* a_entry, std::int32_t a_total)
	{
		std::vector<ItemGroup> out(1);
		out[0].count = a_total;
		if (!a_entry || !a_entry->extraLists) return out;
		for (auto* xl : *a_entry->extraLists) {
			if (!xl) continue;
			const std::uint32_t s = InstanceSig(xl);
			const std::int32_t  c = std::max(1, xl->GetCount());
			ItemGroup*          g = &out[0];
			if (s != 0) {
				auto it = std::ranges::find(out, s, &ItemGroup::sig);
				if (it == out.end()) {
					out.push_back({ s, xl });
					it = out.end() - 1;
				}
				g = &*it;
				g->count += c;
				out[0].count -= c;
			} else if (!g->rep) {
				g->rep = xl;
			}
			const bool w = xl->HasType(RE::ExtraDataType::kWorn);
			const bool wl = xl->HasType(RE::ExtraDataType::kWornLeft);
			if (w) g->worn = true;
			if (wl) g->wornLeft = true;
			if ((w || wl) && !g->wornXl) g->wornXl = xl;
			if (w || wl) g->wornCount += c * ((w && wl) ? 2 : 1);
			if (xl->HasType(RE::ExtraDataType::kHotkey)) g->favorite = true;
		}
		out[0].count = std::max(0, out[0].count);
		std::erase_if(out, [](const ItemGroup& a_g) { return a_g.count <= 0 && !a_g.worn && !a_g.wornLeft; });
		return out;
	}

	class InventoryModel::ContainerSink : public RE::BSTEventSink<RE::TESContainerChangedEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
		{
			if (!a_event) return RE::BSEventNotifyControl::kContinue;
			auto* model = InventoryModel::GetSingleton();
			if (a_event->oldContainer == 0x14 || a_event->newContainer == 0x14) model->MarkDirty();
			if (const auto c = model->ContainerRefId(); c && (a_event->oldContainer == c || a_event->newContainer == c)) {
				model->MarkContainerDirty();
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	InventoryModel* InventoryModel::GetSingleton()
	{
		static InventoryModel instance;
		return &instance;
	}

	void InventoryModel::Install()
	{
		static ContainerSink s_sink;
		if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton(); holder) {
			holder->AddEventSink<RE::TESContainerChangedEvent>(&s_sink);
		}
	}

	const char* InventoryModel::CategoryName(InvCategory a_cat)
	{
		switch (a_cat) {
		case InvCategory::All: return UI::Tr("All", "Всё");
		case InvCategory::Weapons: return UI::Tr("Weapons", "Оружие");
		case InvCategory::Armor: return UI::Tr("Armor", "Броня");
		case InvCategory::Clothing: return UI::Tr("Clothing", "Одежда");
		case InvCategory::Jewelry: return UI::Tr("Jewelry", "Украшения");
		case InvCategory::Potions: return UI::Tr("Potions", "Зелья");
		case InvCategory::Food: return UI::Tr("Food", "Еда");
		case InvCategory::Ingredients: return UI::Tr("Ingredients", "Ингредиенты");
		case InvCategory::Books: return UI::Tr("Books", "Книги");
		case InvCategory::Scrolls: return UI::Tr("Scrolls", "Свитки");
		case InvCategory::SoulGems: return UI::Tr("Soul Gems", "Камни душ");
		case InvCategory::Ammo: return UI::Tr("Ammo", "Боеприпасы");
		case InvCategory::Keys: return UI::Tr("Keys", "Ключи");
		case InvCategory::Misc: return UI::Tr("Misc", "Разное");
		default: return "?";
		}
	}

	const char* InventoryModel::SortName(InvSort a_sort)
	{
		switch (a_sort) {
		case InvSort::Default: return UI::Tr("Type", "Тип");
		case InvSort::Name: return UI::Tr("Name", "Название");
		case InvSort::Value: return UI::Tr("Value", "Цена");
		case InvSort::Weight: return UI::Tr("Weight", "Вес");
		case InvSort::ValuePerWeight: return UI::Tr("Value / Weight", "Цена / вес");
		case InvSort::Rating: return UI::Tr("Damage / Armor", "Урон / броня");
		case InvSort::Newest: return UI::Tr("Newest", "Новые");
		case InvSort::Manual: return UI::Tr("My order (drag in the bag)", "Свой порядок (тащите в сумке)");
		default: return "?";
		}
	}

	bool InventoryModel::Matches(const InvItem& a_item, InvCategory a_cat)
	{
		return a_cat == InvCategory::All || a_item.category == a_cat;
	}

	void InventoryModel::Sort(std::vector<const InvItem*>& a_items, InvSort a_sort, bool a_desc)
	{
		auto byName = [](const InvItem* a, const InvItem* b) { return a->nameLower < b->nameLower; };
		auto key = [a_sort](const InvItem* a) -> float {
			switch (a_sort) {
			case InvSort::Value: return static_cast<float>(a->value);
			case InvSort::Weight: return a->weight;
			case InvSort::ValuePerWeight: return a->weight > 0.001f ? a->value / a->weight : static_cast<float>(a->value) * 1000.0f;
			case InvSort::Rating: return a->rating;
			case InvSort::Newest: return static_cast<float>(a->firstSeen);
			default: return 0.0f;
			}
		};
		std::ranges::stable_sort(a_items, [&](const InvItem* a, const InvItem* b) {
			if (a_sort == InvSort::Default) {
				if (a->worn != b->worn) return a->worn;
				if (a->category != b->category) return a->category < b->category;
				return byName(a, b);
			}
			if (a_sort == InvSort::Name) return a_desc ? byName(b, a) : byName(a, b);
			const float ka = key(a), kb = key(b);
			if (ka != kb) return a_desc ? ka > kb : ka < kb;
			return byName(a, b);
		});
	}

	void InventoryModel::BuildItem(RE::TESBoundObject* a_obj, std::int32_t a_count, RE::InventoryEntryData* a_entry, InvItem& a_out, bool a_trackNew,
		const ItemGroup* a_group)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		a_out.obj = a_obj;
		a_out.formId = a_obj->GetFormID();
		a_out.sig = a_group ? a_group->sig : 0;
		a_out.key = MakeItemKey(a_out.formId, a_out.sig);
		a_out.count = a_count;
		a_out.icon = HUD::ClassifyFormIcon(a_obj);
		a_out.weight = std::max(0.0f, a_obj->GetWeight());  // -1: no weight of its own (arrows without Survival)

		if (a_entry && a_group) {
			// one copy: everything read from its own lists
			auto* rep = a_group->rep;
			const char* dn = rep ? rep->GetDisplayName(a_obj) : nullptr;
			a_out.name = (dn && *dn) ? dn : FormUtils::GetDisplayName(a_obj);
			RE::EnchantmentItem* ench = nullptr;
			float                maxCharge = 0.0f;
			if (auto* ef = a_obj->As<RE::TESEnchantableForm>(); ef && ef->formEnchanting) {
				ench = ef->formEnchanting;
				maxCharge = static_cast<float>(ef->amountofEnchantment);
			}
			if (rep) {
				if (const auto* xe = rep->GetByType<RE::ExtraEnchantment>(); xe && xe->enchantment) {
					ench = xe->enchantment;
					maxCharge = static_cast<float>(xe->charge);
					a_out.customEnchant = true;
				}
			}
			a_out.enchanted = ench != nullptr;
			if (ench) a_out.effectText = DescribeMagicItem(ench);
			if (ench && maxCharge > 0.0f && a_obj->IsWeapon()) {
				const auto* xc = rep ? rep->GetByType<RE::ExtraCharge>() : nullptr;
				a_out.chargePct = std::clamp((xc ? xc->charge : maxCharge) / maxCharge * 100.0f, 0.0f, 100.0f);
			}
			a_out.value = detail::CopyValue(a_obj, rep);
			a_out.worn = a_group->worn;
			a_out.wornLeft = a_group->wornLeft;
			a_out.wornCount = a_group->wornCount;
			a_out.extra = a_group->wornXl ? a_group->wornXl : rep;
			a_out.favorite = a_group->favorite;
			a_out.quest = a_entry->IsQuestObject();
			a_out.poisoned = rep && rep->HasType(RE::ExtraDataType::kPoison);
			auto* owner = rep ? rep->GetOwner() : nullptr;
			a_out.hasOwner = owner != nullptr;
			a_out.ownedByPlayer = owner && player && a_entry->IsOwnedBy(player, owner, false);
			a_out.stolen = player && !a_entry->IsOwnedBy(player, owner, true);
		} else if (a_entry) {
			const char* dn = a_entry->GetDisplayName();
			a_out.name = (dn && *dn) ? dn : FormUtils::GetDisplayName(a_obj);
			a_out.value = a_entry->GetValue();
			a_out.worn = a_entry->IsWorn(false);
			a_out.wornLeft = a_entry->IsWorn(true);
			a_out.enchanted = SafeIsEnchanted(a_entry);
			a_out.quest = a_entry->IsQuestObject();
			a_out.favorite = a_entry->IsFavorited();
			a_out.poisoned = a_entry->IsPoisoned();
			a_out.stolen = player && !a_entry->IsOwnedBy(player, true);
			if (const auto charge = a_entry->GetEnchantmentCharge(); charge) {
				a_out.chargePct = static_cast<float>(*charge);
			}
			if (a_entry->extraLists) {
				RE::ExtraDataList* wornXl = nullptr;
				for (auto* xl : *a_entry->extraLists) {
					if (!xl) continue;
					if (!a_out.extra) a_out.extra = xl;
					const bool w = xl->HasType(RE::ExtraDataType::kWorn);
					const bool wl = xl->HasType(RE::ExtraDataType::kWornLeft);
					if (w || wl) {
						if (!wornXl) wornXl = xl;
						a_out.wornCount += std::max<std::int32_t>(1, xl->GetCount()) * ((w && wl) ? 2 : 1);
					}
				}
				if (wornXl) a_out.extra = wornXl;
			}
			if (auto* ench = a_entry->GetEnchantment(); ench) {
				a_out.effectText = DescribeMagicItem(ench);
			}
		} else {
			a_out.name = FormUtils::GetDisplayName(a_obj);
			a_out.value = a_obj->GetGoldValue();
		}
		if (a_out.name.empty()) a_out.name = std::format("[{:08X}]", a_out.formId);
		a_out.nameLower = FormUtils::ToLower(a_out.name);

		// the figures of this copy alone: over the whole entry the game answers for its best-tempered one
		RE::InventoryEntryData one(a_obj, a_count);
		RE::InventoryEntryData* rated = a_entry;
		if (a_entry && a_group && (a_obj->IsWeapon() || a_obj->IsArmor())) {
			one.AddExtraList(a_group->rep);
			rated = &one;
		}

		switch (a_obj->GetFormType()) {
		case RE::FormType::Weapon:
			{
				auto* weap = a_obj->As<RE::TESObjectWEAP>();
				a_out.category = InvCategory::Weapons;
				a_out.slot = a_out.wornLeft && !a_out.worn ? EquipSlotKind::LeftHand : EquipSlotKind::RightHand;
				if (weap) {
					const auto t = weap->GetWeaponType();
					a_out.twoHanded = t == RE::WEAPON_TYPE::kTwoHandSword || t == RE::WEAPON_TYPE::kTwoHandAxe ||
					                  t == RE::WEAPON_TYPE::kBow || t == RE::WEAPON_TYPE::kCrossbow;
					a_out.typeText = WeaponTypeName(t);
					a_out.rating = (player && rated) ? player->GetDamage(rated) : static_cast<float>(weap->GetAttackDamage());
					a_out.speed = weap->weaponData.speed;
					a_out.reach = weap->weaponData.reach;
					a_out.critDamage = weap->criticalData.damage;
					a_out.stagger = weap->weaponData.staggerValue;
					a_out.skillName = AVName(weap->weaponData.skill.get());
					if (a_out.effectText.empty() && weap->formEnchanting) a_out.effectText = DescribeMagicItem(weap->formEnchanting);
				}
				break;
			}
		case RE::FormType::Armor:
			{
				auto* armo = a_obj->As<RE::TESObjectARMO>();
				if (!armo) break;
				const auto mask = armo->GetSlotMask();
				if (mask.any(Slot::kAmulet)) {
					a_out.category = InvCategory::Jewelry;
					a_out.slot = EquipSlotKind::Amulet;
				} else if (mask.any(Slot::kRing)) {
					a_out.category = InvCategory::Jewelry;
					a_out.slot = EquipSlotKind::Ring;
				} else if (mask.any(Slot::kCirclet) && !mask.any(Slot::kHead, Slot::kHair)) {
					a_out.category = InvCategory::Jewelry;
					a_out.slot = EquipSlotKind::Circlet;
				} else {
					a_out.category = armo->IsClothing() ? InvCategory::Clothing : InvCategory::Armor;
					if (armo->IsShield() || mask.any(Slot::kShield)) a_out.slot = EquipSlotKind::Shield;
					else if (mask.any(Slot::kBody)) a_out.slot = EquipSlotKind::Body;
					else if (mask.any(Slot::kHead, Slot::kHair, Slot::kLongHair, Slot::kCirclet)) a_out.slot = EquipSlotKind::Head;
					else if (mask.any(Slot::kHands, Slot::kForearms)) a_out.slot = EquipSlotKind::Hands;
					else if (mask.any(Slot::kFeet, Slot::kCalves)) a_out.slot = EquipSlotKind::Feet;
				}
				a_out.slotMask = mask.underlying();
				a_out.extraSlot = a_out.slot == EquipSlotKind::None;
				a_out.heavyArmor = armo->IsHeavyArmor();
				a_out.rating = (player && rated) ? player->GetArmorValue(rated) : armo->GetArmorRating();
				a_out.typeText = armo->IsClothing() ? UI::Tr("Clothing", "Одежда")
				                 : armo->IsHeavyArmor() ? UI::Tr("Heavy Armor", "Тяжёлая броня")
				                                        : UI::Tr("Light Armor", "Лёгкая броня");
				if (a_out.effectText.empty() && armo->formEnchanting) a_out.effectText = DescribeMagicItem(armo->formEnchanting);
				break;
			}
		case RE::FormType::AlchemyItem:
			{
				auto* alch = a_obj->As<RE::AlchemyItem>();
				a_out.category = (alch && alch->IsFood()) ? InvCategory::Food : InvCategory::Potions;
				a_out.typeText = (alch && alch->IsFood()) ? UI::Tr("Food", "Еда")
				                 : (alch && alch->IsPoison()) ? UI::Tr("Poison", "Яд")
				                                              : UI::Tr("Potion", "Зелье");
				if (alch) a_out.effectText = DescribeMagicItem(alch);
				break;
			}
		case RE::FormType::Ingredient:
			{
				auto* ingr = a_obj->As<RE::IngredientItem>();
				a_out.category = InvCategory::Ingredients;
				a_out.typeText = UI::Tr("Ingredient", "Ингредиент");
				if (ingr) {
					a_out.effectText = DescribeMagicItem(ingr, ingr->gamedata.knownEffectFlags);
					int unknown = 0;
					for (std::size_t i = 0; i < ingr->effects.size(); ++i) {
						if (ingr->effects[i] && !((ingr->gamedata.knownEffectFlags >> i) & 1)) ++unknown;
					}
					a_out.unknownEffects = unknown;
				}
				break;
			}
		case RE::FormType::Book:
			a_out.category = InvCategory::Books;
			a_out.typeText = UI::Tr("Book", "Книга");
			if (auto* book = a_obj->As<RE::TESObjectBOOK>()) {
				a_out.bookRead = book->IsRead() ? 1 : 0;
				if (book->TeachesSpell()) {
					if (auto* sp = book->GetSpell()) {
						a_out.typeText = UI::Tr("Spell tome", "Книга заклинания");
						a_out.bookSpell = sp->GetName() ? sp->GetName() : "";
						a_out.spellKnown = player && player->HasSpell(sp);
						auto info = std::make_shared<MagicEntry>();
						info->name = a_out.bookSpell;
						MagicModel::DescribeSpell(sp, player, *info);
						a_out.bookSpellInfo = std::move(info);
					}
				} else if (book->TeachesSkill()) {
					a_out.typeText = UI::Tr("Skill book", "Учебник");
					a_out.skillName = AVName(book->GetSkill());
				}
			}
			break;
		case RE::FormType::Scroll:
			a_out.category = InvCategory::Scrolls;
			a_out.typeText = UI::Tr("Scroll", "Свиток");
			if (auto* sc = a_obj->As<RE::ScrollItem>(); sc) a_out.effectText = DescribeMagicItem(sc);
			break;
		case RE::FormType::SoulGem:
			{
				a_out.category = InvCategory::SoulGems;
				auto  lvl = RE::SOUL_LEVEL::kNone;
				if (auto* gem = a_obj->As<RE::TESSoulGem>()) lvl = gem->GetContainedSoul();
				if (a_group && a_group->rep) {
					if (const auto* xs = a_group->rep->GetByType<RE::ExtraSoul>()) lvl = xs->GetContainedSoul();
				}
				const char* soul = SoulName(lvl);
				a_out.typeText = soul ? std::format("{}: {}", UI::Tr("Soul gem", "Камень душ"), soul) : std::string(UI::Tr("Soul gem: empty", "Камень душ: пустой"));
				if (soul) a_out.name += std::format(" ({})", soul);
				a_out.rating = static_cast<float>(lvl);
				break;
			}
		case RE::FormType::Ammo:
			a_out.category = InvCategory::Ammo;
			a_out.slot = EquipSlotKind::Ammo;
			a_out.typeText = UI::Tr("Ammunition", "Боеприпасы");
			if (auto* ammo = a_obj->As<RE::TESAmmo>(); ammo) a_out.rating = ammo->GetRuntimeData().data.damage;
			break;
		case RE::FormType::Light:
			a_out.category = InvCategory::Misc;
			a_out.extraSlot = true;
			a_out.typeText = UI::Tr("Torch", "Факел");
			break;
		case RE::FormType::KeyMaster:
			a_out.category = InvCategory::Keys;
			a_out.typeText = UI::Tr("Key", "Ключ");
			break;
		default:
			a_out.category = InvCategory::Misc;
			a_out.typeText = UI::Tr("Misc", "Разное");
			break;
		}

		// the finer details: the poison on the blade, whom it was taken from, the hits the charge has left, the file
		{
			RE::ExtraDataList* xl = a_group && a_group->rep ? a_group->rep : a_out.extra;
			if (xl) {
				if (const auto* xp = xl->GetByType<RE::ExtraPoison>(); xp && xp->poison) {
					a_out.poisonName = xp->poison->GetName() ? xp->poison->GetName() : "";
					a_out.poisonCharges = static_cast<std::int32_t>(xp->count);
					a_out.poisoned = true;
				}
				if (auto* ow = xl->GetOwner(); ow && ow != player) {
					if (const char* n = ow->GetName(); n && *n) a_out.ownerName = n;
				}
			}
			if (a_out.chargePct >= 0.0f && player) {
				RE::EnchantmentItem* ench = nullptr;
				float                maxC = 0.0f;
				if (auto* ef = a_obj->As<RE::TESEnchantableForm>(); ef && ef->formEnchanting) {
					ench = ef->formEnchanting;
					maxC = static_cast<float>(ef->amountofEnchantment);
				}
				if (xl) {
					if (const auto* xe = xl->GetByType<RE::ExtraEnchantment>(); xe && xe->enchantment) {
						ench = xe->enchantment;
						maxC = static_cast<float>(xe->charge);
					}
				}
				if (ench && maxC > 0.0f) {
					const float cost = ench->CalculateMagickaCost(player);
					if (cost > 0.01f) a_out.chargeUses = static_cast<std::int32_t>(std::floor(maxC * a_out.chargePct / 100.0f / cost));
				}
			}
			if (const auto* f = a_obj->GetFile(0)) a_out.plugin = std::string(f->GetFilename());
		}

		// the item's own text (mods' descriptions too, through the game's GetDescription)
		if (a_out.description.empty()) {
			auto d = FormUtils::ItemDescription(a_obj);
			if (!d.empty() && d != a_out.effectText) a_out.description = std::move(d);
		}

		a_out.wornCount = std::min(a_out.wornCount, a_out.count);
		if (a_out.category == InvCategory::Ammo && (a_out.worn || a_out.wornLeft)) a_out.wornCount = a_out.count;  // the whole stack is nocked
		if (!a_trackNew) return;

		// "New" = first seen during this session after the first snapshot.
		if (const auto it = seen_.find(a_out.key); it != seen_.end()) {
			a_out.firstSeen = it->second;
		} else {
			a_out.firstSeen = ++seenStamp_;
			seen_.emplace(a_out.key, a_out.firstSeen);
			if (seenPrimed_) newIds_.insert(a_out.key);
		}
		a_out.isNew = seenPrimed_ && newIds_.contains(a_out.key);
	}

	const InvSnapshot& InventoryModel::Refresh(bool a_force)
	{
		const auto& cont_ = contPub_.Get();
		if (!a_force && !dirty_.exchange(false, std::memory_order_acq_rel)) return snapPub_.Get();
		dirty_.store(false, std::memory_order_release);

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) return snapPub_.Get();

		InvSnapshot next;
		next.revision = snapPub_.Get().revision + 1;
		auto inv = player->GetInventory();
		next.items.reserve(inv.size());
		for (auto& [obj, data] : inv) {
			if (!obj || data.first <= 0) continue;
			if (obj->GetFormID() == kGoldId) {
				next.gold = data.first;
				continue;
			}
			if (!obj->GetPlayable()) continue;
			const char* nm = obj->GetName();
			if (!nm || !*nm) continue;
			for (const auto& g : SplitEntry(data.second.get(), data.first)) {
				InvItem item;
				BuildItem(obj, g.count, data.second.get(), item, true, &g);
				++next.categoryCounts[static_cast<std::size_t>(item.category)];
				next.items.push_back(std::move(item));
			}
		}
		{
			auto* lo = Loadouts::GetSingleton();
			auto* qs = QuickSlots::GetSingleton();
			for (auto& it : next.items) {
				if (it.category == InvCategory::Ammo) continue;
				// a stack on a quick slot lives there (the whole stack, as arrows in the quiver)
				if (qs->Holds(it.formId)) {
					it.reserved = std::max(0, it.count - it.wornCount);
					continue;
				}
				it.reserved = std::clamp(lo->Reserved(it.formId, it.sig), 0, std::max(0, it.count - it.wornCount));
			}
		}
		if (cont_.barter) FillBarterPrices(next.items, false);
		next.categoryCounts[0] = static_cast<int>(next.items.size());
		seenPrimed_ = true;
		{
			std::uint32_t seenMask = 0;
			for (const auto& it : next.items) {
				if (!(it.worn || it.wornLeft) || !it.slotMask) continue;
				if (seenMask & it.slotMask) {
					logger::warn("[Inventory] worn pieces overlap on body slots (mask {:08X}): '{}'.", seenMask & it.slotMask, it.name);
				}
				seenMask |= it.slotMask;
			}
		}

		if (const auto* av = player->AsActorValueOwner(); av) {
			next.carry = player->GetWeightInContainer();  // counted now: the actor value stands still while the game is paused
			next.health = av->GetActorValue(RE::ActorValue::kHealth);
			next.magicka = av->GetActorValue(RE::ActorValue::kMagicka);
			next.stamina = av->GetActorValue(RE::ActorValue::kStamina);
		}
		next.carryMax = player->GetActorValueMax(RE::ActorValue::kCarryWeight);
		next.healthMax = player->GetActorValueMax(RE::ActorValue::kHealth);
		next.magickaMax = player->GetActorValueMax(RE::ActorValue::kMagicka);
		next.staminaMax = player->GetActorValueMax(RE::ActorValue::kStamina);
		for (const auto& it : next.items) {
			if (!it.worn && !it.wornLeft) continue;
			if (it.category == InvCategory::Armor || it.category == InvCategory::Clothing) next.armorRating += it.rating;
			if (it.category == InvCategory::Weapons && it.worn) next.damageRight = std::max(next.damageRight, it.rating);
			if (it.category == InvCategory::Weapons && it.wornLeft) next.damageLeft = std::max(next.damageLeft, it.rating);
		}
		// The game's own armor rating (skills and perks included) when it is available.
		if (const auto* av = player->AsActorValueOwner(); av) {
			const float dr = av->GetActorValue(RE::ActorValue::kDamageResist);
			if (dr > 0.0f) next.armorRating = dr;
		}
		if (const char* nm = player->GetName(); nm && *nm) next.playerName = nm;
		if (const auto* race = player->GetRace(); race && race->GetName()) next.raceName = race->GetName();
		next.level = player->GetLevel();
		if (const auto* skills = player->GetPlayerRuntimeData().skills; skills && skills->data) {
			const auto& d = *skills->data;
			if (d.levelThreshold > 0.0f) next.levelProgress = std::clamp(d.xp / d.levelThreshold, 0.0f, 1.0f);
			next.xp = d.xp;
			next.xpNext = d.levelThreshold;
			// the 18 skills: their names as the game has them, the level now (buffs) and by itself, the way to the next
			const auto* avo = player->AsActorValueOwner();
			for (std::uint32_t i = 0; i < RE::PlayerCharacter::PlayerSkills::Data::Skill::kTotal; ++i) {
				const auto av = static_cast<RE::ActorValue>(static_cast<std::uint32_t>(RE::ActorValue::kOneHanded) + i);
				InvSnapshot::Skill s;
				s.name = AVName(av);
				if (avo) {
					s.level = avo->GetActorValue(av);
					s.base = avo->GetBaseActorValue(av);
				}
				const auto& sd = d.skills[i];
				s.progress = sd.levelThreshold > 0.0f ? std::clamp(sd.xp / sd.levelThreshold, 0.0f, 1.0f) : 0.0f;
				s.legendary = d.legendaryLevels[i];
				next.skills.push_back(std::move(s));
			}
		}
		if (const auto* av = player->AsActorValueOwner(); av) {
			using AV = RE::ActorValue;
			const AV res[] = { AV::kResistMagic, AV::kResistFire, AV::kResistFrost, AV::kResistShock, AV::kPoisonResist, AV::kResistDisease };
			for (int i = 0; i < 6; ++i) next.resist[i] = av->GetActorValue(res[i]);
			const AV rate[] = { AV::kHealRate, AV::kMagickaRate, AV::kStaminaRate };
			const AV mult[] = { AV::kHealRateMult, AV::kMagickaRateMult, AV::kStaminaRateMult };
			for (int i = 0; i < 3; ++i) next.regen[i] = av->GetActorValue(rate[i]) * av->GetActorValue(mult[i]) / 100.0f;
			next.dragonSouls = static_cast<std::int32_t>(av->GetActorValue(AV::kDragonSouls));
			next.speedMult = av->GetActorValue(AV::kSpeedMult);
			const float ws = av->GetActorValue(AV::kWeaponSpeedMult);
			next.weaponSpeed = ws > 0.0f ? ws : 1.0f;
			next.critChance = av->GetActorValue(AV::kCriticalChance);
		}
		next.perkPoints = player->GetGameStatsData().perkCount;
		// abilities given to the player (the standing stone, rewards, diseases...): the ones the game shows
		for (auto* sp : player->GetActorRuntimeData().addedSpells) {
			if (!sp || sp->GetSpellType() != RE::MagicSystem::SpellType::kAbility) continue;
			const char* n = sp->GetName();
			if (!n || !*n) continue;
			const bool shown = std::ranges::any_of(sp->effects, [](const RE::Effect* e) {
				return e && e->baseEffect && !e->baseEffect->data.flags.any(RE::EffectSetting::EffectSettingData::Flag::kHideInUI);
			});
			if (shown) next.abilities.emplace_back(n);
		}
		// the gold on the player's head, hold by hold
		for (const auto& [fac, cg] : player->GetCrimeValue().crimeGoldMap) {
			const auto g = static_cast<std::int32_t>(cg.violentCur + cg.nonViolentCur);
			if (g <= 0 || !fac) continue;
			const char* n = fac->GetName();
			next.bounties.emplace_back(n && *n ? n : std::format("{:08X}", fac->GetFormID()), g);
		}
		std::ranges::sort(next.bounties, [](const auto& a, const auto& b) { return a.second > b.second; });
		snapPub_.Set(std::move(next));
		return snapPub_.Get();
	}

	void InventoryModel::ResetSession()
	{
		seen_.clear();
		newIds_.clear();
		seenStamp_ = 0;
		seenPrimed_ = false;
		InvSnapshot empty;
		empty.revision = snapPub_.Get().revision + 1;  // never reused: the window keeps pointers per revision
		snapPub_.Set(std::move(empty));
		SetContainer(nullptr);
		MarkDirty();
	}

	void InventoryModel::ClearNewFlags()
	{
		newIds_.clear();
		InvSnapshot c = snapPub_.Get();
		for (auto& it : c.items) it.isNew = false;
		++c.revision;  // a new snapshot: the window's pointers into the old one must go
		snapPub_.Set(std::move(c));
	}

	const InvItem* InventoryModel::EquippedIn(EquipSlotKind a_slot) const
	{
		const auto& snap_ = snapPub_.Get();
		for (const auto& it : snap_.items) {
			if (it.slot == EquipSlotKind::None) continue;
			if (a_slot == EquipSlotKind::LeftHand) {
				if (it.wornLeft && (it.category == InvCategory::Weapons)) return &it;
				continue;
			}
		}
		if (a_slot == EquipSlotKind::LeftHand) {
			// no weapon there: a torch is held in the left hand
			for (const auto& it : snap_.items) {
				if ((it.worn || it.wornLeft) && it.obj && it.obj->Is(RE::FormType::Light)) return &it;
			}
			return nullptr;
		}
		for (const auto& it : snap_.items) {
			if (it.slot == EquipSlotKind::None) continue;
			if (a_slot == EquipSlotKind::RightHand) {
				if (it.worn && it.category == InvCategory::Weapons) return &it;
				continue;
			}
			if (it.slot == a_slot && (it.worn || it.wornLeft)) return &it;
		}
		return nullptr;
	}

	std::vector<const InvItem*> InventoryModel::ExtraWorn() const
	{
		const auto& snap_ = snapPub_.Get();
		std::vector<const InvItem*> out;
		for (const auto& it : snap_.items) {
			if (!(it.worn || it.wornLeft)) continue;
			if (it.category == InvCategory::Weapons || it.category == InvCategory::Ammo) continue;
			if (it.extraSlot || (it.slot != EquipSlotKind::None && EquippedIn(it.slot) != &it)) out.push_back(&it);
		}
		return out;
	}

	void InventoryModel::RunAfterClose(std::function<void()> a_fn)
	{
		std::scoped_lock lk(g_afterCloseLock);
		g_afterClose = std::move(a_fn);
	}

	std::function<void()> InventoryModel::TakeAfterClose()
	{
		std::scoped_lock lk(g_afterCloseLock);
		return std::exchange(g_afterClose, nullptr);
	}

	const InvItem* InventoryModel::CompareTarget(const InvItem& a_item) const
	{
		const auto& snap_ = snapPub_.Get();
		if (a_item.worn || a_item.wornLeft) return nullptr;
		if (a_item.category == InvCategory::Weapons) return EquippedIn(EquipSlotKind::RightHand);
		if (a_item.slotMask) {
			// the worn piece that would come off: it shares a body slot
			for (const auto& it : snap_.items) {
				if ((it.worn || it.wornLeft) && (it.slotMask & a_item.slotMask)) return &it;
			}
			return nullptr;
		}
		if (a_item.slot == EquipSlotKind::None) return nullptr;
		return EquippedIn(a_item.slot);
	}

	std::vector<const InvItem*> InventoryModel::CompareTargets(const InvItem& a_item) const
	{
		const auto& snap_ = snapPub_.Get();
		std::vector<const InvItem*> out;
		if (a_item.worn || a_item.wornLeft) return out;
		auto add = [&](const InvItem* a_i) {
			if (a_i && std::ranges::find(out, a_i) == out.end()) out.push_back(a_i);
		};
		if (a_item.category == InvCategory::Weapons) {
			add(EquippedIn(EquipSlotKind::RightHand));
			if (a_item.twoHanded) {
				add(EquippedIn(EquipSlotKind::LeftHand));
				add(EquippedIn(EquipSlotKind::Shield));
			}
			return out;
		}
		if (a_item.slotMask) {
			for (const auto& it : snap_.items) {
				if ((it.worn || it.wornLeft) && (it.slotMask & a_item.slotMask)) add(&it);
			}
			// a shield also replaces a weapon in the left hand
			if (a_item.slot == EquipSlotKind::Shield) {
				if (const auto* l = EquippedIn(EquipSlotKind::LeftHand); l && l->category == InvCategory::Weapons) add(l);
			}
			return out;
		}
		if (a_item.slot != EquipSlotKind::None) add(EquippedIn(a_item.slot));
		return out;
	}

	void InventoryModel::Use(const InvItem& a_item, bool a_leftHand)
	{
		const RE::FormID id = a_item.formId;
		const std::uint32_t sig = a_item.sig;
		const InvCategory cat = a_item.category;
		Core::QueueMainTask([id, sig, cat, a_leftHand]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* aem = RE::ActorEquipManager::GetSingleton();
			if (!player || !aem) return;
			const auto live = FindLive(player, id, sig);
			if (!live.obj || live.count <= 0) return;

			auto* book = live.obj->As<RE::TESObjectBOOK>();
			auto* alch = live.obj->As<RE::AlchemyItem>();
			const bool tome = book && book->TeachesSpell();
			if ((cat == InvCategory::Books && !tome) || (alch && alch->IsPoison())) {
				// A book opens the book menu, a poison asks "apply to the weapon?" - vanilla menus that
				// must be on top. Close ours first and do it once it is gone.
				if (auto* q = RE::UIMessageQueue::GetSingleton()) {
					InventoryModel::RunAfterClose([id, sig]() {
						auto* p = RE::PlayerCharacter::GetSingleton();
						auto* em = RE::ActorEquipManager::GetSingleton();
						if (!p || !em) return;
						const auto l = FindLive(p, id, sig);
						if (!l.obj || l.count <= 0) return;
						if (l.obj->As<RE::TESObjectBOOK>()) {
							// Used as the vanilla inventory uses it: EquipObject raises OnEquipped, which quest
							// scripts and mods' scripted books hang off (the Elder Scroll unfurls through it);
							// it raises no page for a plain book, so the page follows (that read is OnRead,
							// skill books, notes). Measured by grid-inventory (GPL-3), GI84 / GI85.
							em->EquipObject(p, l.obj, l.extra, 1, nullptr, false, false, true, true);
							BookPageAfterUse(id, sig, 8);
						} else {
							em->EquipObject(p, l.obj, l.extra, 1, nullptr, true, false, true, false);
						}
					});
					q->AddMessage("EleriumInventoryMenu", RE::UI_MESSAGE_TYPE::kHide, nullptr);
				}
				return;
			}
			if (tome) {
				// A spell tome, the inventory stays open. Measured by grid-inventory (GPL-3, GI84 / GI85):
				// EquipObject on a book is only queued and does not teach the spell; TESObjectBOOK::Read() teaches it
				// at once but keeps the book. So both: Read() for the spell, the Use for the OnEquipped scripts
				// (quest books hang off it). A few frames later, when the spell came and nobody took the book (the
				// engine, or a script that hands one back), it is spent here.
				auto*      spell = book->GetSpell();
				const bool hadSpell = spell && player->HasSpell(spell);
				const int  heldBefore = live.count;
				const bool took = book->Read(player);
				aem->EquipObject(player, live.obj, live.extra, 1, nullptr, false, false, true, true);
				logger::info("[Inventory] spell tome {:08X}: Read={} spell {}->{}.", id, took, hadSpell, spell && player->HasSpell(spell));
				InventoryModel::GetSingleton()->MarkDirty();
				if (took && spell && !hadSpell) SpendTomeLater(id, sig, heldBefore);
				return;
			}

			const bool consumable = cat == InvCategory::Potions || cat == InvCategory::Food || cat == InvCategory::Ingredients ||
			                        cat == InvCategory::Scrolls;
			const bool wornHere = a_leftHand ? live.wornLeft : live.worn;
			if (!consumable && (wornHere || (cat != InvCategory::Weapons && (live.worn || live.wornLeft)))) {
				const RE::BGSEquipSlot* slot = cat == InvCategory::Weapons ? HandSlot(a_leftHand) : nullptr;
				RE::ExtraDataList*      xl = cat == InvCategory::Weapons ? (a_leftHand ? live.extraLeft : live.extraRight) : nullptr;
				aem->UnequipObject(player, live.obj, xl ? xl : live.extra, cat == InvCategory::Ammo ? static_cast<std::uint32_t>(live.count) : 1u, slot, false, false, true, true);
			} else {
				const RE::BGSEquipSlot* slot = cat == InvCategory::Weapons ? HandSlot(a_leftHand) : nullptr;
				const std::uint32_t count = cat == InvCategory::Ammo ? static_cast<std::uint32_t>(live.count) : 1u;
				aem->EquipObject(player, live.obj, live.freeExtra ? live.freeExtra : live.extra, count, slot, false, false, true, true);
				if (auto* armo = live.obj->As<RE::TESObjectARMO>()) UnequipOverlapping(player, armo);
			}
			InventoryModel::GetSingleton()->MarkDirty();
			InventoryModel::GetSingleton()->RequestRefreshBurst();
			PlayerPreview::GetSingleton()->OnEquipChanged();
		});
	}

	void InventoryModel::Unequip(const InvItem& a_item, EquipSlotKind a_from)
	{
		const RE::FormID id = a_item.formId;
		const std::uint32_t sig = a_item.sig;
		const bool       left = a_from == EquipSlotKind::LeftHand || (a_from == EquipSlotKind::None && a_item.wornLeft && !a_item.worn);
		const bool       weapon = a_item.category == InvCategory::Weapons;
		const bool       ammo = a_item.category == InvCategory::Ammo;
		Core::QueueMainTask([id, sig, left, weapon, ammo]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* aem = RE::ActorEquipManager::GetSingleton();
			if (!player || !aem) return;
			const auto live = FindLive(player, id, sig);
			if (!live.obj) return;
			RE::ExtraDataList* xl = weapon ? (left ? live.extraLeft : live.extraRight) : nullptr;
			aem->UnequipObject(player, live.obj, xl ? xl : live.extra, ammo ? static_cast<std::uint32_t>(std::max(1, live.count)) : 1u, weapon ? HandSlot(left) : nullptr, false, false, true, true);
			InventoryModel::GetSingleton()->MarkDirty();
			InventoryModel::GetSingleton()->RequestRefreshBurst();
			PlayerPreview::GetSingleton()->OnEquipChanged();
		});
	}

	void InventoryModel::Drop(const InvItem& a_item, std::int32_t a_count)
	{
		if (a_item.quest || a_count <= 0) return;
		const RE::FormID id = a_item.formId;
		const std::uint32_t sig = a_item.sig;
		Core::QueueMainTask([id, sig, a_count]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) return;
			const auto live = FindLive(player, id, sig);
			if (!live.obj || live.count <= 0) return;
			detail::RemoveCopies(player, id, sig, std::min(a_count, live.count), RE::ITEM_REMOVE_REASON::kDropping, nullptr);
			InventoryModel::GetSingleton()->MarkDirty();
		});
	}

	void InventoryModel::ToggleFavorite(const InvItem& a_item)
	{
		const RE::FormID id = a_item.formId;
		const std::uint32_t sig = a_item.sig;
		Core::QueueMainTask([id, sig]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) return;
			auto* changes = player->GetInventoryChanges();
			if (!changes || !changes->entryList) return;
			for (auto* entry : *changes->entryList) {
				if (!entry || !entry->object || entry->object->GetFormID() != id) continue;
				RE::ExtraDataList* xl = nullptr;
				bool               fav = false;
				if (entry->extraLists) {
					for (auto* l : *entry->extraLists) {
						if (!l || InstanceSig(l) != sig) continue;
						if (!xl) xl = l;
						if (l->HasType(RE::ExtraDataType::kHotkey)) {
							xl = l;
							fav = true;
							break;
						}
					}
				}
				if (fav) {
					changes->RemoveFavorite(entry, xl);
				} else {
					changes->SetFavorite(entry, xl);
				}
				break;
			}
			InventoryModel::GetSingleton()->MarkDirty();
		});
	}

	bool InventoryModel::CanEquipIn(const InvItem& a_item, EquipSlotKind a_slot)
	{
		if (a_slot == EquipSlotKind::None) return false;
		switch (a_item.category) {
		case InvCategory::Weapons:
			if (a_slot == EquipSlotKind::RightHand) return true;
			return a_slot == EquipSlotKind::LeftHand && !a_item.twoHanded;
		case InvCategory::Ammo:
			return a_slot == EquipSlotKind::Ammo;
		case InvCategory::Armor:
		case InvCategory::Clothing:
		case InvCategory::Jewelry:
			return a_item.slot == a_slot;
		default:
			return false;
		}
	}

	std::int32_t InventoryModel::BagCount(const InvItem& a_item, bool a_showWorn)
	{
		// copies an inactive outfit / weapon profile holds are not in the bag (they still weigh)
		if (a_showWorn) return std::max(0, a_item.count - a_item.reserved);
		return std::max(0, a_item.count - a_item.wornCount - a_item.reserved);
	}

	void InventoryModel::EquipToSlot(const InvItem& a_item, EquipSlotKind a_slot)
	{
		if (!CanEquipIn(a_item, a_slot)) return;
		const RE::FormID  id = a_item.formId;
		const std::uint32_t sig = a_item.sig;
		const InvCategory cat = a_item.category;
		const bool        left = a_slot == EquipSlotKind::LeftHand;
		Core::QueueMainTask([id, sig, cat, left]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* aem = RE::ActorEquipManager::GetSingleton();
			if (!player || !aem) return;
			const auto live = FindLive(player, id, sig);
			if (!live.obj || live.count <= 0) return;
			const bool weapon = cat == InvCategory::Weapons;
			if (weapon ? (left ? live.wornLeft : live.worn) : (live.worn || live.wornLeft)) return;  // already there
			const std::uint32_t count = cat == InvCategory::Ammo ? static_cast<std::uint32_t>(live.count) : 1u;
			// A single copy worn in the other hand: take that one (the engine moves it across).
			RE::ExtraDataList* xl = live.freeExtra;
			if (!xl && !(weapon && (live.worn || live.wornLeft) && live.count > 1)) xl = live.extra;
			aem->EquipObject(player, live.obj, xl, count, weapon ? HandSlot(left) : nullptr, false, false, true, true);
			if (auto* armo = live.obj->As<RE::TESObjectARMO>()) UnequipOverlapping(player, armo);
			auto* model = InventoryModel::GetSingleton();
			model->MarkDirty();
			model->RequestRefreshBurst();
			PlayerPreview::GetSingleton()->OnEquipChanged();
		});
	}
}
