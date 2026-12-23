#include "UI/EditorPanels.h"
#include "UI/Bundles.h"
#include "API/EleriumApiServer.h"
#include "Core/Config.h"
#include "Core/SessionManager.h"
#include "Game/CombatTracker.h"
#include "Game/DataBindingProvider.h"
#include "Game/GameTelemetry.h"
#include "Game/ProfileAutoSwitcher.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/SkinManager.h"
#include "UI/Localization.h"
#include "UI/ShareSet.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "UI/WheelCombo.h"

namespace Elerium::UI::EditorPanels
{
	namespace
	{
		bool ColorEdit4Row(const char* a_label, ImVec4& a_col)
		{
			return ImGui::ColorEdit4(a_label, &a_col.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_DisplayHex);
		}
	}

	void RenderDataBindingInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty)
	{
		auto& bind = a_edited.dataBinding;
		static char s_globalSearch[128] = "";

		ImGui::Separator();
		ImGui::TextColored(Theme::kAccent, "%s", Tr("Data Binding Source", "Источник данных виджета"));

		int srcIdx = static_cast<int>(bind.sourceKind);
		if (UI::BeginComboW(Tr("Source Type", "Тип источника"), HUD::DataSourceKindName(bind.sourceKind))) {
			for (int i = 0; i <= static_cast<int>(HUD::DataSourceKind::InventoryItemCount); ++i) {
				const auto sk = static_cast<HUD::DataSourceKind>(i);
				if (UI::ComboItem(HUD::DataSourceKindName(sk), i == srcIdx)) {
					bind.sourceKind = sk;
					a_dirty = true;
				}
			}
			UI::EndComboW();
		}

		if (bind.sourceKind == HUD::DataSourceKind::TESGlobal) {
			if (ImGui::InputTextWithHint(Tr("Global EDID / FormID", "Global EDID / FormID"),
					"Survival_HungerNeedValue", &bind.globalEdid)) {
				a_edited.customGlobalEdid = bind.globalEdid;
				a_dirty = true;
			}
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Browse...", "Обзор..."))) {
				ImGui::OpenPopup("GlobalPickerPopup");
			}

			if (ImGui::BeginPopup("GlobalPickerPopup")) {
				ImGui::SetNextItemWidth(280.0f);
				ImGui::InputTextWithHint("##globFilter", Tr("Filter EditorID...", "Фильтр EditorID..."), s_globalSearch, sizeof(s_globalSearch));
				ImGui::Separator();
				const auto& cat = Game::DataBindingProvider::GetSingleton()->GetGlobalCatalog();
				if (ImGui::BeginChild("GlobCatalogScroll", ImVec2(360.0f, 240.0f), true)) {
					int shown = 0;
					for (const auto& entry : cat) {
						if (s_globalSearch[0] != '\0' && !FormUtils::IContains(entry.edid, s_globalSearch)) {
							continue;
						}
						if (++shown > 120) {
							ImGui::TextDisabled(Tr("... refine search to see more ...", "... уточните фильтр ..."));
							break;
						}
						const float val = entry.ptr ? entry.ptr->value : 0.0f;
						char rowBuf[192];
						std::snprintf(rowBuf, sizeof(rowBuf), "%s  [%.2f]###g_%08X", entry.edid.c_str(), val, entry.formId);
						if (ImGui::Selectable(rowBuf)) {
							bind.globalEdid = entry.edid;
							a_edited.customGlobalEdid = entry.edid;
							a_dirty = true;
							ImGui::CloseCurrentPopup();
						}
					}
				}
				ImGui::EndChild();
				ImGui::EndPopup();
			}
		} else if (bind.sourceKind == HUD::DataSourceKind::ActorValue ||
		           bind.sourceKind == HUD::DataSourceKind::ActorValuePctOfMax) {
			const auto cat = Game::DataBindingProvider::GetActorValueCatalog();
			const char* curName = Tr("Custom ActorValue", "Свой ActorValue");
			for (const auto& item : cat) {
				if (item.id == bind.actorValueId) { curName = item.name(); break; }
			}
			if (UI::BeginComboW(Tr("ActorValue Stat", "Параметр ActorValue"), curName)) {
				for (const auto& item : cat) {
					char itemLbl[128];
					std::snprintf(itemLbl, sizeof(itemLbl), "[%s] %s (%u)", item.category(), item.name(), item.id);
					if (UI::ComboItem(itemLbl, item.id == bind.actorValueId)) {
						bind.actorValueId = item.id;
						bind.minVal = item.defaultMin;
						bind.maxVal = item.defaultMax;
						a_edited.customMin = bind.minVal;
						a_edited.customMax = bind.maxVal;
						a_dirty = true;
					}
				}
				UI::EndComboW();
			}
			int avRaw = static_cast<int>(bind.actorValueId);
			if (ImGui::InputInt(Tr("ActorValue ID (0..163)", "ID ActorValue (0..163)"), &avRaw)) {
				bind.actorValueId = static_cast<std::uint32_t>(std::clamp(avRaw, 0, 163));
				a_dirty = true;
			}
		} else if (bind.sourceKind == HUD::DataSourceKind::SurvivalPreset) {
			int spIdx = static_cast<int>(bind.survivalPreset);
			if (UI::BeginComboW(Tr("Survival Need", "Параметр выживания"), HUD::SurvivalPresetName(bind.survivalPreset))) {
				for (int i = 0; i <= static_cast<int>(HUD::SurvivalPreset::WarmthRating); ++i) {
					const auto sp = static_cast<HUD::SurvivalPreset>(i);
					if (UI::ComboItem(HUD::SurvivalPresetName(sp), i == spIdx)) {
						bind.survivalPreset = sp;
						bind.stages = Game::DataBindingProvider::GetDefaultStagesForSurvival(sp);
						a_dirty = true;
					}
				}
				UI::EndComboW();
			}
			if (ImGui::SmallButton(Tr("Populate Default Stages", "Заполнить стадии по умолчанию"))) {
				bind.stages = Game::DataBindingProvider::GetDefaultStagesForSurvival(bind.survivalPreset);
				a_dirty = true;
			}
		} else if (bind.sourceKind == HUD::DataSourceKind::ComputedStat) {
			int csIdx = static_cast<int>(bind.computedStat);
			if (UI::BeginComboW(Tr("Computed Stat", "Вычисляемый стат"), HUD::ComputedStatName(bind.computedStat))) {
				for (int i = 0; i <= static_cast<int>(HUD::ComputedStatKind::PoisonResist); ++i) {
					const auto cs = static_cast<HUD::ComputedStatKind>(i);
					if (UI::ComboItem(HUD::ComputedStatName(cs), i == csIdx)) {
						bind.computedStat = cs;
						a_dirty = true;
					}
				}
				UI::EndComboW();
			}
		} else if (bind.sourceKind == HUD::DataSourceKind::InventoryItemCount) {
			a_dirty |= ImGui::InputTextWithHint(Tr("Item EditorID or Mod|Hex", "EditorID или Mod.esp|0xHex"),
				"Lockpick", &bind.itemFormSpec);
		}

		if (ImGui::DragFloat(Tr("Range Min", "Мин. шкалы"), &bind.minVal, 1.0f)) {
			a_edited.customMin = bind.minVal;
			a_dirty = true;
		}
		if (ImGui::DragFloat(Tr("Range Max", "Макс. шкалы"), &bind.maxVal, 1.0f)) {
			a_edited.customMax = bind.maxVal;
			a_dirty = true;
		}
		a_dirty |= ImGui::Checkbox(Tr("Invert Fill (1 - pct)", "Инвертировать заполнение"), &bind.invertFill);

		int fmtIdx = static_cast<int>(bind.valueFormat);
		if (UI::BeginComboW(Tr("Value Format", "Формат текста"), HUD::ValueFormatName(bind.valueFormat))) {
			for (int i = 0; i <= static_cast<int>(HUD::ValueFormat::StageAndValue); ++i) {
				const auto vf = static_cast<HUD::ValueFormat>(i);
				if (UI::ComboItem(HUD::ValueFormatName(vf), i == fmtIdx)) {
					bind.valueFormat = vf;
					a_dirty = true;
				}
			}
			UI::EndComboW();
		}

		if (ImGui::TreeNode(Tr("Threshold Stages & Colors", "Стадии и цвета порогов"))) {
			if (ImGui::SmallButton(Tr("+ Add Stage", "+ Добавить стадию"))) {
				bind.stages.push_back({ 0.50f, "Stage", ImVec4(0.95f, 0.72f, 0.24f, 1.0f) });
				a_dirty = true;
			}
			int removeIdx = -1;
			for (int i = 0; i < static_cast<int>(bind.stages.size()); ++i) {
				ImGui::PushID(i);
				auto& st = bind.stages[static_cast<std::size_t>(i)];
				ImGui::SetNextItemWidth(65.0f);
				a_dirty |= ImGui::SliderFloat("##pct", &st.minPct, 0.0f, 1.0f, "%.2f");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(110.0f);
				a_dirty |= ImGui::InputText("##lbl", &st.label);
				ImGui::SameLine();
				a_dirty |= ImGui::ColorEdit4("##col", &st.color.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
				ImGui::SameLine();
				if (ImGui::SmallButton("X")) removeIdx = i;
				ImGui::PopID();
			}
			if (removeIdx >= 0) {
				bind.stages.erase(bind.stages.begin() + removeIdx);
				a_dirty = true;
			}
			ImGui::TreePop();
		}
	}

	void RenderItemWidgetInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty)
	{
		auto& o = a_edited.itemOpts;
		ImGui::Separator();
		ImGui::TextColored(Theme::kAccent, "%s", Tr("Icons, Thumbnails & Slot Details", "Иконки, миниатюры и детали слотов"));

		if (a_edited.kind == HUD::WidgetKind::QuickSlotBar) {
			// the quick slot bar: which slots, how big, what is written on them
			a_dirty |= ImGui::SliderFloat(Tr("Slot size (px)", "Размер слота (px)"), &o.iconSize, 20.0f, 120.0f, "%.0f px");
			a_dirty |= ImGui::SliderFloat(Tr("Spacing (px)", "Промежуток (px)"), &o.slotSpacing, 0.0f, 30.0f, "%.0f px");
			int first = o.quickFirst + 1;
			if (ImGui::SliderInt(Tr("First slot", "Первый слот"), &first, 1, 20)) {
				o.quickFirst = first - 1;
				a_dirty = true;
			}
			a_dirty |= ImGui::SliderInt(Tr("Slots shown", "Сколько слотов"), &o.quickCount, 1, 20);
			a_dirty |= ImGui::Checkbox(Tr("Vertical", "Вертикально"), &o.vertical);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Empty slots", "Пустые слоты"), &o.showEmpty);
			a_dirty |= ImGui::Checkbox(Tr("Keys", "Клавиши"), &o.showKeys);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Counts", "Количество"), &o.showCounts);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Names", "Названия"), &o.showNames);
			a_dirty |= ImGui::Checkbox(Tr("3D icons", "3D-иконки"), &o.use3DIcons);
			if (a_dirty) HUD::FitSlotSquares(a_edited);  // the box always hugs the slots
			ImGui::TextDisabled("%s", Tr("Fill the slots in the inventory (the bar between the hands); keys: right-click a slot there.",
			                            "Слоты заполняются в инвентаре (полоса между руками); клавиши: ПКМ по слоту там."));
			return;
		}

		const bool equip = a_edited.kind == HUD::WidgetKind::EquipSlotWidget || a_edited.kind == HUD::WidgetKind::EquipmentSummary;
		const bool effects = a_edited.kind == HUD::WidgetKind::ActiveEffectsList;

		// the modes a kind draws differently: the effects list knows text, icons and both
		int dmIdx = static_cast<int>(o.displayMode);
		if (UI::BeginComboW(Tr("Display Mode", "Режим отображения"), HUD::DisplayModeName(o.displayMode))) {
			for (int i = 0; i <= static_cast<int>(HUD::DisplayMode::SlotSquares); ++i) {
				const auto dm = static_cast<HUD::DisplayMode>(i);
				if (effects && dm != HUD::DisplayMode::TextOnly && dm != HUD::DisplayMode::IconOnly && dm != HUD::DisplayMode::IconAndText && i != dmIdx) continue;
				if (UI::ComboItem(HUD::DisplayModeName(dm), i == dmIdx)) {
					o.displayMode = dm;
					// the cross is a display mode; the old "cross" slot would keep it over any other mode
					if (o.slotTarget == HUD::EquipSlotTarget::LoadoutCross) o.slotTarget = HUD::EquipSlotTarget::AllSummary;
					a_dirty = true;
				}
			}
			UI::EndComboW();
		}

		if (effects) {
			a_dirty |= ImGui::SliderFloat(Tr("Icon Size (px)", "Размер иконки (px)"), &o.iconSize, 12.0f, 52.0f, "%.0f px");
			return;
		}
		if (!equip) return;

		const auto dm = o.displayMode;
		const bool squares = dm == HUD::DisplayMode::SlotSquares;
		const bool cross = !squares && (dm == HUD::DisplayMode::DiamondCross || o.slotTarget == HUD::EquipSlotTarget::LoadoutCross);
		const bool iconOnly = !squares && !cross && dm == HUD::DisplayMode::IconOnly;
		const bool text = !squares && !cross && !iconOnly;  // text only, icon + text, icon above text

		if (!squares && !cross) {
			int stIdx = static_cast<int>(o.slotTarget);
			if (UI::BeginComboW(Tr("Target Slot", "Отображаемый слот"), HUD::EquipSlotTargetName(o.slotTarget))) {
				// the cross is chosen as the display mode (the slot of that name is kept for old presets)
				for (int i = 0; i < static_cast<int>(HUD::EquipSlotTarget::LoadoutCross); ++i) {
					const auto st = static_cast<HUD::EquipSlotTarget>(i);
					if (UI::ComboItem(HUD::EquipSlotTargetName(st), i == stIdx)) {
						o.slotTarget = st;
						a_dirty = true;
					}
				}
				UI::EndComboW();
			}
			if (o.slotTarget == HUD::EquipSlotTarget::AllSummary) {
				a_dirty |= ImGui::Checkbox(Tr("Horizontal Row Layout", "Горизонтальное расположение"), &o.horizontalLayout);
			}
		}
		if (squares) {
			a_dirty |= ImGui::SliderFloat(Tr("Slot size (px)", "Размер слота (px)"), &o.iconSize, 20.0f, 120.0f, "%.0f px");
			a_dirty |= ImGui::SliderFloat(Tr("Spacing (px)", "Промежуток (px)"), &o.slotSpacing, 0.0f, 30.0f, "%.0f px");
			a_dirty |= ImGui::Checkbox(Tr("Vertical", "Вертикально"), &o.vertical);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Hand letters", "Буквы рук"), &o.showKeys);
			ImGui::SameLine();
		} else if (dm == HUD::DisplayMode::IconAndText || dm == HUD::DisplayMode::IconTopTextBottom) {
			a_dirty |= ImGui::SliderFloat(Tr("Icon Size (px)", "Размер иконки (px)"), &o.iconSize, 12.0f, 72.0f, "%.0f px");
		}
		if (squares || cross) a_dirty |= ImGui::Checkbox(Tr("Names", "Названия"), &o.showNames);
		if (dm != HUD::DisplayMode::TextOnly || cross) {
			a_dirty |= ImGui::InputTextWithHint(Tr("Custom Icon (.png/.dds)", "Своя иконка (.png/.dds)"),
				"custom_icon.png", &o.customIconPath);
		}

		// what is written about the items: the text modes write it all, the icons only the counts / charge
		a_dirty |= ImGui::Checkbox(Tr("Enchant Charge Bar", "Полоска заряда"), &o.showChargeBar);
		ImGui::SameLine();
		a_dirty |= ImGui::Checkbox(Tr("Ammo Count", "Кол-во стрел"), &o.showAmmoCount);
		if (squares || text) {
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Spell MP Cost", "Стоимость магии"), &o.showMagickaCost);
		}
		if (text) {
			a_dirty |= ImGui::Checkbox(Tr("Weapon Damage", "Урон оружия"), &o.showDamage);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Active Poison", "Активный яд"), &o.showPoison);
			a_dirty |= ImGui::Checkbox(Tr("School Tag", "Школа магии"), &o.showSchoolTag);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Weapon Type Tag", "Тип оружия"), &o.showWeaponType);
		}
		if (a_dirty && HUD::IsSlotSquares(a_edited)) HUD::FitSlotSquares(a_edited);  // the box always hugs the slots
	}

	namespace
	{
		std::filesystem::path IconsDir() { return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "Icons"; }

		std::vector<std::string> ListMarkerSets()
		{
			std::vector<std::string> out;
			std::error_code          ec;
			const auto               dir = IconsDir() / "compass_sets";
			if (!std::filesystem::exists(dir, ec)) return out;
			for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
				if (e.is_directory(ec)) out.push_back(FormUtils::PathToUtf8(e.path().filename()));
			}
			std::ranges::sort(out);
			return out;
		}

		// Pictures a marker can use: the active set's folder first, then everything under Icons.
		std::vector<std::string> ListMarkerIcons(const std::string& a_set)
		{
			std::vector<std::string> out;
			std::error_code          ec;
			const auto               root = IconsDir();
			if (!std::filesystem::exists(root, ec)) return out;
			for (auto it = std::filesystem::recursive_directory_iterator(root, ec); it != std::filesystem::recursive_directory_iterator() && out.size() < 400; it.increment(ec)) {
				if (ec || !it->is_regular_file(ec)) continue;
				const auto ext = FormUtils::ToLower(FormUtils::PathToUtf8(it->path().extension()));
				if (ext != ".png" && ext != ".dds") continue;
				auto rel = FormUtils::PathToUtf8(std::filesystem::relative(it->path(), root, ec));
				std::ranges::replace(rel, '\\', '/');
				out.push_back(std::move(rel));
			}
			const std::string pref = a_set.empty() || a_set == "*drawn" ? std::string("compass/") : "compass_sets/" + a_set + "/";
			std::ranges::stable_sort(out, [&](const std::string& a, const std::string& b) {
				const bool pa = a.starts_with(pref), pb = b.starts_with(pref);
				return pa != pb ? pa : a < b;
			});
			return out;
		}

		void WriteMarkerSetReadme(const std::filesystem::path& a_dir)
		{
			std::ofstream f(a_dir / "README.txt", std::ios::binary);
			f << "Elerium UI compass marker set\n"
			     "Put .png (with alpha) or .dds files here, any size (square looks best). Missing ones fall back to the drawn glyphs.\n\n"
			     "quest.png        main quest target\nquest_misc.png   side / misc objective\nquest_door.png   quest target behind a door\n"
			     "waypoint.png     your own map marker\nenemy.png        hostile in combat\nenemy_boss.png   boss\n"
			     "marker_<N>.png   map location of type N (1 city, 2 town, 3 settlement, 4 cave, 5 camp, 6 fort, 7 nordic ruin,\n"
			     "                 8 dwemer ruin, 9 shipwreck, 10 grove, 11 landmark, 12 dragon lair, 13 farm, 14 wood mill, 15 mine,\n"
			     "                 16 military camp, 17 doomstone, 18 wheat mill, 19 smelter, 20 stable, 21 imperial tower, 22 clearing,\n"
			     "                 23 pass, 24 altar, 25 rock, 26 lighthouse, 27 orc stronghold, 28 giant camp, 29 shack, 30 nordic tower,\n"
			     "                 31 nordic dwelling, 32 docks, 33 shrine, 34 riften castle, 35 windhelm castle, ... 60 standing stone)\n\n"
			     "Icons from another mod: copy its PNG/DDS files here under these names, or pick any texture per marker in Studio\n"
			     "(Compass widget > Markers > icon), e.g. textures/mymod/icons/quest.dds.\n";
		}
	}

	void RenderCompassMarkersInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty)
	{
		auto& co = a_edited.compassOpts;
		if (!ImGui::TreeNodeEx(Tr("Markers: icons, colours, sizes", "Метки: иконки, цвета, размеры"), ImGuiTreeNodeFlags_SpanAvailWidth)) return;

		// --- icon set ---
		static std::vector<std::string> s_sets;
		static bool                     s_scanned = false;
		if (!s_scanned) {
			s_sets = ListMarkerSets();
			s_scanned = true;
		}
		const std::string cur = co.markerSet.empty() ? std::string(Tr("Icons/compass (default)", "Icons/compass (по умолчанию)"))
		                        : co.markerSet == "*drawn" ? std::string(Tr("Drawn glyphs only", "Только нарисованные значки"))
		                                                    : co.markerSet;
		ImGui::SetNextItemWidth(260);
		if (UI::BeginComboW(Tr("Icon set", "Набор иконок"), cur.c_str())) {
			if (UI::ComboItem(Tr("Icons/compass (default)", "Icons/compass (по умолчанию)"), co.markerSet.empty())) {
				co.markerSet.clear();
				a_dirty = true;
			}
			if (UI::ComboItem(Tr("Drawn glyphs only", "Только нарисованные значки"), co.markerSet == "*drawn")) {
				co.markerSet = "*drawn";
				a_dirty = true;
			}
			for (const auto& s : s_sets) {
				if (UI::ComboItem(s.c_str(), co.markerSet == s)) {
					co.markerSet = s;
					a_dirty = true;
				}
			}
			UI::EndComboW();
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Rescan", "Обновить"))) s_scanned = false;
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("New set...", "Новый набор..."))) ImGui::OpenPopup("##newmarkerset");
		if (ImGui::BeginPopup("##newmarkerset")) {
			static std::string s_name = "MyMarkers";
			ImGui::SetNextItemWidth(200);
			ImGui::InputText("##setname", &s_name);
			if (ImGui::Button(Tr("Create folder", "Создать папку"))) {
				const auto clean = FormUtils::SanitizeFilename(s_name);
				if (!clean.empty()) {
					std::error_code ec;
					const auto      dir = IconsDir() / "compass_sets" / FormUtils::Utf8ToPath(clean);
					std::filesystem::create_directories(dir, ec);
					WriteMarkerSetReadme(dir);
					co.markerSet = clean;
					a_dirty = true;
					s_scanned = false;
				}
				ImGui::CloseCurrentPopup();
			}
			ImGui::TextDisabled("%s", Tr("Data/SKSE/Plugins/EleriumUI/Icons/compass_sets/<name>/ - see README.txt there",
				"Data/SKSE/Plugins/EleriumUI/Icons/compass_sets/<имя>/ - список файлов в README.txt"));
			ImGui::EndPopup();
		}
		ImGui::TextDisabled("%s", Tr("Sets: folders in Icons/compass_sets (yours or from a mod). Per marker below you can also pick any texture.",
			"Наборы - папки в Icons/compass_sets (свои или из мода). Ниже для каждой метки можно выбрать любую текстуру."));

		// --- per kind ---
		static constexpr TrPair kMarkerNames[] = { TrP("Main quest", "Главный квест"), TrP("Side quest", "Побочный квест"),
			TrP("Quest door", "Квест за дверью"), TrP("My waypoint", "Свой маркер"), TrP("Boss", "Босс"), TrP("Enemy", "Враг"),
			TrP("Location", "Локация"), TrP("Undiscovered", "Неоткрытая") };
		static std::vector<std::string> s_icons;
		static std::string              s_iconsFor = "\x01";
		if (s_iconsFor != co.markerSet) {
			s_icons = ListMarkerIcons(co.markerSet);
			s_iconsFor = co.markerSet;
		}
		if (ImGui::BeginTable("##markerlooks", 5, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
			ImGui::TableSetupColumn(Tr("Marker", "Метка"));
			ImGui::TableSetupColumn(Tr("Show", "Показ"));
			ImGui::TableSetupColumn(Tr("Size", "Размер"));
			ImGui::TableSetupColumn(Tr("Colour", "Цвет"));
			ImGui::TableSetupColumn(Tr("Icon", "Иконка"), ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableHeadersRow();
			for (int i = 0; i < HUD::kMarkerKinds; ++i) {
				auto& lk = co.looks[static_cast<std::size_t>(i)];
				ImGui::PushID(i);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(kMarkerNames[i]());
				ImGui::TableNextColumn();
				bool show = !lk.hidden;
				if (ImGui::Checkbox("##show", &show)) {
					lk.hidden = !show;
					a_dirty = true;
				}
				ImGui::TableNextColumn();
				ImGui::SetNextItemWidth(80);
				a_dirty |= ImGui::SliderFloat("##scale", &lk.scale, 0.4f, 2.5f, "%.2fx");
				ImGui::TableNextColumn();
				a_dirty |= ImGui::Checkbox("##tint", &lk.useTint);
				ImGui::SameLine();
				ImGui::BeginDisabled(!lk.useTint);
				a_dirty |= ImGui::ColorEdit4("##tintcol", lk.tint.data(), ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
				ImGui::EndDisabled();
				ImGui::TableNextColumn();
				ImGui::SetNextItemWidth(-28);
				a_dirty |= ImGui::InputTextWithHint("##icon", Tr("from the set / drawn", "из набора / нарисованная"), &lk.icon);
				ImGui::SameLine(0, 2);
				if (ImGui::Button("...", ImVec2(24, 0))) ImGui::OpenPopup("##pickicon");
				if (ImGui::BeginPopup("##pickicon")) {
					if (ImGui::Selectable(Tr("(none: from the set / drawn)", "(нет: из набора / нарисованная)"))) {
						lk.icon.clear();
						a_dirty = true;
					}
					ImGui::Separator();
					if (s_icons.empty()) ImGui::TextDisabled("%s", Tr("No PNG/DDS under Icons yet", "В папке Icons пока нет PNG/DDS"));
					for (const auto& ic : s_icons) {
						if (ImGui::Selectable(ic.c_str(), lk.icon == ic)) {
							lk.icon = ic;
							a_dirty = true;
						}
					}
					ImGui::EndPopup();
				}
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (ImGui::SmallButton(Tr("Reset markers", "Сбросить метки"))) {
			co.looks = {};
			a_dirty = true;
		}
		ImGui::TreePop();
	}

	void RenderCompassOptionsInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty)
	{
		auto& co = a_edited.compassOpts;
		a_dirty |= ImGui::SliderFloat(Tr("Compass FOV (deg)", "Угол обзора (град)"), &co.fovDeg, 80.0f, 220.0f, "%.0f deg");
		a_dirty |= ImGui::SliderFloat(Tr("Marker Icon Scale", "Масштаб меток"), &co.iconScale, 0.6f, 2.0f, "%.2fx");
		a_dirty |= ImGui::SliderInt(Tr("Max Visible Markers", "Макс. меток"), &co.maxMarkers, 6, 48);

		a_dirty |= ImGui::Checkbox(Tr("Quest Targets", "Метки квестов"), &co.showQuestMarkers);
		ImGui::SameLine();
		a_dirty |= ImGui::Checkbox(Tr("Custom Waypoint", "Свой маркер"), &co.showCustomWaypoint);
		a_dirty |= ImGui::Checkbox(Tr("Map Locations", "Локации карты"), &co.showLocations);
		ImGui::SameLine();
		a_dirty |= ImGui::Checkbox(Tr("Undiscovered", "Неоткрытые"), &co.showUndiscoveredLocations);
		a_dirty |= ImGui::Checkbox(Tr("Hostile Enemies", "Враги в бою"), &co.showEnemies);
		ImGui::SameLine();
		a_dirty |= ImGui::Checkbox(Tr("Elevation Arrows", "Стрелки высоты"), &co.showElevationArrows);
		a_dirty |= ImGui::Checkbox(Tr("Distance (m)", "Дистанция (м)"), &co.showDistanceMeters);
		ImGui::SameLine();
		a_dirty |= ImGui::Checkbox(Tr("Focused Objective Title", "Текст цели в фокусе"), &co.showFocusedObjective);

		a_dirty |= ImGui::SliderFloat(Tr("Location Range (u)", "Дальность локаций"), &co.maxLocationDistance, 2000.0f, 30000.0f, "%.0f");
		a_dirty |= ImGui::SliderFloat(Tr("Enemy Range (u)", "Дальность врагов"), &co.maxEnemyDistance, 500.0f, 7000.0f, "%.0f");
	}

	void RenderConditionBuilderInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty)
	{
		auto& cg = a_edited.visibility.conditions;
		const auto& snap = Game::GameTelemetry::GetSingleton()->GetLatestSnapshot();
		const auto evalIt = snap.widgetConditions.find(a_edited.id);

		ImGui::Separator();
		a_dirty |= ImGui::Checkbox(Tr("Boolean Rule Engine (AND/OR)", "Булевы правила видимости (AND/OR)"), &cg.enabled);
		if (cg.enabled && !cg.clauses.empty() && evalIt != snap.widgetConditions.end()) {
			ImGui::SameLine();
			const bool ok = evalIt->second.passed;
			ImGui::TextColored(ok ? Theme::kGood : Theme::kBad, ok ? "[PASS]" : "[FAIL]");
		}

		if (!cg.enabled) return;

		int modeIdx = cg.matchAll ? 0 : 1;
		const char* modes[2] = {
			Tr("ALL clauses must match (AND)", "ВСЕ условия (И / AND)"),
			Tr("ANY clause matches (OR)", "ХОТЯ БЫ ОДНО (ИЛИ / OR)")
		};
		if (UI::WheelCombo(Tr("Logic Operator", "Логика"), &modeIdx, modes, 2)) {
			cg.matchAll = (modeIdx == 0);
			a_dirty = true;
		}

		int removeIdx = -1;
		for (int i = 0; i < static_cast<int>(cg.clauses.size()); ++i) {
			ImGui::PushID(i);
			auto& cl = cg.clauses[static_cast<std::size_t>(i)];

			if (evalIt != snap.widgetConditions.end() && i < 32) {
				const bool cp = (evalIt->second.clausePassMask & (1u << static_cast<std::uint32_t>(i))) != 0;
				ImGui::TextColored(cp ? Theme::kGood : Theme::kBad, cp ? "[T]" : "[F]");
				ImGui::SameLine();
			}
			a_dirty |= ImGui::Checkbox("NOT", &cl.negate);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(210.0f);
			if (UI::BeginComboW("##ckind", HUD::ConditionKindName(cl.kind))) {
				for (int k = 0; k <= static_cast<int>(HUD::ConditionKind::HasKeywordOnPlayer); ++k) {
					const auto ck = static_cast<HUD::ConditionKind>(k);
					if (UI::ComboItem(HUD::ConditionKindName(ck), ck == cl.kind)) {
						cl.kind = ck;
						a_dirty = true;
					}
				}
				UI::EndComboW();
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("X##delcl")) removeIdx = i;

			if (cl.kind == HUD::ConditionKind::HasPerk ||
			    cl.kind == HUD::ConditionKind::HasSpell ||
			    cl.kind == HUD::ConditionKind::HasEquippedForm ||
			    cl.kind == HUD::ConditionKind::HasKeywordOnPlayer) {
				a_dirty |= ImGui::InputTextWithHint(Tr("EditorID or Mod|Hex", "EditorID или Mod|0xHex"),
					"Skyrim.esm|0x12F1A or EDID", &cl.formSpec);
			} else if (cl.kind == HUD::ConditionKind::EquippedWeaponCategory) {
				ImGui::SetNextItemWidth(190.0f);
				if (UI::BeginComboW(Tr("Weapon / Hand", "Категория оружия"), HUD::WeaponCategoryName(cl.weaponCat))) {
					for (int c = 0; c <= static_cast<int>(HUD::WeaponCategory::Unarmed); ++c) {
						const auto wc = static_cast<HUD::WeaponCategory>(c);
						if (UI::ComboItem(HUD::WeaponCategoryName(wc), wc == cl.weaponCat)) {
							cl.weaponCat = wc;
							a_dirty = true;
						}
					}
					UI::EndComboW();
				}
			} else if (cl.kind == HUD::ConditionKind::ActorValueCompare || cl.kind == HUD::ConditionKind::GlobalCompare) {
				if (cl.kind == HUD::ConditionKind::GlobalCompare) {
					a_dirty |= ImGui::InputTextWithHint(Tr("Global EDID / FormID", "Global EDID / FormID"),
						"TimeScale", &cl.formSpec);
				} else {
					const auto cat = Game::DataBindingProvider::GetActorValueCatalog();
					const char* avName = "ActorValue";
					for (const auto& item : cat) {
						if (item.id == cl.actorValueId) { avName = item.name(); break; }
					}
					if (UI::BeginComboW(Tr("ActorValue", "Параметр AV"), avName)) {
						for (const auto& item : cat) {
							if (UI::ComboItem(item.name(), item.id == cl.actorValueId)) {
								cl.actorValueId = item.id;
								a_dirty = true;
							}
						}
						UI::EndComboW();
					}
				}
				ImGui::SetNextItemWidth(70.0f);
				if (UI::BeginComboW("##op", HUD::CompareOpName(cl.op))) {
					for (int o = 0; o <= static_cast<int>(HUD::CompareOp::NotEqual); ++o) {
						const auto op = static_cast<HUD::CompareOp>(o);
						if (UI::ComboItem(HUD::CompareOpName(op), op == cl.op)) {
							cl.op = op;
							a_dirty = true;
						}
					}
					UI::EndComboW();
				}
				ImGui::SameLine();
				ImGui::SetNextItemWidth(110.0f);
				a_dirty |= ImGui::InputFloat("##cmpval", &cl.compareValue, 1.0f, 10.0f, "%.2f");
			}

			ImGui::Separator();
			ImGui::PopID();
		}

		if (removeIdx >= 0) {
			cg.clauses.erase(cg.clauses.begin() + removeIdx);
			a_dirty = true;
		}
		if (cg.clauses.size() < 32 && ImGui::SmallButton(Tr("+ Add Condition Clause", "+ Добавить условие"))) {
			cg.clauses.push_back({});
			a_dirty = true;
		}
	}

	void RenderExternalWidgetInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty)
	{
		ImGui::Separator();
		ImGui::TextColored(Theme::kAccent, "%s", Tr("External SKSE Plugin Widget Binding", "Привязка к внешнему SKSE-плагину"));
		const auto regList = API::EleriumApiServer::GetSingleton()->GetAllRegisteredWidgets();
		if (!regList.empty()) {
			const std::string curPreview = std::format("{}::{}", a_edited.externalPlugin, a_edited.externalKey);
			if (UI::BeginComboW(Tr("Registered API Widgets", "Зарегистрированные виджеты SDK"), curPreview.c_str())) {
				for (const auto& item : regList) {
					const std::string optLbl = std::format("{}::{} ({})", item.pluginName, item.widgetKey, item.label);
					const bool selected = FormUtils::IEquals(item.pluginName, a_edited.externalPlugin) &&
					                      FormUtils::IEquals(item.widgetKey, a_edited.externalKey);
					if (UI::ComboItem(optLbl.c_str(), selected)) {
						a_edited.externalPlugin = item.pluginName;
						a_edited.externalKey = item.widgetKey;
						a_dirty = true;
					}
				}
				UI::EndComboW();
			}
		}
		a_dirty |= ImGui::InputTextWithHint(Tr("Plugin Name", "Имя плагина"), "MySKSEPlugin", &a_edited.externalPlugin);
		a_dirty |= ImGui::InputTextWithHint(Tr("Widget Key", "Ключ виджета"), "arcane_resonance", &a_edited.externalKey);
	}

	// the next checkbox goes on this line when it fits, else under it (long words, a narrow panel)
	static void SameLineIfFits(const char* a_label)
	{
		const auto& st = ImGui::GetStyle();
		const float need = ImGui::GetFrameHeight() + st.ItemInnerSpacing.x + ImGui::CalcTextSize(a_label, nullptr, true).x;
		const float left = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x - ImGui::GetItemRectMax().x - st.ItemSpacing.x;
		if (need <= left) ImGui::SameLine();
	}

	void RenderWorldHudTab()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto  preset = engine->GetPresetCopy();
		auto& wh = preset.worldHud;
		bool  dirty = false;
		bool  pushUndo = true;

		if (ImGui::Button(Tr("Spawn Preview Damage Burst", "Тестовый всплеск урона"))) {
			Game::CombatTracker::GetSingleton()->SpawnPreviewDamageBurst();
		}
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("%s", Tr("(Use Preview mode to inspect 3D bar & popups)", "(Включите Предпросмотр для наглядности)"));
		ImGui::PopStyleColor();

		if (ImGui::CollapsingHeader(Tr("3D Enemy & Ally Health Bars", "3D-шкалы врагов и союзников"), ImGuiTreeNodeFlags_DefaultOpen)) {
			auto& eb = wh.enemyBars;
			dirty |= ImGui::Checkbox(Tr("Enable 3D Actor Bars", "Включить 3D-шкалы над NPC"), &eb.enabled);
			dirty |= ImGui::Checkbox(Tr("Show Hostiles", "Враги"), &eb.showHostiles);
			SameLineIfFits(Tr("Show Allies", "Союзники"));
			dirty |= ImGui::Checkbox(Tr("Show Allies", "Союзники"), &eb.showAllies);
			SameLineIfFits(Tr("Show Neutrals", "Нейтралы"));
			dirty |= ImGui::Checkbox(Tr("Show Neutrals", "Нейтралы"), &eb.showNeutrals);

			dirty |= ImGui::Checkbox(Tr("Only in Combat or Damaged", "Только в бою или раненые"), &eb.onlyInCombatOrDamaged);
			SameLineIfFits(Tr("LOS Visibility Check", "Проверка прямой видимости (LOS)"));
			dirty |= ImGui::Checkbox(Tr("LOS Visibility Check", "Проверка прямой видимости (LOS)"), &eb.losCheck);
			dirty |= ImGui::Checkbox(Tr("Always Show Crosshair Target", "Всегда показывать цель под прицелом"), &eb.showCrosshairTarget);

			if (ImGui::SliderFloat(Tr("Max Distance (u)", "Макс. дистанция"), &eb.maxDistance, 400.0f, 6000.0f, "%.0f")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderInt(Tr("Max Visible Bars", "Макс. шкал на экране"), &eb.maxBars, 1, 28)) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Bar Width", "Ширина шкалы"), &eb.barWidth, 40.0f, 260.0f, "%.0f px")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Bar Height", "Высота шкалы"), &eb.barHeight, 4.0f, 28.0f, "%.0f px")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Vertical Offset", "Смещение над головой"), &eb.verticalOffset, -20.0f, 80.0f, "%.0f")) { dirty = true; pushUndo = false; }
			dirty |= ImGui::Checkbox(Tr("Scale with Distance", "Масштабировать от дистанции"), &eb.scaleWithDistance);
			if (eb.scaleWithDistance) {
				if (ImGui::SliderFloat(Tr("Far scale", "Масштаб вдали"), &eb.minScale, 0.3f, 1.0f, "%.2f")) { dirty = true; pushUndo = false; }
				if (ImGui::SliderFloat(Tr("Near scale", "Масштаб вблизи"), &eb.maxScale, 1.0f, 2.0f, "%.2f")) { dirty = true; pushUndo = false; }
			}
			dirty |= ImGui::Checkbox(Tr("Show Name", "Имя"), &eb.showName);
			SameLineIfFits(Tr("Show Level", "Уровень"));
			dirty |= ImGui::Checkbox(Tr("Show Level", "Уровень"), &eb.showLevel);
			SameLineIfFits(Tr("HP Numbers", "Цифры HP"));
			dirty |= ImGui::Checkbox(Tr("HP Numbers", "Цифры HP"), &eb.showHpNumbers);
			dirty |= ImGui::Checkbox(Tr("Magicka / Stamina Sub-Bars", "Полоски магии и запаса сил"), &eb.showSubBars);
			SameLineIfFits(Tr("Phantom Damage Trail", "Фантом урона"));
			dirty |= ImGui::Checkbox(Tr("Phantom Damage Trail", "Фантом урона"), &eb.showPhantomTrail);

			int shIdx = static_cast<int>(eb.barShape);
			if (UI::BeginComboW(Tr("3D Bar Shape", "Форма 3D-шкал"), HUD::BarShapeName(eb.barShape))) {
				for (int i = 0; i <= static_cast<int>(HUD::BarShape::Chevron); ++i) {
					const auto sh = static_cast<HUD::BarShape>(i);
					if (UI::ComboItem(HUD::BarShapeName(sh), i == shIdx)) {
						eb.barShape = sh;
						dirty = true;
					}
				}
				UI::EndComboW();
			}
			dirty |= ColorEdit4Row(Tr("Hostile Start", "Враг цвет 1"), eb.hostileStart);
			dirty |= ColorEdit4Row(Tr("Hostile End", "Враг цвет 2"), eb.hostileEnd);
			dirty |= ColorEdit4Row(Tr("Ally Start", "Союзник цвет 1"), eb.allyStart);
			dirty |= ColorEdit4Row(Tr("Ally End", "Союзник цвет 2"), eb.allyEnd);
			dirty |= ColorEdit4Row(Tr("Neutral Start", "Нейтрал цвет 1"), eb.neutralStart);
			dirty |= ColorEdit4Row(Tr("Neutral End", "Нейтрал цвет 2"), eb.neutralEnd);
			dirty |= ColorEdit4Row(Tr("Boss Accent", "Акцент босса"), eb.bossAccent);
			dirty |= ColorEdit4Row(Tr("Background", "Фон"), eb.bgColor);
			dirty |= ColorEdit4Row(Tr("Border", "Рамка"), eb.borderColor);
		}

		if (ImGui::CollapsingHeader(Tr("Floating Damage & Healing Numbers", "Всплывающие цифры урона и лечения"), ImGuiTreeNodeFlags_DefaultOpen)) {
			auto& fd = wh.floatingDamage;
			dirty |= ImGui::Checkbox(Tr("Enable Floating Damage", "Включить Floating Damage"), &fd.enabled);
			dirty |= ImGui::Checkbox(Tr("Player Dealt", "Урон игрока"), &fd.showPlayerDealt);
			SameLineIfFits(Tr("Player Taken", "Урон по игроку"));
			dirty |= ImGui::Checkbox(Tr("Player Taken", "Урон по игроку"), &fd.showPlayerTaken);
			SameLineIfFits(Tr("NPC vs NPC", "NPC против NPC"));
			dirty |= ImGui::Checkbox(Tr("NPC vs NPC", "NPC против NPC"), &fd.showNpcVsNpc);
			dirty |= ImGui::Checkbox(Tr("Show Healing (+HP)", "Показывать лечение"), &fd.showHealing);
			SameLineIfFits(Tr("Show Blocked", "Блокированный урон"));
			dirty |= ImGui::Checkbox(Tr("Show Blocked", "Блокированный урон"), &fd.showBlocked);
			SameLineIfFits(Tr("Type Icons", "Иконки стихий/типа"));
			dirty |= ImGui::Checkbox(Tr("Type Icons", "Иконки стихий/типа"), &fd.showTypeIcon);

			if (ImGui::SliderFloat(Tr("DoT Merge Window (s)", "Объединение DoT (сек)"), &fd.aggregateDotSec, 0.0f, 1.0f, "%.2fs")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(std::format("{}##fdDur", Tr("Duration (s)", "Длительность (сек)")).c_str(), &fd.durationSec, 0.4f, 3.0f, "%.2fs")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Number Font Scale", "Размер цифр"), &fd.fontScale, 0.6f, 2.5f, "%.2fx")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Crit Scale Mult", "Масштаб крита"), &fd.critScaleMul, 1.0f, 2.2f, "%.2fx")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Launch Speed Y", "Начальная скорость Y"), &fd.initialSpeedY, -280.0f, -20.0f, "%.0f")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Gravity", "Гравитация дуги"), &fd.arcGravity, 0.0f, 450.0f, "%.0f")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Horizontal Spread", "Разброс по X"), &fd.spreadX, 0.0f, 150.0f, "%.0f")) { dirty = true; pushUndo = false; }

			if (ImGui::TreeNode(Tr("Damage Type Colors", "Цвета типов урона"))) {
				dirty |= ColorEdit4Row(Tr("Physical", "Физический"), fd.colorNormal);
				dirty |= ColorEdit4Row(Tr("Crit", "Крит"), fd.colorCrit);
				dirty |= ColorEdit4Row(Tr("Sneak Attack", "Скрытная атака"), fd.colorSneak);
				dirty |= ColorEdit4Row(Tr("Power Attack", "Силовая атака"), fd.colorPowerAttack);
				dirty |= ColorEdit4Row(Tr("Blocked", "Блок"), fd.colorBlocked);
				dirty |= ColorEdit4Row(Tr("Fire", "Огонь"), fd.colorFire);
				dirty |= ColorEdit4Row(Tr("Frost", "Мороз"), fd.colorFrost);
				dirty |= ColorEdit4Row(Tr("Shock", "Молния"), fd.colorShock);
				dirty |= ColorEdit4Row(Tr("Poison", "Яд"), fd.colorPoison);
				dirty |= ColorEdit4Row(Tr("Healing", "Лечение"), fd.colorHeal);
				dirty |= ColorEdit4Row(Tr("Player Taken", "Урон по игроку"), fd.colorPlayerTaken);
				ImGui::TreePop();
			}
		}

		if (ImGui::CollapsingHeader(Tr("Reticle Hit Marker", "Маркер попадания на прицеле"))) {
			auto& hm = wh.hitMarker;
			dirty |= ImGui::Checkbox(Tr("Enable Hit Marker", "Включить маркер попадания"), &hm.enabled);
			if (ImGui::SliderFloat(Tr("Size (px)", "Размер штрихов"), &hm.size, 4.0f, 26.0f, "%.0f")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(std::format("{}##hmDur", Tr("Duration (s)", "Длительность")).c_str(), &hm.durationSec, 0.06f, 0.6f, "%.2fs")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Thickness (px)", "Толщина (px)"), &hm.thickness, 1.0f, 6.0f, "%.1f")) { dirty = true; pushUndo = false; }
			dirty |= ColorEdit4Row(Tr("Hit Color", "Цвет попадания"), hm.colorNormal);
			dirty |= ColorEdit4Row(Tr("Crit Hit Color", "Цвет крита"), hm.colorCrit);
			dirty |= ColorEdit4Row(Tr("Kill Confirm Color", "Цвет добивания"), hm.colorKill);
		}

		if (dirty) {
			engine->WithPresetWrite([wh](HUD::HudPreset& p) {
				p.worldHud = wh;
			}, pushUndo);
		}
	}

	void RenderSafeZonePanel()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto  preset = engine->GetPresetCopy();
		ImGui::TextColored(Theme::kAccent, "%s", Tr("Ultrawide (21:9 / 32:9) Safe-Zone Margins", "Отступы безопасной зоны (Ultrawide 21:9 / 32:9)"));
		float sx = preset.safeZoneMarginX * 100.0f;
		float sy = preset.safeZoneMarginY * 100.0f;
		bool  uwChanged = false;
		uwChanged |= ImGui::SliderFloat(Tr("Horizontal Inset (%)", "Горизонтальный отступ (%)"), &sx, 0.0f, 32.0f, "%.1f%%");
		uwChanged |= ImGui::SliderFloat(Tr("Vertical Inset (%)", "Вертикальный отступ (%)"), &sy, 0.0f, 25.0f, "%.1f%%");
		if (uwChanged) {
			engine->WithPresetWrite([sx, sy](HUD::HudPreset& p) {
				p.safeZoneMarginX = sx * 0.01f;
				p.safeZoneMarginY = sy * 0.01f;
			}, false);
			Core::ConfigManager::GetSingleton()->Update([sx, sy](Core::PluginConfig& c) {
				c.safeZoneX = sx * 0.01f;
				c.safeZoneY = sy * 0.01f;
			});
		}

	}

	void RenderSkinsAndPresetsTab(std::string& a_newPresetName, std::string& a_newSkinName, std::string& a_feedback)
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto* skinMgr = HUD::SkinManager::GetSingleton();
		auto  preset = engine->GetPresetCopy();
		const float unit = ImGui::GetFontSize() / 17.5f;

		// --- the preset in use
		ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.15f);
		ImGui::TextColored(Theme::kAccent, "%s", preset.name.c_str());
		ImGui::PopFont();
		ImGui::PushTextWrapPos(0.0f);
		if (preset.stock) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("A ready-made preset. The first change makes a copy of it for you; the preset itself stays as it is.",
				"Готовый пресет. Первая же правка создаст вашу копию, сам пресет останется как был."));
		} else if (!preset.basedOn.empty()) {
			ImGui::TextColored(Theme::kMuted, Tr("Yours, made from \"%s\". Changes are saved by themselves.", "Ваш, сделан из «%s». Правки сохраняются сами."), preset.basedOn.c_str());
		} else {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Yours. Changes are saved by themselves.", "Ваш. Правки сохраняются сами."));
		}
		ImGui::PopTextWrapPos();
		if (ImGui::Button(Tr("Save as...", "Сохранить как..."))) {
			a_newPresetName = preset.stock ? std::string() : preset.name + " 2";
			ImGui::OpenPopup("##saveas");
		}
		if (ImGui::BeginPopup("##saveas")) {
			if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
			ImGui::SetNextItemWidth(220.0f * unit);
			const bool enter = ImGui::InputTextWithHint("##presetName", Tr("Preset name...", "Имя пресета..."), &a_newPresetName, ImGuiInputTextFlags_EnterReturnsTrue);
			ImGui::SameLine();
			const auto have = engine->ListPresets();
			const bool taken = std::ranges::any_of(have, [&](const std::string& n) { return FormUtils::IEquals(n, a_newPresetName); });
			if (ImGui::Button(taken ? Tr("Replace", "Заменить") : Tr("Save", "Сохранить")) || (enter && !taken)) {
				if (engine->SavePreset(a_newPresetName, a_feedback)) ImGui::CloseCurrentPopup();
			}
			if (taken) ImGui::TextColored(Theme::kAmber, "%s", Tr("A preset with this name is there already.", "Пресет с таким именем уже есть."));
			ImGui::EndPopup();
		}
		if (!preset.stock && !preset.basedOn.empty()) {
			ImGui::SameLine();
			if (ImGui::Button(Tr("As it was", "Вернуть как было"))) engine->RestoreOriginal(a_feedback);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Your copy looks again as the ready-made preset. Undo brings your changes back.", "Ваша копия снова станет как готовый пресет. «Отмена» вернёт ваши правки."));
		}
		if (!a_feedback.empty()) ImGui::TextColored(Theme::kGood, "%s", a_feedback.c_str());

		// --- every preset
		ImGui::SeparatorText(Tr("All presets", "Все пресеты"));
		if (ImGui::BeginChild("PresetList", ImVec2(0.0f, 190.0f * unit), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY)) {
			static std::string s_armed;  // a preset file is gone for good: the second click deletes it
			auto row = [&](const std::string& name, bool a_stock) {
				ImGui::PushID(name.c_str());
				const bool active = FormUtils::IEquals(name, preset.name);
				ImGui::SetNextItemAllowOverlap();
				if (ImGui::Selectable(name.c_str(), active) && !active) engine->LoadPreset(name, a_feedback);
				if (!a_stock && !active) {
					const char* del = s_armed == name ? Tr("Delete?", "Удалить?") : "x";
					ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(del).x - 10.0f * unit);
					if (s_armed == name) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.16f, 0.14f, 1.0f));
					const bool armed = s_armed == name;
					const bool hit = ImGui::SmallButton(del);
					if (armed) ImGui::PopStyleColor();
					if (!armed && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Delete this preset", "Удалить этот пресет"));
					if (hit) {
						if (armed) engine->DeletePreset(name);
						s_armed = armed ? std::string() : name;
					} else if (armed && !ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
						s_armed.clear();  // a click anywhere else: not deleted
					}
				}
				ImGui::PopID();
			};
			const auto list = engine->ListPresets();
			std::vector<std::string> own, stock;
			for (const auto& name : list) (engine->IsStockPreset(name) ? stock : own).push_back(name);
			if (!own.empty()) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Yours", "Ваши"));
				for (const auto& n : own) row(n, false);
			}
			if (!stock.empty()) {
				ImGui::TextColored(Theme::kMuted, "%s", Tr("Ready-made", "Готовые"));
				for (const auto& n : stock) row(n, true);
			}
		}
		ImGui::EndChild();
		if (ImGui::SmallButton(Tr("Read the folder again", "Перечитать папку"))) {
			engine->InvalidatePresetList();
			skinMgr->InvalidateSkinList();
		}

		// --- other looks
		if (ImGui::CollapsingHeader(Tr("Ready-made bundles (HUD + window skin)", "Готовые наборы (HUD + скин окон)"), ImGuiTreeNodeFlags_DefaultOpen)) {
			BundleManager::GetSingleton()->DrawPanel();
		}
		if (ImGui::CollapsingHeader(Tr("Everything in one file: keep, move, share", "Всё одним файлом: сохранить, перенести, поделиться"))) {
			ShareSet::GetSingleton()->DrawPanel();
		}
		if (ImGui::CollapsingHeader(Tr("Only the colours: HUD skins", "Только цвета: скины HUD"))) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("A skin repaints every widget; their places stay.", "Скин перекрашивает все виджеты, места остаются."));
			ImGui::PopTextWrapPos();
			if (ImGui::BeginChild("SkinListBox", ImVec2(0.0f, 150.0f * unit), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY)) {
				for (const auto& sk : skinMgr->ListSkins()) {
					if (ImGui::Selectable(sk.c_str(), FormUtils::IEquals(sk, preset.activeSkin))) engine->ApplySkinPack(sk, a_feedback);
				}
			}
			ImGui::EndChild();
			ImGui::SetNextItemWidth(190.0f * unit);
			ImGui::InputTextWithHint("##skinName", Tr("Skin pack name...", "Имя скина..."), &a_newSkinName);
			ImGui::SameLine();
			ImGui::BeginDisabled(a_newSkinName.empty());
			if (ImGui::Button(Tr("Save Skin", "Сохранить скин"))) skinMgr->SaveSkinFromPreset(a_newSkinName, preset, a_feedback);
			ImGui::EndDisabled();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", Tr("The colours the widgets have now, as a skin of your own.", "Нынешние цвета виджетов как ваш собственный скин."));
		}

		// --- the HUD as a whole
		if (ImGui::CollapsingHeader(Tr("The whole HUD", "Весь HUD"))) {
			if (ImGui::Button(Tr("Add the missing widgets (in this skin)", "Добавить недостающие виджеты (в этом скине)"))) engine->AddMissingWidgets(a_feedback);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", Tr("Compass, target / boss, stealth, effects, hands, quick slots, info, companions, feed - whatever this preset lacks.",
				                           "Компас, цель / босс, скрытность, эффекты, руки, быстрые слоты, инфо, спутники, лента - всё, чего нет в этом пресете."));
			}
			RenderSafeZonePanel();
		}
		if (ImGui::CollapsingHeader(Tr("Character & Combat-Build Auto-Profiles", "Авто-профили по персонажу и стилю боя"))) {
			auto* sw = Game::ProfileAutoSwitcher::GetSingleton();
			auto  apCfg = sw->GetConfigCopy();
			bool  apChanged = false;

			const std::string activeChar = sw->GetActiveCharacterName();
			ImGui::Text(Tr("Active Character: %s  |  Detected Build: %s", "Персонаж: %s  |  Определённый стиль: %s"),
				activeChar.empty() ? "<Not In Game>" : activeChar.c_str(),
				Game::CombatBuildSlotName(sw->GetDetectedBuild()));

			if (ImGui::Button(Tr("Bind Current Preset to Character", "Привязать текущий пресет к персонажу"))) {
				sw->BindCurrentPresetToCharacter(a_feedback);
				apCfg = sw->GetConfigCopy();
			}
			ImGui::SameLine();
			if (ImGui::Button(Tr("Unbind Character", "Отвязать"))) {
				sw->UnbindCurrentCharacter(a_feedback);
				apCfg = sw->GetConfigCopy();
			}

			apChanged |= ImGui::Checkbox(Tr("Auto-load character preset on save load", "Загружать пресет персонажа при загрузке"), &apCfg.enableCharacterBinding);
			apChanged |= ImGui::Checkbox(Tr("Dynamic combat/build auto-switching", "Авто-смена пресета по боевому стилю"), &apCfg.enableBuildAutoSwitch);
			if (apCfg.enableBuildAutoSwitch) {
				apChanged |= ImGui::SliderFloat(Tr("Switch Debounce (s)", "Задержка переключения (сек)"), &apCfg.debounceSeconds, 0.2f, 4.0f, "%.1fs");
				const auto allPresets = engine->ListPresets();
				for (std::size_t i = 0; i < static_cast<std::size_t>(Game::CombatBuildSlot::Count); ++i) {
					const auto slot = static_cast<Game::CombatBuildSlot>(i);
					std::string& bound = apCfg.buildPresets[i];
					const char* preview = bound.empty() ? Tr("(No Auto-Switch)", "(Не переключать)") : bound.c_str();
					ImGui::PushID(static_cast<int>(i));
					if (UI::BeginComboW(Game::CombatBuildSlotName(slot), preview)) {
						if (UI::ComboItem(Tr("(No Auto-Switch)", "(Не переключать)"), bound.empty())) {
							bound.clear();
							apChanged = true;
						}
						for (const auto& pn : allPresets) {
							if (UI::ComboItem(pn.c_str(), FormUtils::IEquals(pn, bound))) {
								bound = pn;
								apChanged = true;
							}
						}
						UI::EndComboW();
					}
					ImGui::PopID();
				}
			}
			if (apChanged) {
				sw->SetConfig(apCfg);
			}
		}
	}

	void RenderExternalApiPanel()
	{
		if (ImGui::CollapsingHeader(Tr("Public SDK (EleriumAPI v1) & External Widgets", "Публичный SDK (EleriumAPI v1) и Внешние виджеты"))) {
			auto* api = API::EleriumApiServer::GetSingleton();
			const auto list = api->GetAllRegisteredWidgets();
			ImGui::TextColored(Theme::kAccent, "EleriumAPI::IVersion1 active | Registered Widgets: %zu", list.size());

			const bool demoOn = api->IsDemoWidgetActive();
			if (demoOn) Theme::PushActiveButtonStyle();
			if (ImGui::Button(demoOn ? Tr("Stop Demo SDK Widget", "Остановить Demo SDK виджет")
			                         : Tr("Register Demo SDK Widget", "Создать Demo SDK виджет"))) {
				api->ToggleDemoWidget();
			}
			if (demoOn) Theme::PopActiveButtonStyle();
			ImGui::SameLine();
			if (ImGui::Button(Tr("Send Demo SDK Notification + Damage", "Отправить Demo событие SDK"))) {
				api->FireDemoEvent();
			}

			if (!list.empty() && ImGui::BeginTable("ExtApiTbl", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg)) {
				ImGui::TableSetupColumn("Plugin::Key");
				ImGui::TableSetupColumn("Label");
				ImGui::TableSetupColumn("Value");
				ImGui::TableHeadersRow();
				for (const auto& w : list) {
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::Text("%s::%s", w.pluginName.c_str(), w.widgetKey.c_str());
					ImGui::TableSetColumnIndex(1);
					ImGui::TextUnformatted(w.label.c_str());
					ImGui::TableSetColumnIndex(2);
					ImGui::Text("%.1f / %.1f%s", w.curVal, w.maxVal, w.visible ? "" : " (hidden)");
				}
				ImGui::EndTable();
			}
		}
	}
}
