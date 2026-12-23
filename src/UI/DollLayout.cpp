#include "UI/DollLayout.h"
#include "UI/Localization.h"
#include "Utils/FormUtils.h"
#include <nlohmann/json.hpp>

namespace Elerium::UI
{
	namespace
	{
		constexpr std::uint32_t Bit(int a_slotNo) { return 1u << (a_slotNo - 30); }

		// The order of importance an item is filed by: the body, the head, the hands, the feet,
		// the shield, the jewellery, then the vanilla odds and the mod slots by number. A robe
		// with a hood (30+31+32) lands on the body; a ring parked on a mod slot lands on the ring.
		constexpr int kPriority[] = { 32, 30, 33, 37, 39, 36, 35, 42, 43, 34, 38, 31, 41,
			44, 45, 46, 47, 48, 49, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 40, 50, 51 };

		// never offered as a cell of their own: the game's dismemberment slots
		constexpr std::uint32_t kNeverOffer = Bit(50) | Bit(51);

		std::filesystem::path LayoutPath()
		{
			return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "doll_layout.json";
		}

		const char* KindName(DollCellKind a_k)
		{
			switch (a_k) {
			case DollCellKind::RightHand: return "right";
			case DollCellKind::LeftHand: return "left";
			case DollCellKind::Ammo: return "ammo";
			default: return "biped";
			}
		}

		DollCellKind KindFrom(std::string_view a_s)
		{
			if (a_s == "right") return DollCellKind::RightHand;
			if (a_s == "left") return DollCellKind::LeftHand;
			if (a_s == "ammo") return DollCellKind::Ammo;
			return DollCellKind::Biped;
		}
	}

	DollLayout* DollLayout::GetSingleton()
	{
		static DollLayout instance;
		return &instance;
	}

	void DollLayout::ResetToDefault()
	{
		constexpr int B = kSideRows;  // the bottom row
		auto biped = [](const char* a_id, std::uint32_t a_slots, int a_col, int a_row) {
			return DollCell{ a_id, {}, DollCellKind::Biped, a_slots, a_col, a_row, true };
		};
		cells_ = {
			// armour down the left
			biped("head", Bit(30) | Bit(31) | Bit(41), 0, 0),
			biped("body", Bit(32), 0, 1),
			biped("hands", Bit(33), 0, 2),
			biped("forearms", Bit(34), 0, 3),
			biped("feet", Bit(37), 0, 4),
			biped("calves", Bit(38), 0, 5),
			// jewellery down the right
			biped("circlet", Bit(42), -1, 0),
			biped("amulet", Bit(35), -1, 1),
			biped("ring", Bit(36), -1, 2),
			biped("ears", Bit(43), -1, 3),
			DollCell{ "ammo", {}, DollCellKind::Ammo, 0, -1, 4, true },
			// hands at the bottom
			DollCell{ "right", {}, DollCellKind::RightHand, 0, 0, B, true },
			DollCell{ "left", {}, DollCellKind::LeftHand, 0, -2, B, true },
			biped("shield", Bit(39), -1, B),
			// the slots mods use most (back, cloak, belt, pouches...) in the outer column
			biped("c59", Bit(59), -2, 0),
			biped("c48", Bit(48), -2, 1),
			biped("c57", Bit(57), -2, 2),
			biped("c53", Bit(53), -2, 3),
			biped("c47", Bit(47), -2, 4),
		};
		dismissed_ = 0;
	}

	void DollLayout::Load()
	{
		loaded_ = true;
		ResetToDefault();
		std::ifstream in(LayoutPath(), std::ios::binary);
		if (!in) return;
		const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		const auto        j = nlohmann::json::parse(raw, nullptr, false, true);
		if (!j.is_object() || !j.contains("cells") || !j["cells"].is_array()) return;
		try {
			std::vector<DollCell> loaded;
			for (const auto& c : j["cells"]) {
				if (!c.is_object()) continue;
				DollCell cell;
				cell.id = c.value("id", std::string{});
				cell.name = c.value("name", std::string{});
				cell.kind = KindFrom(c.value("kind", std::string("biped")));
				cell.slots = c.value("slots", 0u);
				cell.col = std::clamp(c.value("col", 0), kMinCol, kMaxCol);
				cell.row = std::clamp(c.value("row", 0), 0, kSideRows);
				if (cell.id.empty()) continue;
				loaded.push_back(std::move(cell));
			}
			// every vanilla cell stays: one missing from the file comes back where it was
			for (const auto& def : cells_) {
				auto it = std::ranges::find(loaded, def.id, &DollCell::id);
				if (it == loaded.end()) {
					loaded.push_back(def);
				} else {
					it->builtin = true;
					it->kind = def.kind;
				}
			}
			cells_ = std::move(loaded);
			dismissed_ = j.value("dismissed", 0u);
		} catch (const nlohmann::json::exception& e) {
			logger::error("[Doll] doll_layout.json has a value of the wrong type ({}); default layout.", e.what());
			ResetToDefault();
		}
		logger::info("[Doll] layout: {} cells.", cells_.size());
	}

