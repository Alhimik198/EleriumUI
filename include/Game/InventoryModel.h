#pragma once

#include "Utils/Published.h"

#include "HUD/IconRenderer.h"
#include "Game/MagicModel.h"

// Snapshot of the player's inventory for the Elerium grid inventory, plus the actions it can
// perform. Built on the main thread (the overlay hook), rebuilt when the container changes.

namespace Elerium::Game
{
	enum class InvCategory : std::uint8_t
	{
		All = 0,
		Weapons,
		Armor,
		Clothing,
		Jewelry,
		Potions,
		Food,
		Ingredients,
		Books,
		Scrolls,
		SoulGems,
		Ammo,
		Keys,
		Misc,
		COUNT
	};

	enum class InvSort : std::uint8_t
	{
		Default = 0,  // category, then name
		Name,
		Value,
		Weight,
		ValuePerWeight,
		Rating,  // damage / armor
		Newest,
		Manual,  // the order the player laid things out in (drag inside the bag)
		COUNT
	};

	enum class EquipSlotKind : std::uint8_t
	{
		None = 0,
		Head,
		Body,
		Hands,
		Feet,
		Shield,
		Amulet,
		Ring,
		Circlet,
		RightHand,
		LeftHand,
		Ammo,
		COUNT
	};

	// An item in the snapshot is one KIND of copy: the form plus what makes a copy different
	// (enchantment, tempering, a custom name, a trapped soul, poison). Plain copies share sig 0.
	using ItemKey = std::uint64_t;
	inline ItemKey MakeItemKey(RE::FormID a_id, std::uint32_t a_sig) noexcept { return static_cast<ItemKey>(a_id) | (static_cast<ItemKey>(a_sig) << 32); }
	// The signature of one extra data list (0 = nothing that sets the copy apart).
	std::uint32_t InstanceSig(RE::ExtraDataList* a_xl);
	struct ItemGroup;

	struct InvItem
	{
		RE::TESBoundObject* obj{ nullptr };
		RE::ExtraDataList*  extra{ nullptr };  // representative extra list (worn one when worn)
		RE::FormID          formId{ 0 };
		std::uint32_t       sig{ 0 };            // which copy (see InstanceSig)
		ItemKey             key{ 0 };            // formId + sig: the item's identity in the windows
		std::int32_t        reserved{ 0 };       // copies held by an inactive outfit / weapon profile
		RE::ObjectRefHandle worldRef{};          // loot: lies in the world beside the corpse (knocked out of its hands)
		bool                hasOwner{ false };
		bool                ownedByPlayer{ false };
		std::string         name;
		std::string         nameLower;
		InvCategory         category{ InvCategory::Misc };
		HUD::IconId         icon{ HUD::IconId::None };
		EquipSlotKind       slot{ EquipSlotKind::None };
		std::int32_t        count{ 0 };
		std::int32_t        wornCount{ 0 };  // copies currently equipped (both hands for weapons)
		std::int32_t        value{ 0 };
		float               weight{ 0.0f };
		float               rating{ 0.0f };  // weapon damage or armor rating (as the game computes it: perks, tempering)
		float               speed{ 0.0f };   // weapons: swing speed (1 = normal)
		float               reach{ 0.0f };   // weapons
		std::int32_t        critDamage{ 0 }; // weapons
		float               chargePct{ -1.0f };
		bool                worn{ false };
		bool                wornLeft{ false };
		bool                enchanted{ false };
		bool                customEnchant{ false };  // enchanted by the player (its own ExtraEnchantment)
		bool                quest{ false };
		bool                stolen{ false };
		bool                favorite{ false };
		bool                poisoned{ false };
		bool                isNew{ false };
		bool                heavyArmor{ false };
		bool                twoHanded{ false };
		bool                extraSlot{ false };  // worn on the body but not in a doll slot (mod slots 44-61, torch)
		std::uint32_t       slotMask{ 0 };       // biped slots an armour piece covers (bit 0 = slot 30)
		std::uint64_t       firstSeen{ 0 };
		std::string         typeText;     // "Sword", "Heavy Armor - Body", ...
		std::string         effectText;   // enchantment / potion effects
		std::string         description;  // the item's own description (mods' too)
		// the finer details (the tooltip)
		std::string         skillName;          // weapons: the skill they train; books: the skill they teach
		float               stagger{ 0.0f };    // weapons
		std::int32_t        chargeUses{ -1 };   // enchanted weapons: about how many hits the charge has left
		std::string         poisonName;         // the poison on the blade
		std::int32_t        poisonCharges{ 0 };
		std::string         ownerName;          // stolen from
		std::int32_t        unknownEffects{ -1 };  // ingredients: effects not yet found
		std::string         plugin;             // the file the item comes from
		std::int8_t         bookRead{ -1 };     // books: -1 not a book, 0 unread, 1 read
		std::string         bookSpell;          // spell tomes: the spell
		std::shared_ptr<const MagicEntry> bookSpellInfo;  // ... and what it is (school, level, magicka, text), as the magic page shows it
		bool                spellKnown{ false };
		// trading (filled while a merchant's window is open)
		float               barterMod{ 1.0f };   // the player's perk multiplier for this item and merchant
		std::int32_t        price{ 0 };          // one unit: what the merchant asks (their side) / pays (the bag)
		std::int32_t        pickChance{ -1 };    // pickpocketing: the game's chance to lift one, 0..100 (-1: not pickpocketing)
		bool                tradable{ true };    // the merchant buys this one (bag side)
	};

