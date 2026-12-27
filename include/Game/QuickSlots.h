#pragma once

// Quick slots: a bar of items and magic (potions, food, scrolls, poisons, weapons, spells, powers,
// shouts) the player fills in the inventory and uses with a key. What each slot holds is kept per
// save in the SKSE co-save (record 'QSLT'); the keys are global settings (EleriumUI.ini, [Hotkeys]).
//
// Threads: the slots are set from the UI, used and described on the game thread. The description
// the bar draws (Views) is rebuilt on the game thread a few times a second and copied out under a lock.

#include "HUD/IconRenderer.h"

namespace Elerium::Game
{
	struct QuickView
	{
		RE::FormID          id{ 0 };
		std::string         name;
		RE::TESBoundObject* art{ nullptr };  // what a 3D icon is made from (the item, a spell's hand art)
		std::string         sprite;          // the 3D icon's key (HUD::ItemCapture::Want)
		HUD::IconId         icon{ HUD::IconId::None };
		std::int32_t        count{ -1 };     // -1: not counted (magic)
		bool                magic{ false };
		bool                equipped{ false };
		bool                missing{ false };  // the form is gone (plugin removed) or none left
		float               cost{ 0.0f };      // spells: magicka
	};

	class QuickSlots
	{
	public:
		static constexpr int           kCount = 20;
		static constexpr std::uint32_t kRecord = 'QSLT';
		static constexpr std::uint32_t kVersion = 1;

		static QuickSlots* GetSingleton();

		// any thread
		RE::FormID Slot(int a_i) const;
		void       Set(int a_i, RE::FormID a_id);  // 0 clears; the same form elsewhere moves here
		void       Swap(int a_a, int a_b);
		bool       Accepts(const RE::TESForm* a_form) const;  // can it go in a slot at all
		static bool IsStack(const RE::TESForm* a_form);       // a consumable whose whole stack the slot can hold
		bool       Holds(RE::FormID a_id) const;             // the slot holds this stack: the bag hides it
		std::array<QuickView, kCount> Views() const;
		void       RequestUse(int a_i);
		void       RequestRefresh();  // throttled; queues Update to the game thread

		// game thread
		void Update();

		// co-save
		void Save(SKSE::SerializationInterface* a_intfc);
		void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version);
		void Revert();

	private:
		QuickSlots() = default;
		void DoUse(int a_i);

		mutable std::mutex                 lock_;
		std::array<RE::FormID, kCount>     slots_{};
		std::array<QuickView, kCount>      views_{};
		std::array<std::int32_t, kCount>   lastCount_{};  // to clear a held stack only when it runs out, not on a cold read
		std::atomic<std::uint64_t>         lastRefresh_{ 0 };
	};
}
