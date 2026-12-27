#pragma once

#include "UI/InventoryLayout.h"

#include "Game/InventoryModel.h"

namespace Elerium::UI
{
	struct BenchAccess;  // tools/bench: parts of the window with a made-up character

	class InventoryWindow
	{
		friend struct BenchAccess;

	public:
		// the inventory page of the settings (SettingsCenter): the window and its layout, the character, the bag, the icons
		void DrawSettingsInventory();
		void DrawSettingsIcons();  // their upkeep
		void ResetInventorySettings();
		void ResetCellSizes();  // every grid's cells back to their defaults
		static InventoryWindow* GetSingleton();

		void OnOpen();
		void OnClose();
		void Render(float a_dt);  // inside the overlay ImGui frame
		bool WantsTextInput() const noexcept { return wantsText_; }
		// Esc / Tab belong to a popup or the search box rather than closing the whole inventory.
		bool BlocksClose() const noexcept { return wantsText_ || popupOpen_; }

		// Items (the bag) or the magic page in the same panel.
		enum class Page : std::uint8_t
		{
			Items,
			Magic,
			Craft,     // only while opened from a workbench
			Favorites,  // the favourites panel (Q): quick slots, profiles, favourite items and spells
			Tween,      // the Tab menu (TweenWindow) over the hidden vanilla one
			SleepWait   // the sleep / wait panel (SleepWaitWindow) over the hidden vanilla one
		};
		void SetPage(Page a_p) noexcept { page_ = a_p; }
		// a hidden vanilla tempering / alchemy menu is under ours: only the crafting page may show
		static bool BenchLocksPage();
		Page GetPage() const noexcept { return page_; }
		// for scripts (SPF), main thread: the bag's category, a tab of the side panels, the settings beside the window
		Game::InvCategory Category() const noexcept { return category_; }
		void              SetCategory(Game::InvCategory a_c) { category_ = a_c; }
		std::vector<InvTab> ShownTabs() const;  // one a panel block
		bool              ShowTab(InvTab a_t);  // false: this layout has no such tab now
		bool              SettingsShown() const noexcept { return settingsPanel_; }
		void              ShowSettings(bool a_on);
		// several items selected (Esc clears them before it closes the window)
		bool HasGroupSelection() const noexcept { return groupSelected_.load(std::memory_order_acquire); }
		void RequestClearSelection() noexcept { clearSelReq_.store(true, std::memory_order_release); }

		// The bag's manual order goes into the save (SKSE co-save record 'IORD'), so each character keeps
		// its own. A save made before this (no record) takes the old shared inventory_order.json once;
		// that file is never written again and stays for older builds.
		static constexpr std::uint32_t kOrderRecord = 'IORD';
		static constexpr std::uint32_t kOrderVersion = 1;
		void SaveOrder(SKSE::SerializationInterface* a_intfc) const;
		void LoadOrder(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version);
		void RevertOrder();
		void OrderAfterLoad();  // kPostLoadGame

		// Ctrl + the wheel over a grid's window: a_v steps by a_step within [a_lo, a_hi], a badge by the pointer shows it.
		// 1 = a_v changed, 2 = Ctrl + the middle button: back to the default. Ctrl held a moment (no clicks): the badge as a hint.
		// a_pct: a_v is a share, shown as a percent.
		int  GridWheel(float& a_v, float a_step, float a_lo, float a_hi, bool a_pct = false);
		void QueueCellSave() { cellSaveAt_ = ImGui::GetTime() + 0.8; }
		// the cells' badge is by the pointer: the item tooltips keep out of its way
		bool CellBadgeShown() const { return !cellBadge_.empty() && ImGui::GetTime() <= cellBadgeUntil_; }
		// the grid / rows button (the magic pane has it too); true = clicked
		bool ListToggle(const char* a_id, bool a_list);
		void SetListView(int a_which, bool a_list);  // 0 bag, 1 container, 2 trade, 3 magic (kept in the ini)

	private:
		InventoryWindow() = default;

