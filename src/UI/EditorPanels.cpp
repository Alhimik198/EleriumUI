#include "UI/EditorPanels.h"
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
#include "UI/Theme.h"
#include "Utils/FormUtils.h"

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
		if (ImGui::BeginCombo(Tr("Source Type", "Тип источника"), HUD::DataSourceKindName(bind.sourceKind))) {
			for (int i = 0; i <= static_cast<int>(HUD::DataSourceKind::InventoryItemCount); ++i) {
				const auto sk = static_cast<HUD::DataSourceKind>(i);
				if (ImGui::Selectable(HUD::DataSourceKindName(sk), i == srcIdx)) {
					bind.sourceKind = sk;
					a_dirty = true;
				}
			}
			ImGui::EndCombo();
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
			const char* curName = "Custom ActorValue";
			for (const auto& item : cat) {
				if (item.id == bind.actorValueId) { curName = item.name; break; }
			}
			if (ImGui::BeginCombo(Tr("ActorValue Stat", "Параметр ActorValue"), curName)) {
				for (const auto& item : cat) {
					char itemLbl[128];
					std::snprintf(itemLbl, sizeof(itemLbl), "[%s] %s (%u)", item.category, item.name, item.id);
					if (ImGui::Selectable(itemLbl, item.id == bind.actorValueId)) {
						bind.actorValueId = item.id;
						bind.minVal = item.defaultMin;
						bind.maxVal = item.defaultMax;
						a_edited.customMin = bind.minVal;
						a_edited.customMax = bind.maxVal;
						a_dirty = true;
					}
				}
				ImGui::EndCombo();
			}
			int avRaw = static_cast<int>(bind.actorValueId);
			if (ImGui::InputInt(Tr("ActorValue ID (0..163)", "ID ActorValue (0..163)"), &avRaw)) {
				bind.actorValueId = static_cast<std::uint32_t>(std::clamp(avRaw, 0, 163));
				a_dirty = true;
			}
		} else if (bind.sourceKind == HUD::DataSourceKind::SurvivalPreset) {
			int spIdx = static_cast<int>(bind.survivalPreset);
			if (ImGui::BeginCombo(Tr("Survival Need", "Параметр выживания"), HUD::SurvivalPresetName(bind.survivalPreset))) {
				for (int i = 0; i <= static_cast<int>(HUD::SurvivalPreset::WarmthRating); ++i) {
					const auto sp = static_cast<HUD::SurvivalPreset>(i);
					if (ImGui::Selectable(HUD::SurvivalPresetName(sp), i == spIdx)) {
						bind.survivalPreset = sp;
						bind.stages = Game::DataBindingProvider::GetDefaultStagesForSurvival(sp);
						a_dirty = true;
					}
				}
				ImGui::EndCombo();
			}
			if (ImGui::SmallButton(Tr("Populate Default Stages", "Заполнить стадии по умолчанию"))) {
				bind.stages = Game::DataBindingProvider::GetDefaultStagesForSurvival(bind.survivalPreset);
				a_dirty = true;
			}
		} else if (bind.sourceKind == HUD::DataSourceKind::ComputedStat) {
			int csIdx = static_cast<int>(bind.computedStat);
			if (ImGui::BeginCombo(Tr("Computed Stat", "Вычисляемый стат"), HUD::ComputedStatName(bind.computedStat))) {
				for (int i = 0; i <= static_cast<int>(HUD::ComputedStatKind::PoisonResist); ++i) {
					const auto cs = static_cast<HUD::ComputedStatKind>(i);
					if (ImGui::Selectable(HUD::ComputedStatName(cs), i == csIdx)) {
						bind.computedStat = cs;
						a_dirty = true;
					}
				}
				ImGui::EndCombo();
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
		if (ImGui::BeginCombo(Tr("Value Format", "Формат текста"), HUD::ValueFormatName(bind.valueFormat))) {
			for (int i = 0; i <= static_cast<int>(HUD::ValueFormat::StageAndValue); ++i) {
				const auto vf = static_cast<HUD::ValueFormat>(i);
				if (ImGui::Selectable(HUD::ValueFormatName(vf), i == fmtIdx)) {
					bind.valueFormat = vf;
					a_dirty = true;
				}
			}
			ImGui::EndCombo();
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

		int dmIdx = static_cast<int>(o.displayMode);
		if (ImGui::BeginCombo(Tr("Display Mode", "Режим отображения"), HUD::DisplayModeName(o.displayMode))) {
			for (int i = 0; i <= static_cast<int>(HUD::DisplayMode::DiamondCross); ++i) {
				const auto dm = static_cast<HUD::DisplayMode>(i);
				if (ImGui::Selectable(HUD::DisplayModeName(dm), i == dmIdx)) {
					o.displayMode = dm;
					a_dirty = true;
				}
			}
			ImGui::EndCombo();
		}

		if (a_edited.kind == HUD::WidgetKind::EquipSlotWidget || a_edited.kind == HUD::WidgetKind::EquipmentSummary) {
			int stIdx = static_cast<int>(o.slotTarget);
			if (ImGui::BeginCombo(Tr("Target Slot", "Отображаемый слот"), HUD::EquipSlotTargetName(o.slotTarget))) {
				for (int i = 0; i <= static_cast<int>(HUD::EquipSlotTarget::LoadoutCross); ++i) {
					const auto st = static_cast<HUD::EquipSlotTarget>(i);
					if (ImGui::Selectable(HUD::EquipSlotTargetName(st), i == stIdx)) {
						o.slotTarget = st;
						a_dirty = true;
					}
				}
				ImGui::EndCombo();
			}
			a_dirty |= ImGui::Checkbox(Tr("Horizontal Row Layout", "Горизонтальное расположение"), &o.horizontalLayout);
		}

		a_dirty |= ImGui::SliderFloat(Tr("Icon Size (px)", "Размер иконки (px)"), &o.iconSize, 12.0f, 72.0f, "%.0f px");
		a_dirty |= ImGui::InputTextWithHint(Tr("Custom Icon (.png/.dds)", "Своя иконка (.png/.dds)"),
			"custom_icon.png", &o.customIconPath);

		if (a_edited.kind != HUD::WidgetKind::ActiveEffectsList) {
			a_dirty |= ImGui::Checkbox(Tr("Weapon Damage", "Урон оружия"), &o.showDamage);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Spell MP Cost", "Стоимость магии"), &o.showMagickaCost);
			a_dirty |= ImGui::Checkbox(Tr("Enchant Charge Bar", "Полоска заряда"), &o.showChargeBar);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("Active Poison", "Активный яд"), &o.showPoison);
			a_dirty |= ImGui::Checkbox(Tr("Ammo Count", "Кол-во стрел"), &o.showAmmoCount);
			ImGui::SameLine();
			a_dirty |= ImGui::Checkbox(Tr("School Tag", "Школа магии"), &o.showSchoolTag);
			a_dirty |= ImGui::Checkbox(Tr("Weapon Type Tag", "Тип оружия"), &o.showWeaponType);
		}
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
		if (ImGui::Combo(Tr("Logic Operator", "Логика"), &modeIdx, modes, 2)) {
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
			if (ImGui::BeginCombo("##ckind", HUD::ConditionKindName(cl.kind))) {
				for (int k = 0; k <= static_cast<int>(HUD::ConditionKind::HasKeywordOnPlayer); ++k) {
					const auto ck = static_cast<HUD::ConditionKind>(k);
					if (ImGui::Selectable(HUD::ConditionKindName(ck), ck == cl.kind)) {
						cl.kind = ck;
						a_dirty = true;
					}
				}
				ImGui::EndCombo();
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
				if (ImGui::BeginCombo(Tr("Weapon / Hand", "Категория оружия"), HUD::WeaponCategoryName(cl.weaponCat))) {
					for (int c = 0; c <= static_cast<int>(HUD::WeaponCategory::Unarmed); ++c) {
						const auto wc = static_cast<HUD::WeaponCategory>(c);
						if (ImGui::Selectable(HUD::WeaponCategoryName(wc), wc == cl.weaponCat)) {
							cl.weaponCat = wc;
							a_dirty = true;
						}
					}
					ImGui::EndCombo();
				}
			} else if (cl.kind == HUD::ConditionKind::ActorValueCompare || cl.kind == HUD::ConditionKind::GlobalCompare) {
				if (cl.kind == HUD::ConditionKind::GlobalCompare) {
					a_dirty |= ImGui::InputTextWithHint(Tr("Global EDID / FormID", "Global EDID / FormID"),
						"TimeScale", &cl.formSpec);
				} else {
					const auto cat = Game::DataBindingProvider::GetActorValueCatalog();
					const char* avName = "ActorValue";
					for (const auto& item : cat) {
						if (item.id == cl.actorValueId) { avName = item.name; break; }
					}
					if (ImGui::BeginCombo(Tr("ActorValue", "Параметр AV"), avName)) {
						for (const auto& item : cat) {
							if (ImGui::Selectable(item.name, item.id == cl.actorValueId)) {
								cl.actorValueId = item.id;
								a_dirty = true;
							}
						}
						ImGui::EndCombo();
					}
				}
				ImGui::SetNextItemWidth(70.0f);
				if (ImGui::BeginCombo("##op", HUD::CompareOpName(cl.op))) {
					for (int o = 0; o <= static_cast<int>(HUD::CompareOp::NotEqual); ++o) {
						const auto op = static_cast<HUD::CompareOp>(o);
						if (ImGui::Selectable(HUD::CompareOpName(op), op == cl.op)) {
							cl.op = op;
							a_dirty = true;
						}
					}
					ImGui::EndCombo();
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
			if (ImGui::BeginCombo(Tr("Registered API Widgets", "Зарегистрированные виджеты SDK"), curPreview.c_str())) {
				for (const auto& item : regList) {
					const std::string optLbl = std::format("{}::{} ({})", item.pluginName, item.widgetKey, item.label);
					const bool selected = FormUtils::IEquals(item.pluginName, a_edited.externalPlugin) &&
					                      FormUtils::IEquals(item.widgetKey, a_edited.externalKey);
					if (ImGui::Selectable(optLbl.c_str(), selected)) {
						a_edited.externalPlugin = item.pluginName;
						a_edited.externalKey = item.widgetKey;
						a_dirty = true;
					}
				}
				ImGui::EndCombo();
			}
		}
		a_dirty |= ImGui::InputTextWithHint(Tr("Plugin Name", "Имя плагина"), "MySKSEPlugin", &a_edited.externalPlugin);
		a_dirty |= ImGui::InputTextWithHint(Tr("Widget Key", "Ключ виджета"), "arcane_resonance", &a_edited.externalKey);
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
		ImGui::SameLine();
		ImGui::TextDisabled("%s", Tr("(Use Preview mode to inspect 3D bar & popups)", "(Включите Предпросмотр для наглядности)"));

		if (ImGui::CollapsingHeader(Tr("3D Enemy & Ally Health Bars", "3D-шкалы врагов и союзников"), ImGuiTreeNodeFlags_DefaultOpen)) {
			auto& eb = wh.enemyBars;
			dirty |= ImGui::Checkbox(Tr("Enable 3D Actor Bars", "Включить 3D-шкалы над NPC"), &eb.enabled);
			dirty |= ImGui::Checkbox(Tr("Show Hostiles", "Враги"), &eb.showHostiles);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("Show Allies", "Союзники"), &eb.showAllies);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("Show Neutrals", "Нейтралы"), &eb.showNeutrals);

			dirty |= ImGui::Checkbox(Tr("Only in Combat or Damaged", "Только в бою или раненые"), &eb.onlyInCombatOrDamaged);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("LOS Visibility Check", "Проверка прямой видимости (LOS)"), &eb.losCheck);
			dirty |= ImGui::Checkbox(Tr("Always Show Crosshair Target", "Всегда показывать цель под прицелом"), &eb.showCrosshairTarget);

			if (ImGui::SliderFloat(Tr("Max Distance (u)", "Макс. дистанция"), &eb.maxDistance, 400.0f, 6000.0f, "%.0f")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderInt(Tr("Max Visible Bars", "Макс. шкал на экране"), &eb.maxBars, 1, 28)) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Bar Width", "Ширина шкалы"), &eb.barWidth, 40.0f, 260.0f, "%.0f px")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Bar Height", "Высота шкалы"), &eb.barHeight, 4.0f, 28.0f, "%.0f px")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Vertical Offset", "Смещение над головой"), &eb.verticalOffset, -20.0f, 80.0f, "%.0f")) { dirty = true; pushUndo = false; }
			dirty |= ImGui::Checkbox(Tr("Scale with Distance", "Масштабировать от дистанции"), &eb.scaleWithDistance);
			dirty |= ImGui::Checkbox(Tr("Show Name", "Имя"), &eb.showName);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("Show Level", "Уровень"), &eb.showLevel);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("HP Numbers", "Цифры HP"), &eb.showHpNumbers);
			dirty |= ImGui::Checkbox(Tr("Magicka / Stamina Sub-Bars", "Полоски магии и запаса сил"), &eb.showSubBars);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("Phantom Damage Trail", "Фантом урона"), &eb.showPhantomTrail);

			int shIdx = static_cast<int>(eb.barShape);
			if (ImGui::BeginCombo(Tr("3D Bar Shape", "Форма 3D-шкал"), HUD::BarShapeName(eb.barShape))) {
				for (int i = 0; i <= static_cast<int>(HUD::BarShape::Chevron); ++i) {
					const auto sh = static_cast<HUD::BarShape>(i);
					if (ImGui::Selectable(HUD::BarShapeName(sh), i == shIdx)) {
						eb.barShape = sh;
						dirty = true;
					}
				}
				ImGui::EndCombo();
			}
			dirty |= ColorEdit4Row(Tr("Hostile Start", "Враг цвет 1"), eb.hostileStart);
			dirty |= ColorEdit4Row(Tr("Hostile End", "Враг цвет 2"), eb.hostileEnd);
			dirty |= ColorEdit4Row(Tr("Ally Start", "Союзник цвет 1"), eb.allyStart);
			dirty |= ColorEdit4Row(Tr("Boss Accent", "Акцент босса"), eb.bossAccent);
		}

		if (ImGui::CollapsingHeader(Tr("Floating Damage & Healing Numbers", "Всплывающие цифры урона и лечения"), ImGuiTreeNodeFlags_DefaultOpen)) {
			auto& fd = wh.floatingDamage;
			dirty |= ImGui::Checkbox(Tr("Enable Floating Damage", "Включить Floating Damage"), &fd.enabled);
			dirty |= ImGui::Checkbox(Tr("Player Dealt", "Урон игрока"), &fd.showPlayerDealt);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("Player Taken", "Урон по игроку"), &fd.showPlayerTaken);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("NPC vs NPC", "NPC против NPC"), &fd.showNpcVsNpc);
			dirty |= ImGui::Checkbox(Tr("Show Healing (+HP)", "Показывать лечение"), &fd.showHealing);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("Show Blocked", "Блокированный урон"), &fd.showBlocked);
			ImGui::SameLine();
			dirty |= ImGui::Checkbox(Tr("Type Icons", "Иконки стихий/типа"), &fd.showTypeIcon);

			if (ImGui::SliderFloat(Tr("DoT Merge Window (s)", "Объединение DoT (сек)"), &fd.aggregateDotSec, 0.0f, 1.0f, "%.2fs")) { dirty = true; pushUndo = false; }
			if (ImGui::SliderFloat(Tr("Duration (s)", "Длительность (сек)"), &fd.durationSec, 0.4f, 3.0f, "%.2fs")) { dirty = true; pushUndo = false; }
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
			if (ImGui::SliderFloat(Tr("Duration (s)", "Длительность"), &hm.durationSec, 0.06f, 0.6f, "%.2fs")) { dirty = true; pushUndo = false; }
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

	void RenderSkinsAndPresetsTab(std::string& a_newPresetName, std::string& a_newSkinName, std::string& a_feedback)
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto* skinMgr = HUD::SkinManager::GetSingleton();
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

		ImGui::Separator();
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
					if (ImGui::BeginCombo(Game::CombatBuildSlotName(slot), preview)) {
						if (ImGui::Selectable(Tr("(No Auto-Switch)", "(Не переключать)"), bound.empty())) {
							bound.clear();
							apChanged = true;
						}
						for (const auto& pn : allPresets) {
							if (ImGui::Selectable(pn.c_str(), FormUtils::IEquals(pn, bound))) {
								bound = pn;
								apChanged = true;
							}
						}
						ImGui::EndCombo();
					}
					ImGui::PopID();
				}
			}
			if (apChanged) {
				sw->SetConfig(apCfg);
			}
		}

		ImGui::Separator();
		if (ImGui::CollapsingHeader(Tr("Theme / Skin Packs (Preserve Layout)", "Пакеты скинов (не сбивают позиции)"), ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::SetNextItemWidth(190.0f);
			ImGui::InputTextWithHint("##skinName", Tr("Skin pack name...", "Имя скина..."), &a_newSkinName);
			ImGui::SameLine();
			if (ImGui::Button(Tr("Save Skin", "Сохранить скин"))) {
				skinMgr->SaveSkinFromPreset(a_newSkinName, preset, a_feedback);
			}
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Refresh##sk", "Обновить##sk"))) {
				skinMgr->InvalidateSkinList();
			}

			const auto skins = skinMgr->ListSkins();
			if (ImGui::BeginChild("SkinListBox", ImVec2(0.0f, 120.0f), true)) {
				for (const auto& sk : skins) {
					ImGui::PushID(sk.c_str());
					const bool active = FormUtils::IEquals(sk, preset.activeSkin);
					if (active) ImGui::TextColored(Theme::kGood, "* %s", sk.c_str());
					else ImGui::TextUnformatted(sk.c_str());
					ImGui::SameLine(230.0f);
					if (ImGui::SmallButton(Tr("Apply Style", "Применить стиль"))) {
						engine->ApplySkinPack(sk, a_feedback);
					}
					ImGui::PopID();
				}
			}
			ImGui::EndChild();
		}

		ImGui::Separator();
		ImGui::TextColored(Theme::kAccent, "%s", Tr("Full Layout Presets (JSON)", "Полные пресеты раскладки (JSON)"));
		ImGui::SetNextItemWidth(200.0f);
		ImGui::InputTextWithHint("##presetName", Tr("Preset name...", "Имя пресета..."), &a_newPresetName);
		ImGui::SameLine();
		if (ImGui::Button(Tr("Save As", "Сохранить как"))) {
			engine->SavePreset(a_newPresetName, a_feedback);
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Refresh##pr", "Обновить##pr"))) {
			engine->InvalidatePresetList();
		}
		if (!a_feedback.empty()) {
			ImGui::TextColored(Theme::kGood, "%s", a_feedback.c_str());
		}

		const auto list = engine->ListPresets();
		if (ImGui::BeginChild("PresetList", ImVec2(0.0f, 0.0f), true)) {
			for (const auto& name : list) {
				ImGui::PushID(name.c_str());
				const bool active = FormUtils::IEquals(name, preset.name);
				if (active) ImGui::TextColored(Theme::kGood, "* %s", name.c_str());
				else ImGui::TextUnformatted(name.c_str());
				ImGui::SameLine(225.0f);
				if (ImGui::SmallButton(Tr("Load", "Загрузить"))) {
					engine->LoadPreset(name, a_feedback);
				}
				ImGui::SameLine();
				if (ImGui::SmallButton(Tr("Delete", "Удалить"))) {
					engine->DeletePreset(name);
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();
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
