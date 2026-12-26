#pragma once

#include "Utils/Published.h"

// Alchemy in the Elerium window, done by the game itself (as tempering): the vanilla crafting menu
// stays open underneath, invisible; its alchemy sub-menu holds the ingredients, which are chosen,
// what the potion will be (the game's own result, with perks and skill) and makes it. Our page shows
// that and asks the vanilla menu to pick an ingredient and to create (its own GameDelegate calls).
// No alchemy formula of our own.

namespace Elerium::Game
{
	struct AlchemyEffect
	{
		std::string                name;       // "?" while unknown on this ingredient
		bool                       known{ false };
		const RE::EffectSetting*   fx{ nullptr };  // the effect itself (what the game matches on)
	};

	struct AlchemyIngredient
	{
		int                        index{ -1 };    // in the sub-menu's ingredient list (what the game is asked about)
		RE::TESBoundObject*        obj{ nullptr };
		std::string                name;
		std::int32_t               count{ 0 };
		bool                       selected{ false };
		bool                       usable{ true };  // the game does not grey it out (it fits what is chosen)
		std::vector<AlchemyEffect> effects;
	};

	struct AlchemySnapshot
	{
		std::vector<AlchemyIngredient> items;
		// ingredients not carried whose effects the player has found (some at least): the recipes they
		// are in show greyed, as the vanilla menu shows a known recipe that is missing an ingredient
		std::vector<AlchemyIngredient> known;
		std::string                    benchName;
		std::string                    result;         // the potion's name (empty: nothing to make)
		std::vector<std::string>       resultEffects;  // "Restore Health 25 pts"
		int                            chosen{ 0 };
		std::string                    lastMessage;
	};

	class AlchemyModel
	{
	public:
		static AlchemyModel* GetSingleton();

		// UI thread (the menu's AdvanceMovie / OnShow)
		bool Attach();
		void Detach();
		void Refresh(bool a_force);
		bool Busy() const noexcept { return pendingCount_ >= 0; }  // main thread: a "Create" not judged yet
		bool Active() const noexcept { return active_.load(std::memory_order_acquire); }

		// render thread: queued to the main thread
		void RequestToggle(int a_index);
		void RequestCreate();

		const AlchemySnapshot& Get() const { return snap_.Get(); }
		void                   PinForRender() { snap_.Pin(); }

	private:
		AlchemyModel() = default;
		RE::CraftingSubMenus::CraftingSubMenus::AlchemyMenu* Menu() const;
		bool Call(const char* a_name, std::initializer_list<double> a_args);
		void DoToggle(int a_index);
		void DoCreate();

		std::atomic<bool>                 active_{ false };
		std::mutex                        mtx_;  // lastMessage_ / pending* (UI thread and main thread)
		Utils::Published<AlchemySnapshot> snap_;
		std::string                       benchName_;
		std::string                       lastMessage_;
		std::uint64_t                     lastRefresh_{ 0 };
		std::int32_t                      pendingCount_{ -1 };  // potions before "Create": did one appear?
		RE::FormID                        pendingPotion_{ 0 };
		std::uint64_t                     pendingAt_{ 0 };
		int                               pendingTry_{ 0 };
	};
}
