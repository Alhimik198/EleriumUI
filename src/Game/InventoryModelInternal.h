#pragma once
// Shared by InventoryModel.cpp (the player's bag) and InventoryModelContainer.cpp (containers, trading,
// gifts, pickpocketing): not part of the model's interface.

#include "Game/InventoryModel.h"

namespace Elerium::Game
{
	namespace detail
	{
		inline constexpr RE::FormID kGoldId = 0x0000000F;

		// Resolve the live entry for an object (pointers in the snapshot may be stale by the time
		// a queued action runs).
		struct LiveEntry
		{
			RE::TESBoundObject* obj{ nullptr };
			std::int32_t        count{ 0 };
			RE::ExtraDataList*  extra{ nullptr };
			RE::ExtraDataList*  freeExtra{ nullptr };  // a copy that is not equipped (equip path)
			RE::ExtraDataList*  extraRight{ nullptr };
			RE::ExtraDataList*  extraLeft{ nullptr };
			bool                worn{ false };
			bool                wornLeft{ false };
		};

		LiveEntry FindLive(RE::PlayerCharacter* a_player, RE::FormID a_id, std::uint32_t a_sig = 0);

		// Takes a_count units of one kind of copy (sig) out of the player's inventory, list by list: the
		// game's RemoveItem moves only the list it is given, however large the count. What is worn or a
		// favourite goes last (a_worn false: what is worn stays). Returns how many went.
		std::int32_t RemoveCopies(RE::PlayerCharacter* a_player, RE::FormID a_id, std::uint32_t a_sig, std::int32_t a_count, RE::ITEM_REMOVE_REASON a_why,
			RE::TESObjectREFR* a_to, bool a_worn = true);

		// The game's price of one unit of this very copy (its own tempering, enchantment, charge).
		std::int32_t CopyValue(RE::TESBoundObject* a_obj, RE::ExtraDataList* a_xl);
	}

	struct ItemGroup
	{
		std::uint32_t      sig{ 0 };
		RE::ExtraDataList* rep{ nullptr };     // a list of this copy (nullptr: plain, no list)
		RE::ExtraDataList* wornXl{ nullptr };
		std::int32_t       count{ 0 };
		std::int32_t       wornCount{ 0 };
		bool               worn{ false };
		bool               wornLeft{ false };
		bool               favorite{ false };
	};

	// The copies of one inventory entry: the plain ones first, then each kind of special copy.
	std::vector<ItemGroup> SplitEntry(RE::InventoryEntryData* a_entry, std::int32_t a_total);
}
