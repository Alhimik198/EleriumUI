#pragma once

// Private to the inventory window's files (InventoryWindow*.cpp): the small drawing helpers, the
// named colours of the window skin and the drag payloads they share. Internal linkage, one copy a file.
#include "UI/InventoryWindow.h"
#include "API/EleriumApiServer.h"
#include "UI/MenuSkin.h"
#include <imgui_internal.h>
#include "Core/Config.h"
#include "HUD/IconRenderer.h"
#include "Game/PlayerPreview.h"
#include "HUD/ItemCapture.h"
#include "UI/InventoryMenu.h"
#include "UI/DollLayout.h"
#include "UI/MagicWindow.h"
#include "UI/CraftWindow.h"
#include "Game/QuickSlots.h"
#include "Game/CraftModel.h"
#include "Game/TemperModel.h"
#include "Game/AlchemyModel.h"
#include "Game/Loadouts.h"
#include "UI/Localization.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "Core/MainTask.h"
#include "UI/HotkeyManager.h"
#include "UI/LootPanel.h"
#include "UI/TweenWindow.h"
#include "UI/SleepWaitWindow.h"
#include "Utils/KeyCodes.h"
#include <nlohmann/json.hpp>
#include "UI/WheelCombo.h"
#include "UI/SettingsCenter.h"
#include "UI/OverlayRenderer.h"

namespace Elerium::UI
{
	namespace
	{
		using Game::EquipSlotKind;
		using Game::InvCategory;
		using Game::InvItem;
		using Game::InvSort;
		using Game::InventoryModel;

		constexpr const char* kDragPayload = "ELUI_INV_ITEM2";
		constexpr const char* kQuickPayload = "ELUI_QSLOT";  // an int: the quick slot dragged
		// the named colours follow the window skin (references into the live skin, MenuSkin.h)
		const ImVec4&         kCanDrop = MS().canDrop;
		const ImVec4&         kEnchanted = MS().enchanted;
		const ImVec4&         kQuest = MS().quest;
		const ImVec4&         kStolen = MS().stolen;
		const ImVec4&         kGoldText = MS().gold;
		const ImVec4&         kWorn = MS().worn;

		inline ImU32 Col(const ImVec4& a_c, float a_alpha = 1.0f)
		{
			return ImGui::GetColorU32(ImVec4(a_c.x, a_c.y, a_c.z, a_c.w * a_alpha));
		}

		inline ImVec4 RarityColor(const InvItem& a_it)
		{
			if (a_it.quest) return kQuest;
			if (a_it.enchanted) return kEnchanted;
			return Theme::kMuted;
		}

		inline HUD::IconId CategoryIcon(InvCategory a_cat)
		{
			using I = HUD::IconId;
			switch (a_cat) {
			case InvCategory::Weapons: return I::Sword;
			case InvCategory::Armor: return I::Armor;
			case InvCategory::Clothing: return I::Armor;
			case InvCategory::Jewelry: return I::XpStar;
			case InvCategory::Potions: return I::Potion;
			case InvCategory::Food: return I::Food;
			case InvCategory::Ingredients: return I::MagicRestore;
			case InvCategory::Books: return I::MagicIllus;
			case InvCategory::Scrolls: return I::MagicAlter;
			case InvCategory::SoulGems: return I::MagicConjur;
			case InvCategory::Ammo: return I::Ammo;
			case InvCategory::Keys: return I::LootBag;
			case InvCategory::Misc: return I::LootBag;
			default: return I::LootBag;
			}
		}

		// How much larger than usual the words are ([General] ui_scale, the text size): heights that hold them grow along.
		// 1 at the usual size and below it
		inline float Big() { return std::max(1.0f, ImGui::GetFontSize() / 17.5f); }

