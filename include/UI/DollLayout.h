#pragma once

// The paper doll's cells: which body slots (biped 30-61) each one shows, where it sits round the
// character and what it is called. The vanilla cells come laid out; the player adds cells for the
// slots their mods use (a panel offers them when such an item turns up), moves, renames, groups
// and removes them. Kept in Data/SKSE/Plugins/EleriumUI/doll_layout.json.

namespace Elerium::UI
{
	enum class DollCellKind : std::uint8_t
	{
		Biped,      // armour / clothing on the body slots in `slots`
		RightHand,  // weapon / spell
		LeftHand,   // weapon / spell / torch
		Ammo
	};

	struct DollCell
	{
		std::string   id;            // stable: "head", "body"... or "c46" for the player's own
		std::string   name;          // the player's name for it; empty = the default
		DollCellKind  kind{ DollCellKind::Biped };
		std::uint32_t slots{ 0 };    // bit i = body slot 30 + i
		int           col{ 0 };      // >= 0 from the left edge, < 0 from the right (-1 = rightmost)
		int           row{ 0 };      // 0..kSideRows-1 down the sides, kSideRows = the bottom row
		bool          builtin{ false };
	};

	class DollLayout
	{
	public:
		static constexpr int kSideRows = 6;
		static constexpr int kMinCol = -3;
		static constexpr int kMaxCol = 2;

		static DollLayout* GetSingleton();

		void Load();
		void Save() const;
		void ResetToDefault();

		std::vector<DollCell>&       Cells() noexcept { return cells_; }
		const std::vector<DollCell>& Cells() const noexcept { return cells_; }

		// the cell that holds a body slot (bit index 0..31), -1 when none
		int           CellForBit(int a_bit) const;
		std::uint32_t CoveredMask() const;
		// The bit an item is filed under: the first of its bits, in the doll's order of importance,
		// that some cell holds; -1 when no cell holds any of them.
		int           PrimaryBit(std::uint32_t a_mask) const;
		// The bit to offer a new cell for, for an item none of whose bits has a cell (-1 = nothing to offer).
		static int    OfferBit(std::uint32_t a_mask);

		int  AddCell(std::uint32_t a_slots, int a_col, int a_row, std::string a_name = {});
		void RemoveCell(int a_idx);
		bool IsFree(int a_col, int a_row, int a_except = -1) const;
		bool FindFree(int& a_col, int& a_row) const;  // first free spot down the sides

		bool          IsDismissed(int a_bit) const noexcept { return a_bit >= 0 && a_bit < 32 && ((dismissed_ >> a_bit) & 1u); }
		void          Dismiss(int a_bit);
		void          Undismiss(int a_bit);
		std::uint32_t Dismissed() const noexcept { return dismissed_; }

		std::string DisplayName(const DollCell& a_cell) const;
		static const char* SlotName(int a_slotNo);  // 30..61
		static std::string SlotList(std::uint32_t a_mask, bool a_withNames);

	private:
		DollLayout() = default;

		std::vector<DollCell> cells_;
		std::uint32_t         dismissed_{ 0 };
		bool                  loaded_{ false };
	};
}
