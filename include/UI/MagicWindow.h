#pragma once

// The magic pane of the Elerium inventory: it stands on the left of the bag where a container's
// pane stands when looting, so spells, powers and shouts can be dragged straight into the hands of
// the doll (and into weapon profiles that way) or onto the quick slots. Schools are icons on top,
// the spells a grid of icons; active effects (with their timers) are one of the categories.

#include "Game/MagicModel.h"

namespace Elerium::UI
{
	// drag payload: the RE::FormID of a spell / power / shout
	inline constexpr const char* kMagicPayload = "ELUI_MAGIC1";

	class MagicWindow
	{
	public:
		static MagicWindow* GetSingleton();

		void OnOpen();
		// the pane at the cursor, a_w x a_h; a_close is set when the player closes it
		void RenderPane(float a_w, float a_h, bool& a_close);
		// the active effects alone (a tab of their own in a hand-made inventory layout)
		void RenderEffectsPane(float a_h);

		// shared with the doll's hand slots and the quick slots
		static void                    DrawEntryIcon(ImDrawList* a_dl, const Game::MagicEntry& a_e, ImVec2 a_min, ImVec2 a_max, float a_alpha);
		static void                    EntryTooltip(const Game::MagicEntry& a_e, bool a_inHand = false);
		static const Game::MagicEntry* FindEntry(RE::FormID a_id);
		static const Game::MagicEntry* EquippedIn(int a_where);  // 0 left hand, 1 right hand, 2 voice
		static bool                    IsHandSpell(const Game::MagicEntry& a_e);
		static bool                    CanQuickSlot(const Game::MagicEntry& a_e);

	private:
		MagicWindow() = default;
		void RenderCategoryBar(const Game::MagicSnapshot& a_s, float a_w);
		void RenderGrid(const Game::MagicSnapshot& a_s, float a_h);
		void RenderEffects(const Game::MagicSnapshot& a_s, float a_h);
		void DrawCell(const Game::MagicEntry& a_e, float a_size, float a_magicka);
		void DrawRow(const Game::MagicEntry& a_e, float a_w, float a_h, float a_magicka);  // the list view
		void EntryInput(const Game::MagicEntry& a_e, bool a_hovered);                      // the cell's / row's clicks
		void EntryMenu(const Game::MagicEntry& a_e);

		Game::MagicCat cat_{ Game::MagicCat::All };
		RE::FormID     ctx_{ 0 };
		bool           openCtx_{ false };  // opened from the grid, outside the cell's ID scope
		std::string    search_;
	};
}
