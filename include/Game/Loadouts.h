#pragma once

// Outfit and weapon profiles, Kingdom Come style: two rows of kProfiles sets each, flipped through
// with arrows (or hotkeys). Whatever is worn while a profile is selected IS that profile. Flipping
// to another one takes the row's gear off - only virtually: it stays with the profile it was worn
// in and is hidden from the bag (it still weighs) - and puts on what that profile holds. A fresh
// profile starts empty. One copy belongs to one profile at a time.
//
// Outfit = everything worn on the body (shield excluded). Weapons = right / left hand (weapons,
// spells, torch), shield, ammo, shout / power. Ammo, spells and shouts are not held back: arrows
// are a shared supply, spells and shouts are not items.
//
// Kept in the save (SKSE co-save), so every character has its own.

namespace Elerium::Game
{
	enum class LoadoutRow : std::uint8_t
	{
		Outfit = 0,
		Weapons = 1
	};

	struct LoadoutEntry
	{
		enum class Kind : std::uint8_t
		{
			Item,    // armour, weapon, torch, shield
			Ammo,
			Spell,   // in a hand
			Voice    // shout or power
		};
		RE::FormID    id{ 0 };
		std::uint32_t sig{ 0 };
		Kind          kind{ Kind::Item };
		std::uint8_t  hand{ 0 };  // 0 = none / armour, 1 = right, 2 = left
	};

	class Loadouts
	{
	public:
		// outfits: 5 profiles, weapons: 10
		static constexpr int kMaxProfiles = 10;
		static constexpr int Profiles(LoadoutRow a_row) noexcept { return a_row == LoadoutRow::Outfit ? 5 : 10; }
		static constexpr std::uint32_t kRecord = 'LDOT';
		// v1: 5 + 5 profiles; v2: each row starts with its number of profiles
		static constexpr std::uint32_t kVersion = 2;

		static Loadouts* GetSingleton();

		int  Active(LoadoutRow a_row) const;
		bool IsEmpty(LoadoutRow a_row, int a_index) const;  // nothing recorded (the active one: what is worn)
		// The names of what a profile holds, for its tooltip (the active one: what is worn now).
		std::vector<std::string> Describe(LoadoutRow a_row, int a_index) const;

		// Flip by a_dir (+1 / -1, round). Queued to the game thread.
		void RequestCycle(LoadoutRow a_row, int a_dir);
		// Straight to profile a_index (0-based). The active one: nothing happens.
		void RequestSelect(LoadoutRow a_row, int a_index);

		// How many copies of an item inactive profiles hold back (hidden from the bag).
		std::int32_t Reserved(RE::FormID a_id, std::uint32_t a_sig) const;

		void Save(SKSE::SerializationInterface* a_intfc);
		void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version);
		void Revert();

	private:
		Loadouts() = default;

		void DoCycle(LoadoutRow a_row, int a_dir);
		void RebuildReservedLocked();

		using Set = std::vector<LoadoutEntry>;
		// recursive: equipping inside DoCycle sends the game's equip events, and whoever listens (an API
		// user, a sink of ours) may ask Active() / Reserved() again on the same thread
		mutable std::recursive_mutex                          lock_;
		// what the active profile wears, read from the player: the Sets tab asks for it every frame
		mutable std::array<Set, 2>                            liveCache_{};
		mutable std::array<std::uint64_t, 2>                  liveAt_{ 0, 0 };
		std::array<std::array<Set, kMaxProfiles>, 2>          sets_{};
		std::array<int, 2>                                    active_{ 0, 0 };
		std::unordered_map<std::uint64_t, std::int32_t>       reserved_;  // id | sig << 32 -> copies
	};
}