		const Game::InvItem* ResolveFocus(float a_dt);
		void RenderCharacterColumn(const Game::InvSnapshot& a_snap, const Game::InvItem* a_focus, float a_width, float a_height);
		void RenderPaperDoll(const Game::InvItem* a_focus, float a_width, float a_height, float a_dt);
		void RenderTabs(const Game::InvSnapshot& a_snap, bool a_stacked = false);  // stacked: search / buttons above the tabs (a narrow bag column)
		void RenderGrid(float a_height);
		void RenderFooter(const Game::InvSnapshot& a_snap);
		void RenderPopups();
		void RenderSettingsPopup();
		void RenderTopMenu();  // the gear in the top-left corner: settings, layout, skin - whatever the layout shows
		void RenderSkinEditor();  // the window skin editor beside the panel (live)
		void RenderFavorites();   // Page::Favorites: a compact panel in the middle of the screen
		void RenderQuantityPopup();
		void HandleDropOutside(ImVec2 a_pos, ImVec2 a_size);
		// the window as blocks placed by hand (InventoryLayouts/), and their editor
		void RenderBlocks(const Game::InvSnapshot& a_snap, Page a_pg, float a_dt, const InvLayout& a_l);
		void RenderLayoutEditor();
		void StartLayoutEdit();
		void EndLayoutEdit(bool a_keep);
		void DimWorldAround(ImVec2 a_pos, ImVec2 a_size);
		void PanelWithHole(ImDrawList* a_dl, ImVec2 a_p0, ImVec2 a_p1, ImU32 a_col, float a_round);

		void RenderContainerColumn(float a_width, float a_height, bool a_pane = false);
		void RenderLoadoutsPane(float a_width, float a_height);
		// Soul Collector's bestiary (InventoryWindowSouls.cpp); the tab exists only while it is installed
		static bool SoulsAvailable();
		void        RenderSoulsPane(float a_width, float a_height);
		static std::uint32_t SoulsNewCount();  // souls caught since the tab was last shown (a mark on the tab)
		// the tab strip of a panel block: returns its height; a_block 0 = the stats block, 1 = the side block
		float RenderPanelTabs(int a_block, std::uint8_t a_shown, float a_width);
		void RenderInventorySide(const Game::InvSnapshot& a_snap, const Game::InvItem* a_focus, bool a_withContainer, float a_dt);
		struct BagCols
		{
			float side{ 0 }, doll{ 0 }, bag{ 0 };
			bool  fits{ false };  // the bag holds four cells across and the doll has room
		};
		BagCols BagColumns(float a_availW) const;  // the widths with the bag as a column (bag_layout 1 / 2)
		void RenderStage(const Game::InvItem* a_focus, ImVec2 a_s0, ImVec2 a_s1, float a_dt);
		void DrawPanelBackground(ImVec2 a_pos, ImVec2 a_size);

		enum class Src : std::uint8_t
		{
			Bag,
			Slot,
			Container
		};
		enum class QtyMode : std::uint8_t
		{
			Drop,
			Store,
			Take,
			OfferBuy,   // into the deal: from the merchant
			OfferSell   // into the deal: from the bag
		};
		// trading as a deal (BG3-like): the bag | what you give | what you get | the merchant's goods
		bool TradeDeal() const;
		void RenderTrade(float a_dt);
		void HandleTradeInput(const Game::InvItem& a_item, Src a_src);
		void AddToOffer(const Game::InvItem& a_item, Src a_src, std::int32_t a_count);
		// junk: items the player marked (J / the context menu), per save, by the base item. At a merchant one
		// button puts all of it on the deal table (only what can be sold: not worn, not favourite, not a quest
		// item, not player-enchanted, and the merchant takes it). Returns how many kinds went on the table.
		bool IsJunk(const Game::InvItem& a_item) const { return junk_.contains(a_item.formId); }
		void ToggleJunk(const Game::InvItem& a_item);
		bool JunkSellable(const Game::InvItem& a_item) const;
		int  JunkToOffer();
		std::int32_t OfferAvail(const Game::InvItem& a_item, Src a_src) const;
		void ClearOffer();