		// words in a_width: smaller letters when they do not fit (to 60 %), then cut at the end. a_align 0 left, 0.5, 1 right
		inline void TextFit(ImDrawList* a_dl, ImVec2 a_pos, float a_width, float a_height, float a_align, ImU32 a_col, const char* a_txt)
		{
			const float  full = ImGui::GetFontSize();
			const float  w = ImGui::CalcTextSize(a_txt).x;
			const float  size = w > a_width && w > 0.0f ? std::max(full * 0.6f, std::floor(full * a_width / w)) : full;
			const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, a_txt);
			const ImVec2 p(a_pos.x + std::max(0.0f, a_width - ts.x) * a_align, a_pos.y + (a_height - ts.y) * 0.5f);
			const ImVec4 clip(a_pos.x, a_pos.y - full, a_pos.x + a_width, a_pos.y + a_height + full);
			a_dl->AddText(ImGui::GetFont(), size, p, a_col, a_txt, nullptr, 0.0f, ts.x > a_width + 0.5f ? &clip : nullptr);
		}

		inline void TextShadowed(ImDrawList* a_dl, ImVec2 a_pos, ImU32 a_col, const char* a_txt)
		{
			a_dl->AddText(ImVec2(a_pos.x + 1.0f, a_pos.y + 1.0f), SkinIsLight() ? IM_COL32(255, 252, 244, 150) : IM_COL32(0, 0, 0, 200), a_txt);
			a_dl->AddText(a_pos, a_col, a_txt);
		}

		inline void Glow(ImDrawList* a_dl, ImVec2 a_min, ImVec2 a_max, const ImVec4& a_c, float a_round, float a_strength)
		{
			a_strength *= MS().glow;
			if (a_strength <= 0.01f) return;
			for (int i = 3; i >= 1; --i) {
				const float g = static_cast<float>(i) * 1.6f;
				a_dl->AddRect(ImVec2(a_min.x - g, a_min.y - g), ImVec2(a_max.x + g, a_max.y + g),
					Col(a_c, a_strength * (0.10f + 0.07f * (3 - i))), a_round + g, 0, 2.0f);
			}
			a_dl->AddRect(a_min, a_max, Col(a_c, 0.85f * a_strength), a_round, 0, 1.5f);
		}

		struct DragPayload
		{
			Game::ItemKey id{ 0 };
			EquipSlotKind slot{ EquipSlotKind::None };
			std::uint8_t  src{ 0 };    // InventoryWindow::Src
			std::uint8_t  group{ 0 };  // the whole selection rides with id (the item under the cursor)
		};

		// an item's whole 64-bit key as its ImGui id (folding it to 32 bits could give two items one id)
		inline void PushKeyId(Game::ItemKey a_key, std::uint32_t a_salt = 0)
		{
			const std::uint64_t k[2] = { a_key, a_salt };
			ImGui::PushID(reinterpret_cast<const char*>(k), reinterpret_cast<const char*>(k) + sizeof(k));
		}

		// any item drag, a group too: for the bag, the container, the deal table, the discard zone
		inline const DragPayload* PeekAnyDrag()
		{
			const auto* p = ImGui::GetDragDropPayload();
			if (!p || !p->IsDataType(kDragPayload) || p->DataSize != sizeof(DragPayload)) return nullptr;
			return static_cast<const DragPayload*>(p->Data);
		}

		inline const DragPayload* AcceptAnyDrag()
		{
			const auto* p = ImGui::AcceptDragDropPayload(kDragPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
			if (!p || p->DataSize != sizeof(DragPayload)) return nullptr;
			return static_cast<const DragPayload*>(p->Data);
		}

		// one item only: slots, hands, quick slots, the doll... a group is not offered to them
		inline const DragPayload* PeekDrag()
		{
			const auto* d = PeekAnyDrag();
			return d && !d->group ? d : nullptr;
		}

		inline const DragPayload* AcceptDrag()
		{
			const auto* d = AcceptAnyDrag();
			return d && !d->group ? d : nullptr;
		}

		inline std::string Diff(float a_new, float a_old)
		{
			const float d = a_new - a_old;
			if (std::fabs(d) < 0.05f) return {};
			return std::format(" ({}{:.0f})", d > 0 ? "+" : "", d);
		}
	}

