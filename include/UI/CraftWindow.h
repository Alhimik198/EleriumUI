#pragma once

// The crafting page of the Elerium menu (opened from a workbench): kinds on the left, the recipes
// grouped by material in the middle, the chosen recipe with its materials and "Create" on the right.

#include "Game/CraftModel.h"
#include "Game/AlchemyModel.h"
#include "Game/EnchantModel.h"

namespace Elerium::UI
{
	class CraftWindow
	{
	public:
		static CraftWindow* GetSingleton();

		void OnOpen();
		void RenderPage(float a_dt);
		void RenderTemper();  // grindstone / armour workbench (Game::TemperModel)
		void RenderAlchemy(); // alchemy lab (Game::AlchemyModel)
		void RenderEnchant(); // arcane enchanter (Game::EnchantModel)

	private:
		CraftWindow() = default;
		void RenderKinds(float a_w, float a_h);
		void RenderList(float a_w, float a_h);
		void RenderDetails(float a_w, float a_h);
		const Game::CraftRecipe* Selected() const;
		void DrawIcon(ImDrawList* a_dl, RE::TESBoundObject* a_obj, ImVec2 a_min, ImVec2 a_max, bool a_dim);

		std::shared_ptr<const Game::CraftSnapshot> snap_;  // this frame's list (held while drawing)
		Game::CraftKind kind_{ Game::CraftKind::All };
		RE::FormID      selected_{ 0 };  // the recipe (COBJ)
		std::string     search_;
		int             times_{ 1 };
		// the order of the rows: groups and recipes that can be made first. Kept while the page is open, so that
		// rows do not jump away under the pointer when materials run out
		void                                    OrderRows();
		std::vector<RE::FormID>                 order_;
		std::vector<const Game::CraftRecipe*>   rows_;  // this frame's, in that order
		int             temperSel_{ -1 };
		int             enchTab_{ 0 };        // 0 enchant, 1 learn
		int             enchLearn_{ -1 };     // Learn: the row
		int             enchAsk_{ 0 };        // the question under the button: 0 none, 1 enchant, 2 learn
		std::string     enchSearch_;
		std::string     enchName_;            // the name being typed
		int             enchNameFor_{ -1 };
		bool            enchNaming_{ false };
		std::unordered_map<int, float> enchMagnitude_;  // the sliders, by row
		std::unordered_set<int>        enchSliding_;
		std::string     temperSearch_;
		std::string     alchSearch_;
		bool            alchUsableOnly_{ false };
		int             alchTab_{ 0 };        // 0 ingredients, 1 recipes
		std::string     alchEffect_;          // filter: a known effect ("" = all)
		void            RenderAlchemyRecipes(const Game::AlchemySnapshot& a_s, float a_w);
		// a mix of two or three ingredients (positions in the snapshot's list) and what it makes
		struct AlchRecipe
		{
			std::array<int, 3>       idx{ -1, -1, -1 };
			int                      size{ 0 };
			std::vector<std::string> fx;     // the effects the player can see
			std::vector<bool>        fresh;  // ...known on only some of the ingredients that have it
			std::int32_t             times{ 0 };
		};
		void                    BuildAlchemyRecipes(const Game::AlchemySnapshot& a_s, const std::string& a_query);
		std::vector<AlchRecipe> alchRecipes_;
		std::size_t             alchRecipeHash_{ 0 };
		bool                    alchCanMakeOnly_{ false };  // Recipes: hide the greyed ones
	};
}
