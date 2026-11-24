#include "UI/EditorWindow.h"
#include "Core/Config.h"
#include "Core/PerfMonitor.h"
#include "Core/SessionManager.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/HudTypes.h"
#include "HUD/TextureManager.h"
#include "UI/EditorPanels.h"
#include "UI/HotkeyManager.h"
#include "UI/Localization.h"
#include "UI/OverlayRenderer.h"
#include "UI/Theme.h"
#include "Utils/KeyCodes.h"

namespace Elerium::UI
{
	namespace
	{
		bool ColorEditRow(const char* a_label, ImVec4& a_col)
		{
			return ImGui::ColorEdit4(a_label, &a_col.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_DisplayHex);
		}
	}

	EditorWindow* EditorWindow::GetSingleton()
	{
		static EditorWindow instance;
		return &instance;
	}

	void EditorWindow::CancelKeyCaptures()
	{
		capturingEditorKey_ = false;
		capturingHudKey_ = false;
	}

	void EditorWindow::Render()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		if (!ImGui::GetIO().WantTextInput && !HotkeyManager::GetSingleton()->IsCaptureActive()) {
			const float step = ImGui::GetIO().KeyShift ? 10.0f : 1.0f;
			if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) engine->NudgeSelectedWidget(-step, 0.0f);
			if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) engine->NudgeSelectedWidget(step, 0.0f);
			if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) engine->NudgeSelectedWidget(0.0f, -step);
			if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) engine->NudgeSelectedWidget(0.0f, step);
		}

		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		if (cfg.compactBar) {
			RenderCompactBar();
			suppressCanvasDrag_ = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive();
			return;
		}

		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowSizeConstraints(ImVec2(450.0f, 380.0f), ImVec2(std::max(480.0f, disp.x * 0.95f), std::max(420.0f, disp.y * 0.95f)));
		if (cfg.editorWidth >= 420.0f && cfg.editorHeight >= 360.0f) {
			const ImVec2 tsz(
				std::clamp(cfg.editorWidth, 450.0f, std::max(480.0f, disp.x - 16.0f)),
				std::clamp(cfg.editorHeight, 380.0f, std::max(420.0f, disp.y - 16.0f)));
			ImGui::SetNextWindowSize(tsz, ImGuiCond_Once);
		} else {
			ImGui::SetNextWindowSize(ImVec2(std::min(580.0f, disp.x * 0.44f), std::min(780.0f, disp.y * 0.86f)), ImGuiCond_FirstUseEver);
		}
		if (cfg.editorPosX >= 0.0f && cfg.editorPosY >= 0.0f) {
			const ImVec2 tpos(
				std::clamp(cfg.editorPosX, 0.0f, std::max(0.0f, disp.x - 140.0f)),
				std::clamp(cfg.editorPosY, 0.0f, std::max(0.0f, disp.y - 60.0f)));
			ImGui::SetNextWindowPos(tpos, ImGuiCond_Once);
		} else {
			ImGui::SetNextWindowPos(ImVec2(disp.x - 600.0f, 42.0f), ImGuiCond_FirstUseEver);
		}

		bool open = true;
		const std::string title = std::format("Elerium UI Studio v{}###EleriumEditorWin", ELERIUM_VERSION_STRING);
		if (ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse)) {
			const ImVec2 curPos = ImGui::GetWindowPos();
			const ImVec2 curSize = ImGui::GetWindowSize();
			if (!winGeomInit_) {
				winGeomInit_ = true;
				lastPosX_ = curPos.x;
				lastPosY_ = curPos.y;
				lastW_ = curSize.x;
				lastH_ = curSize.y;
			} else {
				const bool moved =
					std::abs(curPos.x - lastPosX_) >= 1.0f ||
					std::abs(curPos.y - lastPosY_) >= 1.0f ||
					std::abs(curSize.x - lastW_) >= 1.0f ||
					std::abs(curSize.y - lastH_) >= 1.0f;
				if (moved) {
					lastPosX_ = curPos.x;
					lastPosY_ = curPos.y;
					lastW_ = curSize.x;
					lastH_ = curSize.y;
					winGeomDirty_ = true;
				}
				if (winGeomDirty_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
					winGeomDirty_ = false;
					Core::ConfigManager::GetSingleton()->Update([curPos, curSize](Core::PluginConfig& c) {
						c.editorPosX = std::max(0.0f, curPos.x);
						c.editorPosY = std::max(0.0f, curPos.y);
						c.editorWidth = curSize.x;
						c.editorHeight = curSize.y;
					});
					Core::ConfigManager::GetSingleton()->FlushIfDirty();
					OverlayRenderer::GetSingleton()->RequestSaveUiIni();
				}
			}

			RenderToolbar();
			ImGui::Separator();

			if (ImGui::BeginTabBar("EleriumTabs")) {
				if (ImGui::BeginTabItem(Tr("Widgets & Inspector", "Виджеты и Свойства"))) {
					RenderWidgetsTab();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(Tr("3D World & Damage", "3D-мир и Урон"))) {
					EditorPanels::RenderWorldHudTab();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(Tr("Skins & Presets", "Скины и Пресеты"))) {
					EditorPanels::RenderSkinsAndPresetsTab(newPresetName_, newSkinName_, presetFeedback_);
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(Tr("Vanilla HUD", "Ванильный HUD"))) {
					RenderVanillaHudTab();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(Tr("Settings & Perf", "Настройки и FPS"))) {
					RenderSettingsTab();
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
		}
		suppressCanvasDrag_ = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByPopup) ||
		                      ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive();
		ImGui::End();

		if (!open) {
			Core::SessionManager::GetSingleton()->CloseEditor();
		}
	}

	void EditorWindow::RenderCompactBar()
	{
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, 12.0f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.0f));
		if (ImGui::Begin("Elerium Studio Bar###EleriumCompactBar", nullptr,
				ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
			auto* engine = HUD::HudLayoutEngine::GetSingleton();
			ImGui::TextColored(Theme::kAccent, "Elerium UI");
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Expand Studio", "Развернуть студию"))) {
				Core::ConfigManager::GetSingleton()->Update([](Core::PluginConfig& c) { c.compactBar = false; });
			}
			ImGui::SameLine();
			bool prev = engine->IsPreviewMode();
			if (prev) Theme::PushActiveButtonStyle();
			if (ImGui::SmallButton(Tr("Preview", "Предпросмотр"))) {
				engine->SetPreviewMode(!prev);
			}
			if (prev) Theme::PopActiveButtonStyle();
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Undo", "Отмена")) && engine->CanUndo()) engine->Undo();
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Redo", "Повтор")) && engine->CanRedo()) engine->Redo();
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Save", "Сохранить"))) {
				std::string msg;
				engine->SavePreset(engine->GetPresetCopy().name, msg);
				Core::SessionManager::GetSingleton()->SetStatusToast(msg);
			}
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Close", "Закрыть"))) {
				Core::SessionManager::GetSingleton()->CloseEditor();
			}
		}
		ImGui::End();
	}

	void EditorWindow::RenderToolbar()
	{
		auto* session = Core::SessionManager::GetSingleton();
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();

		bool hudOn = cfg.hudEnabled;
		if (hudOn) Theme::PushActiveButtonStyle();
		if (ImGui::SmallButton(hudOn ? Tr("HUD: ON", "HUD: ВКЛ") : Tr("HUD: OFF", "HUD: ВЫКЛ"))) {
			session->ToggleHudMaster();
		}
		if (hudOn) Theme::PopActiveButtonStyle();

		ImGui::SameLine();
		bool prev = engine->IsPreviewMode();
		if (prev) Theme::PushActiveButtonStyle();
		if (ImGui::SmallButton(Tr("Preview", "Предпросмотр"))) {
			engine->SetPreviewMode(!prev);
		}
		if (prev) Theme::PopActiveButtonStyle();

		ImGui::SameLine();
		bool paused = session->IsGamePaused();
		if (paused) Theme::PushActiveButtonStyle();
		if (ImGui::SmallButton(paused ? Tr("Paused", "Пауза") : Tr("Live World", "Живой мир"))) {
			session->SetGamePaused(!paused);
		}
		if (paused) Theme::PopActiveButtonStyle();

		ImGui::SameLine();
		bool snap = cfg.snapToGrid;
		if (snap) Theme::PushActiveButtonStyle();
		if (ImGui::SmallButton(Tr("Grid", "Сетка"))) {
			Core::ConfigManager::GetSingleton()->Update([snap](Core::PluginConfig& c) { c.snapToGrid = !snap; });
		}
		if (snap) Theme::PopActiveButtonStyle();

		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Compact", "Компакт"))) {
			Core::ConfigManager::GetSingleton()->Update([](Core::PluginConfig& c) { c.compactBar = true; });
		}

		ImGui::BeginDisabled(!engine->CanUndo());
		if (ImGui::SmallButton(Tr("Undo", "Отмена"))) engine->Undo();
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(!engine->CanRedo());
		if (ImGui::SmallButton(Tr("Redo", "Повтор"))) engine->Redo();
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Save Preset", "Сохранить пресет"))) {
			std::string msg;
			engine->SavePreset(engine->GetPresetCopy().name, msg);
			session->SetStatusToast(msg);
		}

		const auto toast = session->GetStatusToast();
		if (!toast.empty()) {
			ImGui::SameLine();
			ImGui::TextColored(Theme::kGood, "%s", toast.c_str());
		}

		if (engine->IsPreviewMode()) {
			auto ps = engine->GetPreviewState();
			bool changed = false;
			if (ImGui::CollapsingHeader(Tr("Preview Simulation Values", "Тестовые значения предпросмотра"))) {
				changed |= ImGui::SliderFloat("HP %##prv", &ps.hpPct, 0.0f, 1.0f, "%.2f");
				changed |= ImGui::SliderFloat("MP %##prv", &ps.mpPct, 0.0f, 1.0f, "%.2f");
				changed |= ImGui::SliderFloat("SP %##prv", &ps.spPct, 0.0f, 1.0f, "%.2f");
				changed |= ImGui::SliderFloat("Target %##prv", &ps.targetPct, 0.0f, 1.0f, "%.2f");
				changed |= ImGui::SliderFloat("Shout s##prv", &ps.shoutSec, 0.0f, 30.0f, "%.1fs");
				changed |= ImGui::SliderFloat("Sneak %##prv", &ps.sneakLevel, 0.0f, 100.0f, "%.0f%%");
				changed |= ImGui::Checkbox("Boss Target##prv", &ps.targetBoss);
				ImGui::SameLine();
				changed |= ImGui::Checkbox("Hostile##prv", &ps.targetHostile);
				if (changed) engine->SetPreviewState(ps);
			}
		}
	}

	void EditorWindow::RenderWidgetsTab()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto* session = Core::SessionManager::GetSingleton();
		const auto preset = engine->GetPresetCopy();
		std::string selId = engine->GetSelectedWidgetId();
		if (selId.empty() && !preset.widgets.empty()) {
			selId = preset.widgets.front().id;
			engine->SetSelectedWidgetId(selId);
		}

		static constexpr HUD::WidgetKind kKinds[] = {
			HUD::WidgetKind::HealthBar, HUD::WidgetKind::MagickaBar, HUD::WidgetKind::StaminaBar,
			HUD::WidgetKind::ShoutCooldown, HUD::WidgetKind::OxygenBar, HUD::WidgetKind::XpProgressBar,
			HUD::WidgetKind::TargetBar, HUD::WidgetKind::BossBar, HUD::WidgetKind::CompanionBars,
			HUD::WidgetKind::CompassStrip, HUD::WidgetKind::StealthIndicator,
			HUD::WidgetKind::EquipmentSummary, HUD::WidgetKind::EquipSlotWidget,
			HUD::WidgetKind::ActiveEffectsList, HUD::WidgetKind::PlayerInfoClock, HUD::WidgetKind::NotificationFeed,
			HUD::WidgetKind::ActorValueBar, HUD::WidgetKind::SurvivalBar, HUD::WidgetKind::WeaponChargeBar,
			HUD::WidgetKind::CustomGlobalBar, HUD::WidgetKind::PerfStats, HUD::WidgetKind::ExternalPluginWidget
		};

		ImGui::SetNextItemWidth(175.0f);
		if (ImGui::BeginCombo("##addKind", HUD::WidgetKindName(kKinds[addWidgetKindIdx_]))) {
			for (int i = 0; i < static_cast<int>(std::size(kKinds)); ++i) {
				if (ImGui::Selectable(HUD::WidgetKindName(kKinds[i]), i == addWidgetKindIdx_)) {
					addWidgetKindIdx_ = i;
				}
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("+ Add", "+ Доб."))) {
			engine->AddWidget(kKinds[addWidgetKindIdx_]);
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Dup", "Дубл."))) {
			engine->DuplicateSelectedWidget();
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Del", "Удал."))) {
			engine->DeleteSelectedWidget();
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Copy JSON", "Коп. JSON"))) {
			const std::string j = engine->ExportSelectedWidgetJson();
			if (!j.empty()) {
				ImGui::SetClipboardText(j.c_str());
				session->SetStatusToast(Tr("Widget JSON copied", "JSON виджета скопирован"));
			}
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Paste JSON", "Вст. JSON"))) {
			if (const char* clip = ImGui::GetClipboardText(); clip) {
				std::string msg;
				engine->ImportWidgetFromJson(clip, msg);
				session->SetStatusToast(msg);
			}
		}

		ImGui::Separator();

		if (ImGui::BeginChild("WidgetListBox", ImVec2(0.0f, 130.0f), true)) {
			for (const auto& w : preset.widgets) {
				ImGui::PushID(w.id.c_str());
				bool en = w.enabled;
				if (ImGui::Checkbox("##en", &en)) {
					engine->WithPresetWrite([id = w.id, en](HUD::HudPreset& p) {
						for (auto& item : p.widgets) {
							if (item.id == id) { item.enabled = en; break; }
						}
					});
				}
				ImGui::SameLine();
				const std::string lbl = std::format("{} [z={}{}]###sel",
					w.label, w.zOrder, w.locked ? ", Lock" : "");
				if (ImGui::Selectable(lbl.c_str(), w.id == selId)) {
					engine->SetSelectedWidgetId(w.id);
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();

		auto curPreset = engine->GetPresetCopy();
		HUD::HudWidgetConfig* selPtr = nullptr;
		for (auto& w : curPreset.widgets) {
			if (w.id == engine->GetSelectedWidgetId()) {
				selPtr = &w;
				break;
			}
		}
		if (!selPtr) return;

		HUD::HudWidgetConfig edited = *selPtr;
		bool dirtyEdit = false;
		bool pushUndo = true;

		if (ImGui::BeginChild("WidgetInspector", ImVec2(0.0f, 0.0f), true)) {
			ImGui::TextColored(Theme::kAccent, "%s (%s)", edited.label.c_str(), HUD::WidgetKindName(edited.kind));
			dirtyEdit |= ImGui::InputText(Tr("Label", "Название"), &edited.label);
			dirtyEdit |= ImGui::Checkbox(Tr("Enabled", "Включён"), &edited.enabled);
			ImGui::SameLine();
			dirtyEdit |= ImGui::Checkbox(Tr("Lock Position", "Зафиксировать"), &edited.locked);
			ImGui::SameLine();
			if (ImGui::SmallButton("Z-")) engine->MoveSelectedZOrder(-1);
			ImGui::SameLine();
			if (ImGui::SmallButton("Z+")) engine->MoveSelectedZOrder(1);
			ImGui::SameLine();
			if (ImGui::SmallButton(Tr("Flip H/V", "Гориз.<->Верт."))) {
				engine->FlipSelectedOrientation();
				ImGui::EndChild();
				return;
			}

			if (ImGui::CollapsingHeader(Tr("Layout & 9-Point Anchor", "Позиция и Якорь"), ImGuiTreeNodeFlags_DefaultOpen)) {
				int curAnc = static_cast<int>(edited.anchor);
				if (ImGui::BeginCombo(Tr("Anchor Point", "Точка привязки"), HUD::AnchorPointName(edited.anchor))) {
					for (int i = 0; i <= static_cast<int>(HUD::AnchorPoint::BottomRight); ++i) {
						const auto ap = static_cast<HUD::AnchorPoint>(i);
						if (ImGui::Selectable(HUD::AnchorPointName(ap), i == curAnc)) {
							engine->ReparentWidgetAnchor(edited.id, ap, ImGui::GetIO().DisplaySize);
							ImGui::EndCombo();
							ImGui::EndChild();
							return;
						}
					}
					ImGui::EndCombo();
				}
				if (ImGui::DragFloat(Tr("Offset X", "Смещение X"), &edited.offsetX, 1.0f, -2000.0f, 2000.0f, "%.1f")) { dirtyEdit = true; pushUndo = false; }
				if (ImGui::DragFloat(Tr("Offset Y", "Смещение Y"), &edited.offsetY, 1.0f, -2000.0f, 2000.0f, "%.1f")) { dirtyEdit = true; pushUndo = false; }
				if (ImGui::DragFloat(Tr("Width", "Ширина"), &edited.width, 1.0f, 6.0f, 2400.0f, "%.0f")) { dirtyEdit = true; pushUndo = false; }
				if (ImGui::DragFloat(Tr("Height", "Высота"), &edited.height, 0.5f, 6.0f, 900.0f, "%.0f")) { dirtyEdit = true; pushUndo = false; }
				if (ImGui::SliderFloat(Tr("Scale", "Масштаб"), &edited.scale, 0.4f, 3.0f, "%.2fx")) { dirtyEdit = true; pushUndo = false; }
			}

			if (ImGui::CollapsingHeader(Tr("Appearance & Style", "Внешний вид и Скин"), ImGuiTreeNodeFlags_DefaultOpen)) {
				int shapeIdx = static_cast<int>(edited.barShape);
				if (ImGui::BeginCombo(Tr("Shape", "Форма"), HUD::BarShapeName(edited.barShape))) {
					for (int i = 0; i <= static_cast<int>(HUD::BarShape::RadialArc); ++i) {
						const auto sh = static_cast<HUD::BarShape>(i);
						if (ImGui::Selectable(HUD::BarShapeName(sh), i == shapeIdx)) {
							edited.barShape = sh;
							dirtyEdit = true;
						}
					}
					ImGui::EndCombo();
				}
				int dirIdx = static_cast<int>(edited.fillDir);
				if (ImGui::BeginCombo(Tr("Fill Direction", "Направление"), HUD::FillDirectionName(edited.fillDir))) {
					for (int i = 0; i <= static_cast<int>(HUD::FillDirection::VerticalCenterOut); ++i) {
						const auto fd = static_cast<HUD::FillDirection>(i);
						if (ImGui::Selectable(HUD::FillDirectionName(fd), i == dirIdx)) {
							edited.fillDir = fd;
							dirtyEdit = true;
						}
					}
					ImGui::EndCombo();
				}
				if (edited.barShape == HUD::BarShape::Skewed) {
					dirtyEdit |= ImGui::SliderFloat(Tr("Skew Angle", "Скос (град.)"), &edited.style.skewDeg, -25.0f, 25.0f, "%.1f");
				} else if (edited.barShape == HUD::BarShape::Rounded) {
					dirtyEdit |= ImGui::SliderFloat(Tr("Rounding", "Скругление"), &edited.style.rounding, 0.0f, 24.0f, "%.1f");
				} else if (edited.barShape == HUD::BarShape::Segmented) {
					dirtyEdit |= ImGui::SliderInt(Tr("Segments", "Деления"), &edited.style.segments, 2, 32);
				} else if (HUD::IsRadialShape(edited.barShape)) {
					dirtyEdit |= ImGui::SliderFloat(Tr("Ring Thickness", "Толщина кольца"), &edited.style.radialThickness, 2.0f, 36.0f, "%.1f");
					if (edited.barShape == HUD::BarShape::RadialRing) {
						dirtyEdit |= ImGui::SliderFloat(Tr("Start Angle", "Начальный угол"), &edited.style.radialStartAngleDeg, -180.0f, 180.0f, "%.0f deg");
					}
				}
				dirtyEdit |= ImGui::SliderFloat(Tr("Border Size", "Толщина рамки"), &edited.style.borderThickness, 0.0f, 6.0f, "%.1f");

				dirtyEdit |= ColorEditRow(Tr("Fill Start", "Цвет заливки 1"), edited.style.fillColorStart);
				dirtyEdit |= ColorEditRow(Tr("Fill End", "Цвет заливки 2"), edited.style.fillColorEnd);
				dirtyEdit |= ColorEditRow(Tr("Phantom Color", "Фантомная полоса"), edited.style.phantomColor);
				dirtyEdit |= ColorEditRow(Tr("Background", "Фон"), edited.style.bgColor);
				dirtyEdit |= ColorEditRow(Tr("Border Color", "Рамка"), edited.style.borderColor);
				dirtyEdit |= ColorEditRow(Tr("Text Color", "Текст"), edited.style.textColor);

				dirtyEdit |= ImGui::Checkbox(Tr("Phantom Trail", "Фантом урона"), &edited.style.enablePhantom);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Pulse Low", "Пульсация малого запаса"), &edited.style.pulseWhenLow);

				int tlIdx = static_cast<int>(edited.textLayout);
				if (ImGui::BeginCombo(Tr("Text Layout", "Размещение текста"), HUD::TextLayoutName(edited.textLayout))) {
					for (int i = 0; i <= static_cast<int>(HUD::TextLayout::Right); ++i) {
						const auto tl = static_cast<HUD::TextLayout>(i);
						if (ImGui::Selectable(HUD::TextLayoutName(tl), i == tlIdx)) {
							edited.textLayout = tl;
							dirtyEdit = true;
						}
					}
					ImGui::EndCombo();
				}
				dirtyEdit |= ImGui::SliderFloat(Tr("Font Scale", "Размер шрифта"), &edited.style.fontScale, 0.5f, 2.5f, "%.2fx");
				dirtyEdit |= ImGui::Checkbox(Tr("Show Numbers", "Числа"), &edited.style.showValueNumbers);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Show %", "Проценты"), &edited.style.showPercent);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Shadow", "Тень текста"), &edited.style.showTextShadow);

				dirtyEdit |= ImGui::InputTextWithHint(Tr("BG Texture (.png/.dds)", "Текстура фона"), "bar_bg.png", &edited.style.bgTexturePath);
				dirtyEdit |= ImGui::InputTextWithHint(Tr("Frame Texture (.png/.dds)", "Текстура рамки"), "bar_frame.png", &edited.style.frameTexturePath);
				dirtyEdit |= ImGui::SliderFloat(Tr("9-Slice Margin (px)", "Отступ 9-Slice (px)"), &edited.style.sliceMargin, 0.0f, 32.0f, "%.0f px");
			}

			if (edited.kind == HUD::WidgetKind::EquipmentSummary ||
			    edited.kind == HUD::WidgetKind::EquipSlotWidget ||
			    edited.kind == HUD::WidgetKind::ActiveEffectsList) {
				if (ImGui::CollapsingHeader(Tr("Item / Icon Options", "Миниатюры и детали экипировки"), ImGuiTreeNodeFlags_DefaultOpen)) {
					EditorPanels::RenderItemWidgetInspector(edited, dirtyEdit);
				}
			}

			if (edited.kind == HUD::WidgetKind::CompassStrip) {
				if (ImGui::CollapsingHeader(Tr("Extended Compass & Markers", "Расширенный компас и метки"), ImGuiTreeNodeFlags_DefaultOpen)) {
					EditorPanels::RenderCompassOptionsInspector(edited, dirtyEdit);
				}
			}

			if (edited.kind == HUD::WidgetKind::ExternalPluginWidget) {
				if (ImGui::CollapsingHeader(Tr("External Plugin Binding", "Внешний плагин (SDK)"), ImGuiTreeNodeFlags_DefaultOpen)) {
					EditorPanels::RenderExternalWidgetInspector(edited, dirtyEdit);
				}
			}

			if (ImGui::CollapsingHeader(Tr("Dynamic Visibility & Data", "Видимость и Данные"), ImGuiTreeNodeFlags_DefaultOpen)) {
				int vIdx = static_cast<int>(edited.visibility.mode);
				if (ImGui::BeginCombo(Tr("Show Condition", "Условие показа"), HUD::VisibilityModeName(edited.visibility.mode))) {
					for (int i = 0; i <= static_cast<int>(HUD::VisibilityMode::HasCompanions); ++i) {
						const auto vm = static_cast<HUD::VisibilityMode>(i);
						if (ImGui::Selectable(HUD::VisibilityModeName(vm), i == vIdx)) {
							edited.visibility.mode = vm;
							dirtyEdit = true;
						}
					}
					ImGui::EndCombo();
				}
				if (edited.visibility.mode == HUD::VisibilityMode::BelowThreshold ||
				    edited.visibility.mode == HUD::VisibilityMode::AboveThreshold) {
					dirtyEdit |= ImGui::SliderFloat(Tr("Threshold %", "Порог %"), &edited.visibility.thresholdPct, 0.05f, 0.99f, "%.2f");
				}
				dirtyEdit |= ImGui::Checkbox(Tr("Hide in Menus", "Скрывать в меню"), &edited.visibility.hideInMenus);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Hide in Dialogue", "Скрывать в диалоге"), &edited.visibility.hideInDialogue);
				dirtyEdit |= ImGui::SliderFloat(Tr("Min Opacity", "Мин. прозрачность"), &edited.visibility.minOpacity, 0.0f, 1.0f, "%.2f");
				dirtyEdit |= ImGui::SliderFloat(Tr("Max Opacity", "Макс. прозрачность"), &edited.visibility.maxOpacity, 0.0f, 1.0f, "%.2f");
				dirtyEdit |= ImGui::SliderFloat(Tr("Fade In Speed", "Скорость появления"), &edited.visibility.fadeInSpeed, 1.0f, 20.0f, "%.1f");
				dirtyEdit |= ImGui::SliderFloat(Tr("Fade Out Speed", "Скорость затухания"), &edited.visibility.fadeOutSpeed, 0.5f, 15.0f, "%.1f");

				if (edited.kind == HUD::WidgetKind::CustomGlobalBar ||
				    edited.kind == HUD::WidgetKind::ActorValueBar ||
				    edited.kind == HUD::WidgetKind::SurvivalBar ||
				    edited.kind == HUD::WidgetKind::WeaponChargeBar) {
					EditorPanels::RenderDataBindingInspector(edited, dirtyEdit);
				}
				EditorPanels::RenderConditionBuilderInspector(edited, dirtyEdit);
			}
		}
		ImGui::EndChild();

		if (dirtyEdit) {
			engine->WithPresetWrite([edited](HUD::HudPreset& p) {
				for (auto& w : p.widgets) {
					if (w.id == edited.id) {
						w = edited;
						break;
					}
				}
			}, pushUndo);
		}
	}

	void EditorWindow::RenderVanillaHudTab()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto  flags = engine->GetVanillaFlags();
		bool  changed = false;

		ImGui::TextWrapped("%s", Tr(
			"Non-destructive runtime Scaleform visibility control (never overwrites .swf files). Hide vanilla elements you replaced with Elerium widgets.",
			"Безопасное скрытие элементов HUDMenu в памяти (без перезаписи .swf). Скройте стандартные бары, которые вы заменили в Elerium UI."));
		ImGui::Spacing();

		if (ImGui::Button(Tr("Hide Replaced Combat Bars", "Скрыть бары + компас + скрытность + врагов"))) {
			flags.hideHealth = true;
			flags.hideMagicka = true;
			flags.hideStamina = true;
			flags.hideCompass = true;
			flags.hideStealth = true;
			flags.hideEnemyHealth = true;
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Show All Vanilla", "Показать весь ванильный HUD"))) {
			flags = HUD::VanillaHudFlags{};
			changed = true;
		}
		ImGui::Separator();

		changed |= ImGui::Checkbox(Tr("Hide Vanilla Health Bar", "Скрыть ванильное Здоровье"), &flags.hideHealth);
		changed |= ImGui::Checkbox(Tr("Hide Vanilla Magicka Bar", "Скрыть ванильную Магию"), &flags.hideMagicka);
		changed |= ImGui::Checkbox(Tr("Hide Vanilla Stamina Bar", "Скрыть ванильную Выносливость"), &flags.hideStamina);
		changed |= ImGui::Checkbox(Tr("Hide Vanilla Compass", "Скрыть ванильный Компас"), &flags.hideCompass);
		changed |= ImGui::Checkbox(Tr("Hide Vanilla Shout Meter", "Скрыть индикатор Крика"), &flags.hideShout);
		changed |= ImGui::Checkbox(Tr("Hide Vanilla Stealth Eye", "Скрыть глаз Скрытности"), &flags.hideStealth);
		changed |= ImGui::Checkbox(Tr("Hide Vanilla Crosshair", "Скрыть прицел"), &flags.hideCrosshair);
		changed |= ImGui::Checkbox(Tr("Hide Vanilla Enemy Health", "Скрыть полосу врага"), &flags.hideEnemyHealth);
		changed |= ImGui::Checkbox(Tr("Hide Enchantment Charge Meters", "Скрыть индикаторы заряда оружия"), &flags.hideChargeMeters);

		if (changed) {
			engine->WithPresetWrite([flags](HUD::HudPreset& p) {
				p.vanillaHud = flags;
			});
		}
	}

	void EditorWindow::RenderSettingsTab()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		const auto ps = Core::PerfMonitor::GetSingleton()->GetSnapshot();

		ImGui::TextColored(Theme::kAccent, "Elerium UI Studio v%s", ELERIUM_VERSION_STRING);

		if (ImGui::CollapsingHeader(Tr("Real-Time Performance & Bottleneck Profiler", "Профайлер производительности по фазам"), ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::TextColored(Theme::kGood, "FPS: %.1f (%.2f ms) | Active 3D Bars: %d | Damage Popups: %d",
				ps.fps, ps.frameTimeMs, ps.activeWorldBars, ps.activeDamagePopups);
			if (ImGui::BeginTable("PerfBreakdownTbl", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg)) {
				auto row = [](const char* name, std::uint64_t us, std::uint64_t warnUs) {
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextUnformatted(name);
					ImGui::TableSetColumnIndex(1);
					const ImVec4 c = (us >= warnUs) ? Theme::kWarn : Theme::kGood;
					ImGui::TextColored(c, "%llu us (%.3f ms)", us, static_cast<double>(us) / 1000.0);
				};
				row(Tr("Total EndFrame Overhead", "Общее время EndFrame"), ps.endFrameUs, 1500);
				row(Tr("Telemetry + CombatTracker (Game Thread)", "Телеметрия и CombatTracker"), ps.telemetryUs, 600);
				row(Tr("3D World HUD (Bars + Damage + HitMarker)", "3D-мир (Шкалы врагов + Урон)"), ps.worldHudUs, 400);
				row(Tr("2D Modular Canvas HUD", "2D Виджеты HUD"), ps.canvasHudUs, 500);
				row(Tr("Studio Editor Window (only when open)", "Окно редактора (только открыто)"), ps.editorUs, 600);
				row(Tr("DX11 Ring Submit", "DX11 Отрисовка"), ps.dx11DrawUs, 400);
				row(Tr("MainTask Budget / sec", "Задачи MainTask / сек"), ps.mainTaskUsPerSec, 1500);
				ImGui::EndTable();
			}
			ImGui::TextColored(Theme::kMuted, "ImGui Geometry: %d vertices, %d draw commands",
				ps.lastVtxCount, ps.lastDrawCmdCount);
		}
		ImGui::Separator();

		ImGui::AlignTextToFramePadding();
		ImGui::Text("%s:", Tr("Editor Hotkey", "Клавиша редактора"));
		ImGui::SameLine();
		if (capturingEditorKey_) Theme::PushActiveButtonStyle();
		const std::string edLbl = capturingEditorKey_
		                              ? Tr("Press key...", "Нажмите клавишу...")
		                              : Utils::KeyCodes::FormatKeyBadge(static_cast<int>(cfg.toggleEditorKey));
		if (ImGui::Button((edLbl + "##edHk").c_str(), ImVec2(170.0f, 0.0f))) {
			capturingEditorKey_ = !capturingEditorKey_;
			capturingHudKey_ = false;
			if (capturingEditorKey_) {
				HotkeyManager::GetSingleton()->SetCaptureCallback([this](int dx) {
					HotkeyManager::GetSingleton()->ClearCaptureCallback();
					capturingEditorKey_ = false;
					if (dx <= 1 || dx > 255) return;
					Core::ConfigManager::GetSingleton()->Update([dx](Core::PluginConfig& c) {
						c.toggleEditorKey = static_cast<std::uint32_t>(dx);
					});
					HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
				});
			} else {
				HotkeyManager::GetSingleton()->ClearCaptureCallback();
			}
		}
		if (capturingEditorKey_) Theme::PopActiveButtonStyle();

		ImGui::AlignTextToFramePadding();
		ImGui::Text("%s:", Tr("UI Language", "Язык интерфейса"));
		ImGui::SameLine();
		const bool isEn = (cfg.language != "ru");
		if (isEn) Theme::PushActiveButtonStyle();
		if (ImGui::Button("English##langEn", ImVec2(95.0f, 0.0f))) {
			SetUiLanguage(UiLang::English);
			Core::ConfigManager::GetSingleton()->FlushIfDirty();
		}
		if (isEn) Theme::PopActiveButtonStyle();
		ImGui::SameLine();
		if (!isEn) Theme::PushActiveButtonStyle();
		if (ImGui::Button("Русский##langRu", ImVec2(95.0f, 0.0f))) {
			SetUiLanguage(UiLang::Russian);
			Core::ConfigManager::GetSingleton()->FlushIfDirty();
		}
		if (!isEn) Theme::PopActiveButtonStyle();

		bool pauseEdit = cfg.pauseInEditor;
		if (ImGui::Checkbox(Tr("Pause game while editor is open", "Пауза мира при открытом редакторе"), &pauseEdit)) {
			Core::ConfigManager::GetSingleton()->Update([pauseEdit](Core::PluginConfig& c) { c.pauseInEditor = pauseEdit; });
			Core::SessionManager::GetSingleton()->SetGamePaused(pauseEdit);
		}

		bool guides = cfg.showGuides;
		if (ImGui::Checkbox(Tr("Show magnetic alignment guides", "Показывать линии выравнивания"), &guides)) {
			Core::ConfigManager::GetSingleton()->Update([guides](Core::PluginConfig& c) { c.showGuides = guides; });
		}

		float gridSz = cfg.gridSize;
		ImGui::SetNextItemWidth(180.0f);
		if (ImGui::SliderFloat(Tr("Snap Grid Step (px)", "Шаг сетки (px)"), &gridSz, 2.0f, 32.0f, "%.0f px")) {
			Core::ConfigManager::GetSingleton()->Update([gridSz](Core::PluginConfig& c) { c.gridSize = gridSz; });
		}

		if (ImGui::Button(Tr("Reload Custom Textures", "Перезагрузить текстуры (.png/.dds)"))) {
			HUD::TextureManager::GetSingleton()->ClearCache();
			Core::SessionManager::GetSingleton()->SetStatusToast(Tr("Texture cache cleared", "Кэш текстур очищен"));
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Save EleriumUI.ini", "Сохранить EleriumUI.ini"))) {
			Core::ConfigManager::GetSingleton()->Save();
			Core::SessionManager::GetSingleton()->SetStatusToast(Tr("Saved EleriumUI.ini", "EleriumUI.ini сохранён"));
		}

		ImGui::Separator();
		EditorPanels::RenderExternalApiPanel();
	}
}