	struct InvSnapshot
	{
		std::vector<InvItem> items;
		std::array<int, static_cast<std::size_t>(InvCategory::COUNT)> categoryCounts{};
		float carry{ 0.0f };
		float carryMax{ 0.0f };
		std::int32_t gold{ 0 };
		float armorRating{ 0.0f };
		float damageRight{ 0.0f };
		float health{ 0.0f }, healthMax{ 0.0f };
		float magicka{ 0.0f }, magickaMax{ 0.0f };
		float stamina{ 0.0f }, staminaMax{ 0.0f };
		float carryBonus{ 0.0f };
		float damageLeft{ 0.0f };  // a weapon in the left hand
		// the character sheet: resistances (magic, fire, frost, shock, poison, disease, %), regeneration (% of the max a second)
		std::array<float, 6> resist{};
		std::array<float, 3> regen{};
		float                xp{ 0.0f }, xpNext{ 0.0f };
		std::int32_t         dragonSouls{ 0 };
		std::int32_t         perkPoints{ 0 };
		float                speedMult{ 100.0f };
		float                weaponSpeed{ 1.0f };
		float                critChance{ 0.0f };
		struct Skill
		{
			std::string name;
			float       level{ 0.0f };     // with what buffs / curses it now
			float       base{ 0.0f };
			float       progress{ 0.0f };  // 0..1 to the next level
			std::uint32_t legendary{ 0 };
		};
		std::vector<Skill>                               skills;     // the 18 of the game, its own names
		std::vector<std::string>                         abilities;  // the standing stone and other abilities the player was given
		std::vector<std::pair<std::string, std::int32_t>> bounties;  // a hold, the gold on the player's head
		std::string playerName;
		std::string raceName;
		std::uint16_t level{ 1 };
		float levelProgress{ 0.0f };  // 0..1 towards the next level
		std::uint64_t revision{ 0 };
	};

	// Contents of the container / corpse being looted (quick-loot panel or transfer window).
	struct ContainerSnapshot
	{
		RE::ObjectRefHandle  ref;
		RE::FormID           refId{ 0 };
		std::string          name;
		std::vector<InvItem> items;
		bool                 corpse{ false };
		bool                 owned{ false };  // taking is stealing
		std::uint64_t        revision{ 0 };
		// trading: ref is the vendor chest (the till) or the merchant when they have none
		bool                 barter{ false };
		RE::ObjectRefHandle  merchant;
		std::string          merchantName;
		std::int32_t         merchantGold{ 0 };
		bool                 takesStolen{ false };
		bool                 takesClean{ true };
		// pickpocketing: ref is the mark; every take / plant is the game's own attempt
		bool                 pickpocket{ false };
		// a follower's inventory: things go to a teammate, within what they can carry
		bool                 follower{ false };
		// a gift a script asked for: 1 the player gives (ref is the receiver; the pane lists what was
		// given here), 2 the player takes (ref is the giver; only what the script allows)
		int                  gift{ 0 };
		std::int32_t         giftValue{ 0 };
		float                carry{ 0.0f };
		float                carryMax{ 0.0f };
	};

