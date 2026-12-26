#pragma once

// Enchanting in the Elerium window, done by the game itself (as tempering and alchemy): the vanilla crafting
// menu stays open underneath, invisible. Its enchanting sub-menu holds the items, effects and soul gems, what is
// chosen and what comes of it (perks and skill included). Our page shows that and asks it to choose, to change an
// effect's strength, to rename and to enchant, by the calls its own movie makes. The game asks before it enchants
// or destroys anything. No enchanting formula of our own.

namespace Elerium::Game
{
	struct EnchantRow
	{
		enum class Kind : int
		{
			Item = 0,   // to be enchanted
			Effect,     // a learnt enchantment
			SoulGem,
			Learn,      // an enchanted item to be destroyed for its enchantment
			COUNT
		};
		int                 index{ -1 };  // in the sub-menu's list
		Kind                kind{ Kind::Item };
		RE::TESBoundObject* obj{ nullptr };
		std::string         name;
		std::string         soul;             // soul gems: what is in it
		std::string         teaches;          // to learn: the enchantment it holds
		bool                chosen{ false };
		bool                usable{ true };   // it goes with what is chosen; to learn: not known yet
		float               magnitude{ 0.0f }, maxMagnitude{ 0.0f };  // effects
	};

	struct EnchantSnapshot
	{
		std::vector<EnchantRow>  rows;
		std::string              benchName;
		bool                     hasItem{ false }, hasGem{ false };
		int                      effects{ 0 }, effectsAllowed{ 1 };
		std::string              resultName;
		std::vector<std::string> resultEffects;
		std::int32_t             resultValue{ 0 };
		float                    charge{ 0.0f }, cost{ 0.0f };  // a weapon's; uses = charge / cost
		bool                     weapon{ false };
		bool                     busy{ false };
		std::string              message;
		bool Ready() const { return hasItem && hasGem && effects > 0; }
	};

	class EnchantModel
	{
	public:
		static EnchantModel* GetSingleton();

		// main thread
		bool Attach();
		void Detach();
		void Refresh(bool a_force);
		bool Active() const noexcept { return active_.load(std::memory_order_acquire); }
		bool Busy() const noexcept { return pending_ != Pending::None; }
		std::shared_ptr<const EnchantSnapshot> Snapshot() const
		{
			std::scoped_lock lk(mtx_);
			return shown_;
		}

		void Show(EnchantSnapshot a_s)  // tools/bench: a made-up bench
		{
			std::scoped_lock lk(mtx_);
			shown_ = std::make_shared<const EnchantSnapshot>(std::move(a_s));
		}

		// queued to the main thread
		// chosen or let go; of the Learn kind: destroyed for its enchantment. The game asks before that and before it
		// enchants; a_agreed: the player has said yes in our window, and that one question is answered for them.
		// a_name: the item agreed to (another in its place by now: nothing is done)
		void RequestChoose(int a_index, bool a_agreed = false, std::string a_name = {});
		void RequestMagnitude(int a_index, float a_v);
		void RequestName(std::string a_name);
		void RequestEnchant(bool a_agreed = false);
		// main thread, when the game's question comes (CraftConfirm): was just this agreed to? Taken once
		bool TakeAgreed(bool a_learn);
		bool Learning() const;             // an item is being learnt from
		bool StillAt(bool a_learn) const;  // the menu is still at what was agreed to

	private:
		enum class Pending
		{
			None,
			Enchant,
			Learn
		};
		EnchantModel() = default;
		RE::CraftingSubMenus::EnchantConstructMenu* Menu() const;
		bool Call(const char* a_name, std::initializer_list<RE::GFxValue> a_args);
		void Judge(const EnchantSnapshot& a_s);
		void After();

		std::atomic<bool>                      active_{ false };
		mutable std::mutex                     mtx_;
		std::shared_ptr<const EnchantSnapshot> shown_{ std::make_shared<const EnchantSnapshot>() };
		std::string                            benchName_, message_;
		std::uint64_t                          lastRefresh_{ 0 };
		Pending                                pending_{ Pending::None };
		std::uint64_t                          pendingAt_{ 0 };
		bool                                   asked_{ false };  // the game's question was on the screen
		bool                                   agreed_{ false };
		int                                    pendingIndex_{ -1 };
		std::string                            pendingName_;
		std::int32_t                           pendingCount_{ 0 };
		RE::TESBoundObject*                    pendingObj_{ nullptr };
	};
}
