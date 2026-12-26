#pragma once

// Tempering (grindstone, armour workbench) in the Elerium window, done by the game itself: the vanilla
// crafting menu stays open underneath, invisible, and its own smithing sub-menu holds the list of what
// can be improved (with the result the game computed). Our page shows that list - the game's own text,
// so quality names and perks are the game's - with the materials, and "Improve" asks the vanilla menu to
// improve the chosen item (its own CraftSelectedItem), so the result, the materials, the perks and the
// skill experience are exactly the game's. No tempering formula of our own.

namespace Elerium::Game
{
	struct TemperNeed
	{
		RE::TESBoundObject* obj{ nullptr };
		std::string         name;
		std::int32_t        need{ 0 };
		std::int32_t        have{ 0 };
	};

	struct TemperRow
	{
		int                 index{ -1 };       // in the smithing menu's list
		RE::TESBoundObject* item{ nullptr };
		std::string         text;              // the game's own line: "Steel Sword (Fine)"
		bool                enabled{ true };   // the game says it can be improved now
		bool                conditionsOk{ true };
		std::vector<TemperNeed> needs;
		bool                haveAll{ true };
		bool                worn{ false };
	};

	class TemperModel
	{
	public:
		static TemperModel* GetSingleton();

		// game thread
		bool Attach();   // the vanilla crafting menu is open on a tempering bench
		void Detach();
		void Refresh(bool a_force);
		void RequestImprove(int a_index);

		bool Active() const noexcept { return active_.load(std::memory_order_acquire); }
		// for the render thread: a finished copy of the list (the game thread makes a new one every refresh)
		std::shared_ptr<const std::vector<TemperRow>> Rows() const
		{
			std::scoped_lock lk(mtx_);
			return shown_;
		}
		std::string BenchName() const
		{
			std::scoped_lock lk(mtx_);
			return benchName_;
		}
		RE::ActorValue Skill() const noexcept { return skill_; }
		bool           Armor() const noexcept { return armor_; }
		bool           Busy() const noexcept { return pendingIndex_ >= 0; }  // game thread: an "Improve" not judged yet
		std::string    LastMessage() const
		{
			std::scoped_lock lk(mtx_);
			return lastMessage_;
		}

	private:
		TemperModel() = default;
		RE::CraftingSubMenus::SmithingMenu* Menu() const;
		void DoImprove(int a_index);

		void Publish();  // game thread: hand the render thread a copy of rows_ / the message

		std::atomic<bool>      active_{ false };
		std::vector<TemperRow> rows_;    // game thread only
		mutable std::mutex     mtx_;
		std::shared_ptr<const std::vector<TemperRow>> shown_{ std::make_shared<const std::vector<TemperRow>>() };
		std::string            benchName_;
		RE::ActorValue         skill_{ RE::ActorValue::kSmithing };
		bool                   armor_{ false };
		std::uint64_t          lastRefresh_{ 0 };
		std::string            lastMessage_;        // what came of the last "Improve"
		std::string            pendingText_;        // the line of the item being improved, to see if it changed
		int                    pendingIndex_{ -1 };
		RE::TESBoundObject*    pendingItem_{ nullptr };
		std::vector<std::string> pendingTexts_;  // every line there was: the improved one may leave a stack and stand elsewhere
		std::int32_t           pendingMats_{ 0 };   // the materials carried: gone once the game has improved it
		std::vector<RE::TESBoundObject*> pendingNeeds_;
		bool                   pendingAsked_{ false };  // the game's question was up
		std::uint64_t          pendingAt_{ 0 };   // the movie rebuilds its list a moment later: judge after that
		int                    pendingTry_{ 0 };  // 0: CraftSelectedItem was asked; 1: then CraftButtonPress (the movie's own button)
		bool                   Call(const char* a_name, std::initializer_list<double> a_args);
	};
}