		void DrawSlot(Game::EquipSlotKind a_slot, const char* a_label, ImVec2 a_size);
		void DrawExtraWorn(ImVec2 a_min, ImVec2 a_max, const std::vector<const Game::InvItem*>& a_extra);
		// paper doll (cells from DollLayout)
		void   BuildDollView(const Game::InvSnapshot& a_snap);
		ImVec2 DollCellPos(int a_col, int a_row) const;
		void   DollGridAt(ImVec2 a_p, int& a_col, int& a_row) const;
		void   DrawDollFrame(ImDrawList* a_dl, ImVec2 a_p0, ImVec2 a_p1, const Game::InvItem* a_item, const Game::InvItem* a_ghost, bool a_hovered, const char* a_label);
		bool   DollWouldRemove(std::uint32_t a_mask, std::uint32_t a_within) const;
		void   DollEquip(const Game::InvItem& a_item, Src a_src);
		void   DrawDollCell(int a_idx, ImVec2 a_pos, ImVec2 a_size);
		void   DrawDollFan();
		void   DrawEditCell(int a_idx, ImVec2 a_pos, ImVec2 a_size);
		void   RenderDollControls(ImVec2 a_s0, ImVec2 a_s1);
		void   RenderDollCellMenu();
		void   RenderLoadoutSwitchers(ImVec2 a_s0, ImVec2 a_s1);
		void   LoadoutKeyButton(int a_idx, float a_w);  // sets Config::LoadoutKey(a_idx)
		void   RenderQuickBar(ImVec2 a_min, ImVec2 a_max);  // quick slots between the hands
		void DrawExtraCell(const Game::InvItem& a_item, float a_size);
		// manual order (drag inside the bag)
		static std::string OrderKey(const Game::InvItem& a_item);
		bool ParseManualOrder(const std::string& a_raw);
		std::string ManualOrderJson() const;
		void MoveInOrder(Game::ItemKey a_what, std::size_t a_cell);
		void BagCellDropTarget(std::size_t a_cell);
		void ArrangeTab();
		std::string TabKey() const;
		void DrawCell(const Game::InvItem& a_item, float a_size, std::int32_t a_count, Src a_src);
		void DrawItemImage(ImDrawList* a_dl, const Game::InvItem& a_item, ImVec2 a_min, ImVec2 a_max, float a_alpha, bool a_queue);
		void ItemTooltip(const Game::InvItem& a_item, Src a_src = Src::Bag);
		void HandleItemInput(const Game::InvItem& a_item, Src a_src);
		void BeginDragSource(const Game::InvItem& a_item, Src a_src, Game::EquipSlotKind a_slot = Game::EquipSlotKind::None);
		void AskDrop(const Game::InvItem& a_item);
		void AskQuantity(const Game::InvItem& a_item, QtyMode a_mode, std::int32_t a_max);
		void Store(const Game::InvItem& a_item, bool a_ask);
		void Take(const Game::InvItem& a_item, bool a_ask);

		// ---- group selection, as files in Explorer: Ctrl+LMB one more / one less, Shift+LMB a range,
		// a frame drawn from empty space; the group is dragged as one (never into a one-item slot)
		bool InSel(Game::ItemKey a_key, Src a_src) const;
		bool GroupSel() const noexcept { return sel_.size() > 1; }
		bool SelectionClick(const Game::InvItem& a_item, Src a_src);  // true: a Ctrl / Shift click, it does nothing else
		std::vector<Game::ItemKey>        PanelOrder(Src a_src) const;
		std::vector<const Game::InvItem*> SelItems() const;
		void MarqueeUpdate(Src a_src);  // inside a grid's child window, after its cells
		void SelectAllIn(Src a_src);
		void StoreGroup();
		void TakeGroup();
		void OfferGroup(Src a_src);
		void DropGroup();
		bool MoveGroupInOrder(Game::ItemKey a_lead, std::size_t a_cell);
		void BeginSelectionFrame();
		struct CellHit
		{
			Game::ItemKey key{ 0 };
			Src           src{ Src::Bag };
			ImVec2        min{}, max{};
		};
		std::vector<Game::ItemKey>                sel_;
		Src                                       selSrc_{ Src::Bag };
		Game::ItemKey                             selAnchor_{ 0 };
		Game::ItemKey                             selPending_{ 0 };  // a plain click on a group member: only it, unless dragged
		Game::InvCategory                         selCat_{ Game::InvCategory::COUNT };
		std::string                               selSearch_;
		std::uint64_t                             selRev_{ 0 };
		std::vector<CellHit>                      cellsNow_;
		std::array<std::vector<Game::ItemKey>, 3> drawnNow_, drawnPrev_;  // cells drawn, per Src
		bool                                      cellHovered_{ false };
		bool                                      marquee_{ false };
		Src                                       marqueeSrc_{ Src::Bag };
		ImGuiID                                   marqueeWin_{ 0 };
		ImVec2                                    marqueeStart_{};  // in the grid's content (scroll-proof)
		std::vector<Game::ItemKey>                marqueeBase_;
		int                                       bagCols_{ 1 };
		int                                       bagLayout_{ 0 };  // this frame's: 0 bag below, 1 a column on the right, 2 on the left
		std::atomic<bool>                         groupSelected_{ false };
		std::atomic<bool>                         clearSelReq_{ false };

		const Game::InvItem* FindItem(Game::ItemKey a_id) const;
		const Game::InvItem* FindContainerItem(Game::ItemKey a_id) const;
		bool                 TransferMode() const;
		void                 RebuildView(const Game::InvSnapshot& a_snap);

