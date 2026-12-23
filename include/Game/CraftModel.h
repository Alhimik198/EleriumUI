#pragma once

// Crafting at a workbench (forge, tanning rack, smelter, cooking pot and any mod bench that works
// through constructible objects). The vanilla menu stays open underneath, unseen, and does the work:
// the list is the one it built (so mods that change it count), "Make" picks the recipe in it and
// presses its craft button - materials, the item, experience, sound, the game's events and its
// confirmation all are the game's. Only when that menu is not there: the recipes whose bench keyword
// the furniture carries and whose conditions pass, made through BGSConstructibleObject::CreateItem.

namespace Elerium::Game
{
	struct CraftNeed
	{
		RE::TESBoundObject* obj{ nullptr };
		std::string         name;
		std::int32_t        need{ 0 };
		std::int32_t        have{ 0 };
	};

	struct CraftRecipe
	{
		RE::BGSConstructibleObject* cobj{ nullptr };
		RE::TESBoundObject*         item{ nullptr };
		std::string                 name;
		std::string                 group;   // material (Iron, Steel...) or a kind
		int                         kind{ 0 };  // CraftKind
		std::int32_t                count{ 1 };  // made per craft
		std::int32_t                value{ 0 };
		float                       weight{ 0.0f };
		float                       damage{ 0.0f };
		float                       armor{ 0.0f };
		std::int32_t                have{ 0 };   // how many the player already has
		std::vector<CraftNeed>      needs;
		std::int32_t                canMake{ 0 };  // how many times the materials allow
		bool                        favorite{ false };
		int                         menuIndex{ -1 };  // in the vanilla menu's list (-1: not from it)
	};

	enum class CraftKind : std::uint8_t
	{
		All = 0,
		Available,
		Favorites,
		Weapons,
		Armor,
		Jewelry,
		Ammo,
		Materials,
		Food,
		Other,
		COUNT
	};

	// what the render thread draws: a finished copy, made by the game thread after each refresh
	struct CraftSnapshot
	{
		std::vector<CraftRecipe> recipes;
		int                      kindCounts[static_cast<int>(CraftKind::COUNT)]{};
		std::string              benchName;
		std::string              message;  // the last craft's outcome
		bool                     busy{ false };  // a craft is going on in the vanilla menu
		int KindCount(CraftKind a_k) const { return kindCounts[static_cast<int>(a_k)]; }
	};

	class CraftModel
	{
	public:
		static CraftModel* GetSingleton();

		static bool Handles(const RE::TESFurniture* a_bench);  // a bench our window takes over
		static RE::TESFurniture* OccupiedBench();               // the furniture the player is using now

		// game thread
		void SetBench(RE::TESFurniture* a_bench);  // nullptr: no bench
		bool HasBench() const noexcept { return bench_ != nullptr; }
		void Refresh(bool a_force);  // what the player has (counts)
		// render thread: the last finished list (never the one the game thread is rebuilding)
		std::shared_ptr<const CraftSnapshot> Snapshot() const
		{
			std::scoped_lock lk(mtx_);
			return shown_;
		}
		RE::ActorValue Skill() const noexcept { return skill_; }

		// queued to the game thread
		void RequestCraft(RE::FormID a_cobj, std::int32_t a_times);

		static const char* KindName(CraftKind a_k);

		// favourite recipes: kept for every save in craft_favorites.json (plugin + id of the recipe)
		void ToggleFavorite(const RE::BGSConstructibleObject* a_cobj);

	private:
		CraftModel() = default;
		void Rebuild();
		void DoCraft(RE::FormID a_cobj, std::int32_t a_times);
		bool PressCraft();       // the vanilla menu: the pending recipe, its craft button
		void CheckPending();     // did the game make it; the next of several, or the end
		void EndPending(std::string a_msg);
		std::int32_t PendingSignal() const;  // what changes when the game makes the pending recipe

		struct Pending
		{
			RE::BGSConstructibleObject* cobj{ nullptr };
			std::int32_t                left{ 0 };   // presses still to do after this one
			std::int32_t                made{ 0 };
			std::int32_t                before{ 0 };  // PendingSignal() before the press
			std::uint64_t               at{ 0 };
			int                         tries{ 0 };
		};
		Pending                  pending_;
		std::string              message_;
		bool                     fromMenu_{ false };  // the list is the vanilla menu's

		RE::TESFurniture*        bench_{ nullptr };
		std::string              benchName_;
		RE::ActorValue           skill_{ RE::ActorValue::kNone };
		std::vector<CraftRecipe> recipes_;
		int                      kindCounts_[static_cast<int>(CraftKind::COUNT)]{};
		std::uint64_t            lastRefresh_{ 0 };
		std::unordered_set<std::string> favorites_;
		bool                     favoritesLoaded_{ false };
		void LoadFavorites();
		void DoToggleFavorite(const RE::BGSConstructibleObject* a_cobj);
		void SaveFavorites() const;
		void Publish();

		mutable std::mutex                   mtx_;
		std::shared_ptr<const CraftSnapshot> shown_{ std::make_shared<const CraftSnapshot>() };
	};
}