	// ------------------------------------------------------------------ layout
	// Character-sheet layout: [character column | equipment around a 3D stage] on top,
	// [category tabs] [item grid] [currency footer] below.

	namespace
	{
		const ImVec4& kFrame = MS().frame;
		const ImVec4& kTabActive = MS().tabTop;

		inline void Frame(ImDrawList* a_dl, ImVec2 a_min, ImVec2 a_max, float a_alpha = 1.0f, float a_round = 3.0f)
		{
			a_dl->AddRect(a_min, a_max, Col(kFrame, 0.55f * a_alpha), a_round, 0, 1.0f);
		}

		inline void HLine(ImDrawList* a_dl, float a_x0, float a_x1, float a_y)
		{
			const float mid = (a_x0 + a_x1) * 0.5f;
			a_dl->AddRectFilledMultiColor(ImVec2(a_x0, a_y), ImVec2(mid, a_y + 1), Col(kFrame, 0.0f), Col(kFrame, 0.6f), Col(kFrame, 0.6f), Col(kFrame, 0.0f));
			a_dl->AddRectFilledMultiColor(ImVec2(mid, a_y), ImVec2(a_x1, a_y + 1), Col(kFrame, 0.6f), Col(kFrame, 0.0f), Col(kFrame, 0.0f), Col(kFrame, 0.6f));
			a_dl->AddQuadFilled(ImVec2(mid, a_y - 3), ImVec2(mid + 3, a_y + 0.5f), ImVec2(mid, a_y + 4), ImVec2(mid - 3, a_y + 0.5f), Col(kFrame, 0.9f));
		}
	}

	// ------------------------------------------------------------------ paper doll
	// Cells from DollLayout round the stage. Each worn piece is filed in the cell of its most
	// important body slot (DollLayout::PrimaryBit); its other slots' cells show it ghosted. Pieces
	// with no cell for any of their slots sit in the "Other" row, and the slot is offered as a new
	// cell the player can drag onto the doll.

	namespace
	{
		constexpr const char* kSlotChipPayload = "ELUI_DOLL_SLOT";

		// junk: a small bin, a_bl = its bottom-left corner
		inline void DrawJunkMark(ImDrawList* a_dl, ImVec2 a_bl, float a_s)
		{
			const ImU32 c = IM_COL32(205, 160, 105, 235), sh = IM_COL32(0, 0, 0, 200);
			const float w = a_s * 0.78f;
			const ImVec2 b0(a_bl.x + (a_s - w) * 0.5f, a_bl.y - a_s * 0.78f), b1(a_bl.x + (a_s + w) * 0.5f, a_bl.y);
			a_dl->AddRectFilled(ImVec2(b0.x - 1, b0.y - a_s * 0.22f - 1), ImVec2(b1.x + 1, b1.y + 1), sh, 2.0f);
			a_dl->AddRectFilled(b0, b1, c, 1.5f);
			a_dl->AddRectFilled(ImVec2(a_bl.x, b0.y - a_s * 0.2f), ImVec2(a_bl.x + a_s, b0.y - a_s * 0.06f), c, 1.0f);
			for (int i = 1; i < 3; ++i) {
				const float x = b0.x + w * i / 3.0f;
				a_dl->AddLine(ImVec2(x, b0.y + 2), ImVec2(x, b1.y - 2), sh, 1.0f);
			}
		}

		inline bool IsWearable(const InvItem& a_it)
		{
			return (a_it.category == InvCategory::Armor || a_it.category == InvCategory::Clothing || a_it.category == InvCategory::Jewelry) && a_it.slotMask != 0;
		}

		inline int PopCount(std::uint32_t a_v) { return std::popcount(a_v); }
	}
}