	class InventoryModel
	{
	public:
		static InventoryModel* GetSingleton();

		void Install();  // container-changed sink (marks dirty)
		void MarkDirty() noexcept { dirty_.store(true, std::memory_order_release); }
		// Rebuild if dirty (main thread). Returns the current snapshot.
		const InvSnapshot& Refresh(bool a_force = false);
		const InvSnapshot& Get() const { return snapPub_.Get(); }  // render thread: this frame's pinned one
		// render thread, before drawing: keep the latest snapshots alive for this frame
		void PinForRender() { snapPub_.Pin(); contPub_.Pin(); }
		void               ClearNewFlags();  // the player has looked at the inventory
		void               ResetSession();   // new save loaded

		// Equipped item occupying a given doll slot (nullptr = empty).
		const InvItem* EquippedIn(EquipSlotKind a_slot) const;
		// Equipped item to compare a_item against (same slot), may be nullptr.
		const InvItem* CompareTarget(const InvItem& a_item) const;
		// everything that would come off for it: all worn pieces sharing a body slot, or for a
		// two-handed weapon the right hand and what the left holds
		std::vector<const InvItem*> CompareTargets(const InvItem& a_item) const;
		// Everything else worn: a second piece sharing a doll slot (gloves + bracers), mod accessory
		// slots, a torch. The game allows any pieces together whose body slots don't overlap.
		std::vector<const InvItem*> ExtraWorn() const;

		// ---- actions (queued to the main task queue) ----
		void Use(const InvItem& a_item, bool a_leftHand);   // equip / unequip / consume / read
		void Unequip(const InvItem& a_item, EquipSlotKind a_from = EquipSlotKind::None);
		// Something to run once the menu has closed (books, poisons: their vanilla menu / prompt must be on top).
		static void RunAfterClose(std::function<void()> a_fn);
		static std::function<void()> TakeAfterClose();
		void Drop(const InvItem& a_item, std::int32_t a_count);
		void ToggleFavorite(const InvItem& a_item);
		// Equip into a specific doll slot (drag & drop). Returns false when it cannot go there.
		void EquipToSlot(const InvItem& a_item, EquipSlotKind a_slot);
		static bool CanEquipIn(const InvItem& a_item, EquipSlotKind a_slot);
		static std::int32_t BagCount(const InvItem& a_item, bool a_showWorn);

		// Refresh every frame for a few frames (equips land a frame or two after the call).
		void RequestRefreshBurst(int a_frames = 6) noexcept { burst_.store(a_frames, std::memory_order_release); }
		bool ConsumeBurst() noexcept
		{
			int v = burst_.load(std::memory_order_acquire);
			while (v > 0 && !burst_.compare_exchange_weak(v, v - 1)) {}
			return v > 0;
		}

