#pragma once

// The inventory window as blocks placed by hand: the stats, the character (doll + stage), the bag and the
// loot / magic pane, each a rectangle in fractions of the screen. Kept in
// Data/SKSE/Plugins/EleriumUI/InventoryLayouts/<name>.json and chosen by [Inventory] layout; an empty name
// is the automatic window (panel_side / panel_height / panel_width / bag_layout).

namespace Elerium::UI
{
	enum class InvBlock : int
	{
		Stats = 0,
		Doll,
		Bag,
		Side,  // the loot / container list or the magic pane, while one is shown
		COUNT
	};

	// the pages a panel block shows as tabs (the stats block and the side block each hold some)
	enum class InvTab : int
	{
		Stats = 0,  // the character sheet: level, damage, armour, the focused item
		Magic,      // spells, powers, shouts (P)
		Effects,    // the active effects with their timers
		Loadouts,   // outfit and weapon profiles
		Loot,       // the container / the other side while looting or trading (only then)
		Souls,      // Soul Collector's bestiary (only with Soul Collector installed)
		COUNT
	};
	constexpr std::uint8_t TabBit(InvTab a_t) { return static_cast<std::uint8_t>(1u << static_cast<int>(a_t)); }
	constexpr std::uint8_t kAllTabs = (1u << static_cast<int>(InvTab::COUNT)) - 1u;

	struct InvBlockRect
	{
		float x{ 0 }, y{ 0 }, w{ 0.2f }, h{ 0.5f };  // of the screen
		bool  visible{ true };                        // only the stats can be hidden
	};

	struct InvLayout
	{
		std::string  name;
		bool         joined{ true };    // one panel behind every block (as the automatic window); off: a panel per block
		std::uint8_t tabs[2]{ kAllTabs, 0 };  // TabBit()s of the stats block [0] and the side block [1]; a tab is in one only
		bool         sideOnDemand{ true };      // the side block shows only while one of its tabs is called (looting, P)
		float        cell{ 0.0f };      // the bag's cells in this layout (px); 0 = the bag's own setting
		float        font{ 0.0f };      // the text scale in this layout; 0 = [Inventory] font_scale
		float        grids[3]{};        // the container's, magic's, quick slots' cells (px); 0 = [Inventory] container_cell...
		float        doll{ 0.0f };      // the character's cells, a share of what fits (0.6..1); 0 = [Inventory] doll_cell_scale
		// the sizes the layout came with (its author's, or the layout editor's): what "default" puts back; Ctrl + the wheel keeps them
		float        cellDef{ 0.0f };
		float        gridsDef[3]{};
		float        dollDef{ 0.0f };
		void         KeepSizesAsDefault() { cellDef = cell, dollDef = doll, gridsDef[0] = grids[0], gridsDef[1] = grids[1], gridsDef[2] = grids[2]; }
		InvBlockRect blocks[static_cast<int>(InvBlock::COUNT)]{};

		InvBlockRect&       At(InvBlock a_b) { return blocks[static_cast<int>(a_b)]; }
		const InvBlockRect& At(InvBlock a_b) const { return blocks[static_cast<int>(a_b)]; }

		bool SideUsed() const { return tabs[1] != 0; }
		// the tabs a block shows: a hidden stats block's tabs go to the side block
		std::uint8_t Tabs(int a_block) const
		{
			const bool statsOn = blocks[static_cast<int>(InvBlock::Stats)].visible;
			if (a_block == 0) return statsOn ? tabs[0] : 0;
			return statsOn ? tabs[1] : static_cast<std::uint8_t>(tabs[1] | tabs[0]);
		}
		// a tab in one block only; magic and the loot always somewhere; the stats block never empty
		void Normalize()
		{
			tabs[0] &= kAllTabs;
			tabs[1] &= static_cast<std::uint8_t>(kAllTabs & ~tabs[0]);
			const std::uint8_t need = TabBit(InvTab::Magic) | TabBit(InvTab::Loot);
			const std::uint8_t miss = need & ~(tabs[0] | tabs[1]);
			if (miss) tabs[0] |= miss;
			if (!tabs[0]) tabs[0] = TabBit(InvTab::Stats);
		}
	};

	// the grids whose cells Ctrl + the wheel sizes (the bag's: InventoryWindow's own cell size)
	enum class InvGrid : std::uint8_t
	{
		Container,
		Magic,
		Quick,
		Doll
	};

	class InventoryLayouts
	{
	public:
		static InventoryLayouts* GetSingleton();

		static std::filesystem::path Dir();
		std::vector<std::string>     List();                            // the names in InventoryLayouts/
		bool                         Read(std::string_view a_name, InvLayout& a_out) const;
		bool                         Write(const InvLayout& a_layout);  // InventoryLayouts/<name>.json
		std::string                  FreeName(std::string_view a_base);  // "My layout", "My layout 2"...

		// the layout [Inventory] layout names, read once and again when the name changes; nullptr = automatic
		const InvLayout* Active();
		void             SetActiveCopy(const InvLayout& a_l);  // the editor's live copy (not written)
		void             Invalidate() { cachedName_.clear(); cachedOk_ = false; }

		// a grid's cells: the layout in use, else [Inventory]; 0 = the grid's default (the doll: 1)
		float GridSize(InvGrid a_g);
		// kept in the layout in use, else in [Inventory]; written by FlushGrids()
		void  SetGridSize(InvGrid a_g, float a_v);
		void  ResetGrid(InvGrid a_g);  // the layout's own default (as it came), else the grid's default
		void  FlushGrids();
		bool  GridsDirty() const { return gridsDirty_; }

		static constexpr const char* kGridKeys[] = { "container", "magic", "quick" };

		static const char* BlockName(InvBlock a_b);
		static const char* TabName(InvTab a_t);
		static const char* TabKey(InvTab a_t);

	private:
		std::string cachedName_;
		bool        cachedOk_{ false };
		InvLayout   cached_{};
		bool        gridsDirty_{ false };
	};
}
