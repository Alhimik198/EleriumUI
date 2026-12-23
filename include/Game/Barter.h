#pragma once

// Trading with a merchant in the Elerium window. The rules are the game's: prices from the
// barter game settings (fBarterMin / fBarterMax) and Speech, times the player's perks (Haggling,
// Allure... through the engine's own perk entry points), what a merchant buys from their vendor
// faction's list and stolen / non-stolen flags, the till in the vendor chest, Speech experience
// from the skill's own curve. Balance mods that change any of these apply as they do in vanilla.

namespace Elerium::Game
{
	namespace Barter
	{
		// Price factor from Speech: fBarterMax - (fBarterMax - fBarterMin) * min(Speech, 100) / 100.
		float Factor();

		// The player's perk multiplier for buying (or selling) this item from (to) this merchant.
		float PerkMod(RE::Actor* a_merchant, RE::TESBoundObject* a_item, bool a_buy);

		// Total for a_count units of a_unitValue (rounded once, at least 1 gold a unit).
		std::int32_t Total(std::int32_t a_unitValue, std::int32_t a_count, float a_perkMod, bool a_buy);

		// Does the merchant deal in this item (their vendor list) and in stolen / clean goods?
		bool Deals(RE::TESFaction* a_vendor, RE::TESBoundObject* a_item);
		bool TakesStolen(RE::TESFaction* a_vendor);
		bool TakesClean(RE::TESFaction* a_vendor);

		// Speech experience for a deal worth a_baseValue (the skill's use multiplier and offset).
		float SpeechXP(std::int32_t a_baseValue);
	}
}