		// ---- container being looted ----
		void                     SetContainer(RE::TESObjectREFR* a_ref);  // nullptr clears
		// Trade with a merchant: their vendor chest and what they carry, bought and sold for gold.
		// Take / store then mean buy / sell (same calls, so every drag path trades).
		void                     SetBarter(RE::Actor* a_merchant);
		bool                     IsBarter() const { return contPub_.Get().barter; }
		bool                     IsPickpocket() const { return contPub_.Get().pickpocket; }
		void                     SetPickpocket(RE::Actor* a_mark);  // after SetContainer(mark)
		void                     SetFollower(RE::Actor* a_mate);    // after SetContainer(mate)
		// giving to / taking from a_other (after SetContainer(other)); nullptr ends it. a_filter: only
		// these forms; a_showStolen: stolen things may change hands too
		void                     SetGift(RE::Actor* a_other, bool a_giving, RE::BGSListForm* a_filter, bool a_showStolen);
		std::int32_t             GiftValue() const noexcept { return giftValue_.load(std::memory_order_acquire); }
		bool                     GiftAllows(const InvItem& a_item) const;  // may it change hands in this gift
		int                      GiftMode() const { return contPub_.Get().gift; }
		static bool              HasPerkId(RE::PlayerCharacter* a_p, RE::FormID a_perk);
		static std::int32_t      PickChance(RE::PlayerCharacter* a_p, RE::Actor* a_mark, RE::TESBoundObject* a_obj, std::int32_t a_count, RE::InventoryEntryData* a_entry);
		// Total price of a_count units (buy: of a merchant's item, sell: of a bag item).
		static std::int32_t      BuyTotal(const InvItem& a_item, std::int32_t a_count);
		static std::int32_t      SellTotal(const InvItem& a_item, std::int32_t a_count);
		// Why this deal cannot be done now (nullptr = it can).
		const char*              BarterBlock(const InvItem& a_item, std::int32_t a_count, bool a_buy) const;
		const ContainerSnapshot& Container() const { return contPub_.Get(); }
		// A whole deal at once (the deal mode of trading): what the player buys and sells, and the gold
		// each side adds. Nothing moves before this; it checks the gold again when it runs.
		struct DealLine
		{
			RE::FormID    id{ 0 };
			std::uint32_t sig{ 0 };
			std::int32_t  count{ 0 };
			std::int32_t  value{ 0 };  // base value of one, for the speech experience
			std::int32_t  price{ 0 };  // the gold this line stands for in the deal (all of it)
		};
		void ExecuteDeal(std::vector<DealLine> a_buy, std::vector<DealLine> a_sell, std::int32_t a_goldFromPlayer, std::int32_t a_goldFromMerchant);
		const ContainerSnapshot& RefreshContainer(bool a_force = false);
		void                     MarkContainerDirty() noexcept { contDirty_.store(true, std::memory_order_release); }
		RE::FormID               ContainerRefId() const noexcept { return contRefId_.load(std::memory_order_acquire); }
		void                     TakeFromContainer(const InvItem& a_item, std::int32_t a_count);
		void                     TakeAllFromContainer();
		void                     StoreInContainer(const InvItem& a_item, std::int32_t a_count);
		static bool              IsLootable(RE::TESObjectREFR* a_ref);
		// The game itself opened a container menu on it: trust that (remote / not loaded refs included).
		static bool              IsOpenableContainer(RE::TESObjectREFR* a_ref);

		static const char* CategoryName(InvCategory a_cat);
		static const char* SortName(InvSort a_sort);
		static bool        Matches(const InvItem& a_item, InvCategory a_cat);
		static void        Sort(std::vector<const InvItem*>& a_items, InvSort a_sort, bool a_desc);

	private:
		void PickpocketTake(const InvItem& a_item, std::int32_t a_count);
		void PickpocketPlant(const InvItem& a_item, std::int32_t a_count);
		InventoryModel() = default;

		class ContainerSink;

		void BuildItem(RE::TESBoundObject* a_obj, std::int32_t a_count, RE::InventoryEntryData* a_entry, InvItem& a_out, bool a_trackNew = true,
			const ItemGroup* a_group = nullptr);

		Utils::Published<InvSnapshot>                snapPub_;  // never changed in place: see Utils/Published.h
		std::atomic<bool>                            dirty_{ true };
		std::unordered_map<ItemKey, std::uint64_t>   seen_;  // item -> first-seen stamp (session)
		std::unordered_set<ItemKey>                  newIds_;
		std::uint64_t                                seenStamp_{ 0 };
		bool                                         seenPrimed_{ false };
		std::atomic<int>                             burst_{ 0 };

		Utils::Published<ContainerSnapshot>          contPub_;
		std::atomic<bool>                            contDirty_{ false };
		std::atomic<RE::FormID>                      contRefId_{ 0 };
		std::unordered_map<ItemKey, float>           barterMods_[2];  // perk multipliers per item (sell, buy), one visit
		// the gift (main thread): what the player gave here, by item, and the value that changed hands
		std::unordered_map<ItemKey, std::int32_t>    giftGiven_;
		RE::FormID                                   giftFilter_{ 0 };
		bool                                         giftStolen_{ false };
		std::atomic<std::int32_t>                    giftValue_{ 0 };
		void                                         AddGiftValue(std::int32_t a_v);
		void                                         FillBarterPrices(std::vector<InvItem>& a_items, bool a_buy);
	};
}