	void DollLayout::Save() const
	{
		nlohmann::json j;
		j["version"] = 1;
		j["dismissed"] = dismissed_;
		auto& arr = j["cells"] = nlohmann::json::array();
		for (const auto& c : cells_) {
			arr.push_back({ { "id", c.id }, { "name", c.name }, { "kind", KindName(c.kind) }, { "slots", c.slots }, { "col", c.col }, { "row", c.row } });
		}
		FormUtils::WriteTextFileAtomicAsync(LayoutPath(), j.dump(1));
	}

	int DollLayout::CellForBit(int a_bit) const
	{
		if (a_bit < 0 || a_bit > 31) return -1;
		for (std::size_t i = 0; i < cells_.size(); ++i) {
			if (cells_[i].kind == DollCellKind::Biped && ((cells_[i].slots >> a_bit) & 1u)) return static_cast<int>(i);
		}
		return -1;
	}

	std::uint32_t DollLayout::CoveredMask() const
	{
		std::uint32_t m = 0;
		for (const auto& c : cells_) {
			if (c.kind == DollCellKind::Biped) m |= c.slots;
		}
		return m;
	}

	int DollLayout::PrimaryBit(std::uint32_t a_mask) const
	{
		for (const int s : kPriority) {
			const int b = s - 30;
			if (((a_mask >> b) & 1u) && CellForBit(b) >= 0) return b;
		}
		return -1;
	}

	int DollLayout::OfferBit(std::uint32_t a_mask)
	{
		const std::uint32_t m = a_mask & ~kNeverOffer;
		for (const int s : kPriority) {
			if ((m >> (s - 30)) & 1u) return s - 30;
		}
		return -1;
	}

	bool DollLayout::IsFree(int a_col, int a_row, int a_except) const
	{
		for (std::size_t i = 0; i < cells_.size(); ++i) {
			if (static_cast<int>(i) == a_except) continue;
			if (cells_[i].col == a_col && cells_[i].row == a_row) return false;
		}
		return true;
	}

	bool DollLayout::FindFree(int& a_col, int& a_row) const
	{
		// outer columns first, then the inner ones, then the bottom row
		for (const int col : { -1, 0, -2, 1, -3, 2 }) {
			for (int row = 0; row < kSideRows; ++row) {
				if (IsFree(col, row)) {
					a_col = col;
					a_row = row;
					return true;
				}
			}
		}
		for (const int col : { 1, -3, 2 }) {
			if (IsFree(col, kSideRows)) {
				a_col = col;
				a_row = kSideRows;
				return true;
			}
		}
		return false;
	}

	int DollLayout::AddCell(std::uint32_t a_slots, int a_col, int a_row, std::string a_name)
	{
		// a slot lives in one cell only: take it out of wherever it was
		for (auto& c : cells_) {
			if (c.kind == DollCellKind::Biped) c.slots &= ~a_slots;
		}
		std::string id = "c";
		for (int b = 0; b < 32; ++b) {
			if ((a_slots >> b) & 1u) {
				id += std::to_string(30 + b);
				break;
			}
		}
		while (std::ranges::find(cells_, id, &DollCell::id) != cells_.end()) id += "_";
		cells_.push_back(DollCell{ id, std::move(a_name), DollCellKind::Biped, a_slots, std::clamp(a_col, kMinCol, kMaxCol),
			std::clamp(a_row, 0, kSideRows), false });
		for (int b = 0; b < 32; ++b) {
			if ((a_slots >> b) & 1u) Undismiss(b);
		}
		return static_cast<int>(cells_.size()) - 1;
	}