		// view state
		Game::InvCategory category_{ Game::InvCategory::All };
		Game::InvSort     sort_{ Game::InvSort::Default };
		bool              sortDesc_{ true };
		std::string       search_;
		std::string       viewSearch_;
		Game::ItemKey        selectedId_{ 0 };
		Game::ItemKey        hoveredId_{ 0 };
		Game::ItemKey        lastHoveredId_{ 0 };
		Game::ItemKey        focusId_{ 0 };
		float             focusTime_{ 0.0f };
		Game::ItemKey        ctxId_{ 0 };
		int                  ctxCell_{ -1 };  // the doll cell the menu was opened on (-1 = none)
		std::atomic<int>     capturingProfileKey_{ -1 };  // PluginConfig::LoadoutKey index waiting for a key
		std::atomic<int>     capturingQuickKey_{ -1 };    // quick slot waiting for a key
		std::atomic<int>     capturingLootKey_{ -1 };     // quick-loot key waiting: 0 take, 1 take all, 2 open
		int                  quickScroll_{ 0 };           // first quick slot shown
		int                  quickCtx_{ -1 };             // quick slot of the open menu
		Game::ItemKey        dropId_{ 0 };
		int               dropCount_{ 1 };
		int               dropMax_{ 1 };
		QtyMode           qtyMode_{ QtyMode::Drop };
		ImVec4            stageRect_{ 0, 0, 0, 0 };
		ImVec2            panelPos_{ 0, 0 };
		ImVec2            panelSize_{ 0, 0 };
		std::vector<ImVec4> panelRects_;            // what counts as the window (dropping outside throws an item out)
		ImVec4            autoRects_[4]{};           // the automatic window's blocks, last frame (the editor starts from them)
		bool              layoutEdit_{ false };
		bool              startLayoutEdit_{ false };
		InvLayout         editLayout_{};
		std::string       editPrevName_;             // [Inventory] layout before the editor opened
		int               layDrag_{ -1 };
		int               layZone_{ 0 };             // 1 left, 2 right, 4 top, 8 bottom; 15 = move
		ImVec2            layMouse0_{};
		InvBlockRect      layRect0_{};
		InvBlockRect      layRects0_[4]{};           // every block when the drag began
		int               layFollow_[4]{};           // edges of the other blocks that follow the dragged edge (glued)
		bool              layGroup_{ false };        // Ctrl-drag: the whole layout moves
		ImVec4            layBarRect_{ 0, 0, 0, 0 };  // the editor's bar, last frame
		bool              layCellDirty_{ false };
		InvTab            blockTab_[2]{ InvTab::Stats, InvTab::Loot };  // the tab each panel block shows
		InvTab            prevTab_[2]{ InvTab::Stats, InvTab::Stats };  // before looting / magic took it over
		bool              wasTransfer_{ false };
		bool              wasMagicPage_{ false };    // the bag's cells changed in a layout with its own: written on close
		char              layName_[64]{};
		bool              stageHole_{ false };
		float             stageReveal_{ 0.0f };
		bool              viewShowWorn_{ false };
		// a spell dragged out of a hand: which hand, and the drag's source (the magic pane's drags have another)
		int               spellDragHand_{ -1 };
		ImGuiID           spellDragSrc_{ 0 };
		int               SpellDragHand(const ImGuiPayload& a_p) const { return spellDragSrc_ != 0 && a_p.SourceId == spellDragSrc_ ? spellDragHand_ : -1; }
		float             contCell_{ 58.0f };
		bool              openCtx_{ false };
		bool              openDrop_{ false };
		bool              openSettings_{ false };
		bool              popupOpen_{ false };
		bool              skinEditor_{ false };
		bool              settingsPanel_{ false };  // the settings window beside the panel
		int               settingsFrame_{ -1 };     // the frame the settings window was last drawn
		int               pendingPage_{ -1 };       // a settings page to show once the window is open (the top menu)
		std::string       favSearch_;
		int               tradeMode_{ 0 };
		Game::InvCategory tradeCat_{ Game::InvCategory::All };  // the merchant's side filter   // 0 Trade (gold balances itself), 1 Barter (the player sets the gold)
		std::unordered_map<Game::ItemKey, std::int32_t> offerBuy_, offerSell_;
		std::int32_t      goldGive_{ 0 }, goldAsk_{ 0 };
		bool              openDealWarn_{ false };
		std::string       dealWarn_;
		Page              lastPage_{ Page::Items };  // for the API's page-changed event
		// paper doll
		struct DollGeo
		{
			ImVec2 o{};
			float  w{ 0 }, h{ 0 };
			ImVec2 ss{};
			float  gap{ 0 };
			float  gapY{ 0 };   // between the rows down the sides (wider when the doll is a tall column)
			float  yBottom{ 0 };
		};
		struct DollView
		{
			struct Offer
			{
				int                  bit{ -1 };
				const Game::InvItem* example{ nullptr };
			};
			std::vector<std::vector<const Game::InvItem*>> perCell;
			std::vector<const Game::InvItem*>              unplaced;
			std::vector<const Game::InvItem*>              worn;
			std::vector<Offer>                             offers;
		};
		DollGeo  dollGeo_{};
		bool     dollTall_{ false };  // the bag is a column beside the doll: the doll stands the whole height
		DollView dollView_{};
		bool     layoutLoaded_{ false };
		bool     editMode_{ false };
		int      editDrag_{ -1 };
		ImVec2   editGrab_{};
		int      editIdx_{ -1 };
		bool     openCellMenu_{ false };
		int      fanCell_{ -1 };
		ImVec2   fanAnchor_{};
		ImVec2   fanAnchorMax_{};
		bool              qtyArmed_{ false };  // keys count only once they were released after the dialog opened
		int               extraPage_{ 0 };
		bool              orderFromSave_{ false };  // this game's save had the order record
		std::unordered_map<std::string, std::unordered_map<std::string, int>> bagPos_;  // tab -> item -> cell
		std::unordered_set<RE::FormID> junk_;  // base forms marked as junk (kept in the order record)
		bool              wantsText_{ false };
		bool              focusSearch_{ false };
		std::atomic<Page> page_{ Page::Items };
		void              RenderPageSwitch(Page a_page);
		float             yaw_{ 0.0f };
		float             pitch_{ 0.0f };
		float             pulse_{ 0.0f };
		float             cellSize_{ 76.0f };
		float             contCellCfg_{ 0.0f };   // Config: the container grid's cell, 0 = from the bag
		float             quickCellCfg_{ 0.0f };  // Config: the quick slots' cell, 0 = the skin's
		float             dollCellCfg_{ 1.0f };   // Config: the doll's cells, a share of what fits
		bool              bagWheeled_{ false };   // the bag's cells changed by the wheel this frame (a layout takes them)
		double            cellSaveAt_{ 0.0 };     // cells changed: written to the layout / the ini then
		int               gridWheelFrame_{ -1 };
		std::string       cellBadge_;             // "Cells 64" near the mouse a moment after the wheel
		std::string       cellBadgeSub_;          // where it is saved, the keys
		double            ctrlDownAt_{ -1.0 };    // Ctrl held since (-1: up)
		bool              ctrlClicked_{ false };  // a click while Ctrl is held: picking items, no hint
		bool              inBlocks_{ false };     // RenderBlocks is drawing a layout
		bool              bagReset_{ false };     // Ctrl + the middle button over the bag of a layout
		double            gearShownAt_{ -1.0 };   // the window opened: the corner gear is bright a moment, then fades
		double            cellBadgeUntil_{ 0.0 };
		void              DrawCellBadge();
		void              FlushCellSizes();

		// --- rows instead of cells (InventoryWindowList.cpp) ---
		// the items as a table: icon, name, type, damage / armour, weight, value, value per weight; the headers sort it.
		// Drawn in the current window (a grid's child), the rows scroll in their own child. a_count: how many to show.
		void RenderItemList(const char* a_id, const std::vector<const Game::InvItem*>& a_items, Src a_src, const std::function<std::int32_t(const Game::InvItem&)>& a_count);
		void DrawRow(const Game::InvItem& a_item, float a_w, float a_h, std::int32_t a_count, Src a_src, const float* a_colX, const bool* a_colOn);
		std::array<std::vector<Game::ItemKey>, 3> listOrder_;  // the rows' order (Shift ranges, Ctrl+A follow it)
		std::array<int, 3>                        listFrame_{ -1, -1, -1 };

		std::uint64_t                         viewRev_{ 0 };
		Game::InvCategory                     viewCat_{ Game::InvCategory::COUNT };
		Game::InvSort                         viewSort_{ Game::InvSort::COUNT };
		bool                                  viewDesc_{ false };
		std::vector<const Game::InvItem*>     view_;
		std::unordered_map<Game::ItemKey, std::size_t> index_;
	};
}