	void DollLayout::RemoveCell(int a_idx)
	{
		if (a_idx < 0 || a_idx >= static_cast<int>(cells_.size()) || cells_[a_idx].builtin) return;
		cells_.erase(cells_.begin() + a_idx);
	}

	void DollLayout::Dismiss(int a_bit)
	{
		if (a_bit >= 0 && a_bit < 32) dismissed_ |= 1u << a_bit;
	}

	void DollLayout::Undismiss(int a_bit)
	{
		if (a_bit >= 0 && a_bit < 32) dismissed_ &= ~(1u << a_bit);
	}

	std::string DollLayout::DisplayName(const DollCell& a_cell) const
	{
		if (!a_cell.name.empty()) return a_cell.name;
		struct Def { const char* id; TrPair name; };
		static constexpr Def kDefs[] = {
			{ "head", TrP("Head", "Голова") }, { "body", TrP("Body", "Тело") }, { "hands", TrP("Hands", "Кисти") },
			{ "forearms", TrP("Forearms", "Предплечья") }, { "feet", TrP("Feet", "Ступни") }, { "calves", TrP("Calves", "Икры") },
			{ "circlet", TrP("Circlet", "Венец") }, { "amulet", TrP("Amulet", "Амулет") }, { "ring", TrP("Ring", "Кольцо") },
			{ "ears", TrP("Ears", "Уши") }, { "ammo", TrP("Ammo", "Стрелы") }, { "right", TrP("Right", "Правая") },
			{ "left", TrP("Left", "Левая") }, { "shield", TrP("Shield", "Щит") },
		};
		for (const auto& d : kDefs) {
			if (a_cell.id == d.id) return d.name();
		}
		for (int b = 0; b < 32; ++b) {
			if ((a_cell.slots >> b) & 1u) return SlotName(30 + b);
		}
		return "?";
	}

	// What the body slots are used for: vanilla's own, and for 44-60 the convention most mods follow.
	const char* DollLayout::SlotName(int a_slotNo)
	{
		switch (a_slotNo) {
		case 30: return Tr("Head", "Голова");
		case 31: return Tr("Hair", "Волосы");
		case 32: return Tr("Body", "Тело");
		case 33: return Tr("Hands", "Кисти");
		case 34: return Tr("Forearms", "Предплечья");
		case 35: return Tr("Amulet", "Амулет");
		case 36: return Tr("Ring", "Кольцо");
		case 37: return Tr("Feet", "Ступни");
		case 38: return Tr("Calves", "Икры");
		case 39: return Tr("Shield", "Щит");
		case 40: return Tr("Tail", "Хвост");
		case 41: return Tr("Long hair", "Длинные волосы");
		case 42: return Tr("Circlet", "Венец");
		case 43: return Tr("Ears", "Уши");
		case 44: return Tr("Face / mouth", "Лицо, рот");
		case 45: return Tr("Neck", "Шея");
		case 46: return Tr("Chest, outer (cloaks)", "Грудь, верх (плащи)");
		case 47: return Tr("Back", "Спина");
		case 48: return Tr("Misc", "Разное");
		case 49: return Tr("Pelvis, outer", "Таз, верх");
		case 50: return Tr("Decapitated head", "Отрубленная голова");
		case 51: return Tr("Decapitation", "Обезглавливание");
		case 52: return Tr("Pelvis, under", "Таз, низ");
		case 53: return Tr("Leg, outer", "Нога, верх");
		case 54: return Tr("Leg, under", "Нога, низ");
		case 55: return Tr("Face, jewellery", "Лицо, украшения");
		case 56: return Tr("Chest, under", "Грудь, низ");
		case 57: return Tr("Shoulders", "Плечи");
		case 58: return Tr("Arm, under", "Рука, низ");
		case 59: return Tr("Arm, outer", "Рука, верх");
		case 60: return Tr("Misc 2", "Разное 2");
		case 61: return Tr("Effects", "Эффекты");
		default: return "?";
		}
	}

	std::string DollLayout::SlotList(std::uint32_t a_mask, bool a_withNames)
	{
		std::string out;
		for (int b = 0; b < 32; ++b) {
			if (!((a_mask >> b) & 1u)) continue;
			if (!out.empty()) out += ", ";
			out += std::to_string(30 + b);
			if (a_withNames) {
				out += " ";
				out += SlotName(30 + b);
			}
		}
		return out;
	}
}
