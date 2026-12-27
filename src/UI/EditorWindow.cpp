#include "UI/EditorWindow.h"
#include "UI/MenuSkin.h"
#include "Core/Config.h"
#include "Core/SessionManager.h"
#include "Game/VanillaHudSuppressor.h"
#include "HUD/HudCanvasRenderer.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/HudTypes.h"
#include "UI/EditorPanels.h"
#include "UI/HotkeyManager.h"
#include "UI/Localization.h"
#include "UI/ScreenElements.h"
#include "UI/SettingsCenter.h"
#include "UI/Theme.h"
#include "UI/WheelCombo.h"
#include "Utils/FormUtils.h"
#include <imgui_internal.h>

namespace Elerium::UI
{
	namespace
	{
		// a size given for the interface scale of 100 %
		float Px(float a_v) { return a_v * ImGui::GetFontSize() / 17.5f; }

		// Studio's windows keep the place the player gave them until the interface scale or the screen's
		// size changes: then they are laid out anew (a wider panel would hang over the screen's edge)
		ImGuiCond g_place = ImGuiCond_FirstUseEver;
		int       g_barRows = 1;  // the bar on top wraps when the screen is too narrow for it: the panels start lower
		float     PanelsTop() { return Px(64.0f) + static_cast<float>(g_barRows - 1) * ImGui::GetFrameHeightWithSpacing(); }
		void UpdatePlacement()
		{
			static float  s_font = 0.0f;
			static ImVec2 s_disp;
			const float   font = ImGui::GetFontSize();
			const ImVec2  disp = ImGui::GetIO().DisplaySize;
			const bool    changed = s_font > 0.0f && (std::abs(s_font - font) > 0.1f || s_disp.x != disp.x || s_disp.y != disp.y);
			static int    s_settle = 0;  // the bar needs a frame or two to know its new width
			if (changed) s_settle = 3;
			g_place = s_settle > 0 ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
			s_settle = std::max(0, s_settle - 1);
			s_font = font;
			s_disp = disp;
		}

		constexpr HUD::WidgetKind kKinds[] = {
			HUD::WidgetKind::HealthBar, HUD::WidgetKind::MagickaBar, HUD::WidgetKind::StaminaBar,
			HUD::WidgetKind::ShoutCooldown, HUD::WidgetKind::OxygenBar, HUD::WidgetKind::XpProgressBar,
			HUD::WidgetKind::TargetBar, HUD::WidgetKind::BossBar, HUD::WidgetKind::CompanionBars,
			HUD::WidgetKind::CompassStrip, HUD::WidgetKind::StealthIndicator,
			HUD::WidgetKind::EquipmentSummary, HUD::WidgetKind::EquipSlotWidget, HUD::WidgetKind::QuickSlotBar,
			HUD::WidgetKind::ActiveEffectsList, HUD::WidgetKind::PlayerInfoClock, HUD::WidgetKind::NotificationFeed, HUD::WidgetKind::EventBanner,
			HUD::WidgetKind::ActorValueBar, HUD::WidgetKind::SurvivalBar, HUD::WidgetKind::WeaponChargeBar,
			HUD::WidgetKind::CustomGlobalBar, HUD::WidgetKind::PerfStats, HUD::WidgetKind::ExternalPluginWidget
		};

		// a button that stays pressed while a_on
		bool Toggle(const char* a_label, bool a_on, const char* a_tip = nullptr)
		{
			if (a_on) Theme::PushActiveButtonStyle();
			const bool hit = ImGui::Button(a_label);
			if (a_on) Theme::PopActiveButtonStyle();
			if (a_tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", a_tip);
			return hit;
		}

		void Wrapped(const ImVec4& a_col, const char* a_text)
		{
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(a_col, "%s", a_text);
			ImGui::PopTextWrapPos();
		}
	}

	EditorWindow* EditorWindow::GetSingleton()
	{
		static EditorWindow instance;
		return &instance;
	}

	void EditorWindow::CancelKeyCaptures()
	{
		SettingsCenter::GetSingleton()->CancelKeyCapture();
		settingsOpen_ = false;  // Studio closes: opened again, it starts with the canvas
	}

	// Other mods' HUD elements on Studio's canvas: a dashed frame with "another mod's HUD", dragged
	// to move it, the wheel over it to scale it. Our own widgets come first under the mouse.
	void EditorWindow::RenderExternalFrames()
	{
		if (!Core::ConfigManager::GetSingleton()->Get().studioOtherHuds) {
			extDragKey_.clear();
			return;
		}
		auto*       engine = HUD::HudLayoutEngine::GetSingleton();
		auto*       sup = Game::VanillaHudSuppressor::GetSingleton();
		const auto  bounds = sup->ExternalBounds();
		if (bounds.empty()) return;
		const auto  flags = engine->GetVanillaFlags();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		auto*       fg = ImGui::GetForegroundDrawList();
		const ImVec2 m = ImGui::GetIO().MousePos;
		const bool  free = !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) && !ImGui::IsAnyItemActive() &&
		                   !HUD::HudCanvasRenderer::GetSingleton()->IsDraggingOwn() && !HUD::HudCanvasRenderer::GetSingleton()->IsOverOwnWidget(m);
		std::string hovered;
		for (const auto& [key, b] : bounds) {
			if (std::ranges::find(flags.hiddenExternal, key) != flags.hiddenExternal.end()) continue;
			const ImVec2 p0(b.x * disp.x, b.y * disp.y), p1(b.z * disp.x, b.w * disp.y);
			if (p1.x - p0.x < 4 || p1.y - p0.y < 4 || p1.x - p0.x > disp.x * 1.5f) continue;
			const bool hov = free && m.x >= p0.x && m.y >= p0.y && m.x <= p1.x && m.y <= p1.y;
			const bool drag = extDragKey_ == key;
			if (hov) hovered = key;
			const ImU32 col = drag || hov ? IM_COL32(255, 170, 60, 255) : IM_COL32(255, 170, 60, 130);
			// dashed
			auto dash = [&](ImVec2 a, ImVec2 c) {
				const float len = std::hypot(c.x - a.x, c.y - a.y);
				for (float t = 0; t < len; t += 10.0f) {
					const float t1 = std::min(len, t + 6.0f);
					fg->AddLine(ImVec2(a.x + (c.x - a.x) * t / len, a.y + (c.y - a.y) * t / len), ImVec2(a.x + (c.x - a.x) * t1 / len, a.y + (c.y - a.y) * t1 / len), col, 1.5f);
				}
			};
			dash(p0, ImVec2(p1.x, p0.y));
			dash(ImVec2(p1.x, p0.y), p1);
			dash(p1, ImVec2(p0.x, p1.y));
			dash(ImVec2(p0.x, p1.y), p0);
			const std::string tag = std::string(Tr("another mod's HUD: ", "чужой HUD: ")) + key;
			fg->AddRectFilled(ImVec2(p0.x, p0.y - ImGui::GetFontSize() - 4), ImVec2(p0.x + ImGui::CalcTextSize(tag.c_str()).x + 8, p0.y), IM_COL32(40, 24, 6, 200), 3.0f);
			fg->AddText(ImVec2(p0.x + 4, p0.y - ImGui::GetFontSize() - 2), col, tag.c_str());
		}
		auto edit = [&](const std::string& a_key, auto&& a_fn, bool a_undo) {
			engine->WithPresetWrite([&](HUD::HudPreset& p) {
				auto& list = p.vanillaHud.movedExternal;
				auto  it = std::ranges::find(list, a_key, &HUD::ExternalTransform::key);
				if (it == list.end()) {
					list.push_back({ a_key, 0.0f, 0.0f, 1.0f });
					it = list.end() - 1;
				}
				a_fn(*it);
			}, a_undo);
		};
		if (!hovered.empty()) {
			ImGui::SetTooltip("%s\n%s", (std::string(Tr("Another mod's HUD: ", "Чужой HUD: ")) + hovered).c_str(),
				Tr("Drag: move.  Wheel: scale.  Exact values, reset: Who draws what, on the left.", "Тащите: сдвинуть.  Колесо: масштаб.  Точные значения, сброс: «Кто что рисует», слева."));
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				extDragKey_ = hovered;
				view_ = View::Elements;
				extDragLast_ = m;
				edit(hovered, [](HUD::ExternalTransform&) {}, true);  // one undo step for the drag
			}
			const float wheel = ImGui::GetIO().MouseWheel;
			if (wheel != 0.0f) edit(hovered, [&](HUD::ExternalTransform& t) { t.scale = std::clamp(t.scale * (wheel > 0 ? 1.05f : 1.0f / 1.05f), 0.2f, 4.0f); }, true);
		}
		if (!extDragKey_.empty()) {
			if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				const ImVec2 d(m.x - extDragLast_.x, m.y - extDragLast_.y);
				if (d.x != 0.0f || d.y != 0.0f) {
					edit(extDragKey_, [&](HUD::ExternalTransform& t) {
						t.x = std::clamp(t.x + d.x / disp.x, -1.0f, 1.0f);
						t.y = std::clamp(t.y + d.y / disp.y, -1.0f, 1.0f);
					}, false);
					extDragLast_ = m;
				}
			} else {
				extDragKey_.clear();
			}
		}
	}

	void EditorWindow::Render()
	{
		const SkinScope chosen(false);
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto* canvas = HUD::HudCanvasRenderer::GetSingleton();
		RenderExternalFrames();
		UpdatePlacement();
		if (!ImGui::GetIO().WantTextInput && !HotkeyManager::GetSingleton()->IsCaptureActive()) {
			const float step = ImGui::GetIO().KeyShift ? 10.0f : 1.0f;
			if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) engine->NudgeSelectedWidget(-step, 0.0f);
			if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) engine->NudgeSelectedWidget(step, 0.0f);
			if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) engine->NudgeSelectedWidget(0.0f, -step);
			if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) engine->NudgeSelectedWidget(0.0f, step);
			// Delete: the selected widget goes (Ctrl+Z brings it back)
			if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) engine->DeleteSelectedWidget();
		}

		// a click on the canvas: its widget on the right; an empty place: the presets again
		if (const auto clicked = canvas->TakeClick()) {
			if (!clicked->empty()) {
				view_ = View::Widget;
				listFollow_ = true;
			} else if (view_ == View::Widget) {
				view_ = View::Presets;
			}
		}

		RenderBar();
		if (!Core::ConfigManager::GetSingleton()->Get().compactBar) {
			// out of the way while something is dragged under them
			const bool faded = canvas->IsDraggingOwn() || !extDragKey_.empty();
			if (faded) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.25f);
			if (!Core::ConfigManager::GetSingleton()->Get().simpleMode) RenderList();
			RenderPanel();
			if (faded) ImGui::PopStyleVar();
		}
		if (settingsOpen_) {
			const ImVec2 disp = ImGui::GetIO().DisplaySize;
			const ImVec2 size(std::min(Px(860.0f), disp.x * 0.9f), std::min(Px(640.0f), disp.y * 0.85f));
			SettingsCenter::GetSingleton()->RenderWindow(settingsOpen_, ImVec2((disp.x - size.x) * 0.5f, (disp.y - size.y) * 0.5f), size);
		}
		suppressCanvasDrag_ = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByPopup) ||
		                      ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) ||
		                      ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive();
	}

	// ------------------------------------------------------------------ the bar on top
	void EditorWindow::RenderBar()
	{
		auto*        session = Core::SessionManager::GetSingleton();
		auto*        engine = HUD::HudLayoutEngine::GetSingleton();
		auto*        cm = Core::ConfigManager::GetSingleton();
		const auto   cfg = cm->Get();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, 8.0f), g_place, ImVec2(0.5f, 0.0f));
		if (ImGui::Begin("###EleriumStudioBar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar)) {
			// what does not fit in the screen's width goes to the next row (a large interface scale)
			const auto&  st = ImGui::GetStyle();
			const float  rowEnd = ImGui::GetCursorScreenPos().x + disp.x - 16.0f - st.WindowPadding.x * 2.0f;
			int          rows = 1;
			auto next = [&](float a_w) {
				if (ImGui::GetCurrentWindow()->DC.CursorPosPrevLine.x + st.ItemSpacing.x + a_w <= rowEnd) ImGui::SameLine();
				else ++rows;
			};
			auto nextButton = [&](const char* a_label, float a_more = 0.0f) {
				next(ImGui::CalcTextSize(a_label, nullptr, true).x + st.FramePadding.x * 2.0f + a_more);
			};
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(Theme::kAccent, "Elerium UI");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("Elerium UI Studio v%s", ELERIUM_VERSION_STRING);
			nextButton(cfg.hudEnabled ? Tr("HUD: on", "HUD: вкл") : Tr("HUD: off", "HUD: выкл"));
			if (Toggle(cfg.hudEnabled ? Tr("HUD: on###hud", "HUD: вкл###hud") : Tr("HUD: off###hud", "HUD: выкл###hud"), cfg.hudEnabled,
					Tr("Elerium's HUD in the game. Off: the game's own HUD.", "HUD Elerium в игре. Выкл: родной HUD игры."))) {
				session->ToggleHudMaster();
			}
			const bool prev = engine->IsPreviewMode();
			nextButton(Tr("Preview", "Предпросмотр"), prev ? ImGui::GetFrameHeight() + 2.0f : 0.0f);
			if (Toggle(Tr("Preview", "Предпросмотр"), prev, Tr("Made-up health, a target, a shout... so that every widget has something to show.", "Условные здоровье, цель, крик..., чтобы каждому виджету было что показать."))) {
				engine->SetPreviewMode(!prev);
			}
			if (prev) {
				ImGui::SameLine(0.0f, 2.0f);
				if (ImGui::ArrowButton("##prvals", ImGuiDir_Down)) ImGui::OpenPopup("##prvalues");
				if (ImGui::BeginPopup("##prvalues")) {
					auto ps = engine->GetPreviewState();
					bool changed = false;
					ImGui::PushItemWidth(Px(180.0f));
					changed |= ImGui::SliderFloat(Tr("Health %##prv", "Здоровье %##prv"), &ps.hpPct, 0.0f, 1.0f, "%.2f");
					changed |= ImGui::SliderFloat(Tr("Magicka %##prv", "Магия %##prv"), &ps.mpPct, 0.0f, 1.0f, "%.2f");
					changed |= ImGui::SliderFloat(Tr("Stamina %##prv", "Запас сил %##prv"), &ps.spPct, 0.0f, 1.0f, "%.2f");
					changed |= ImGui::SliderFloat(Tr("Target %##prv", "Цель %##prv"), &ps.targetPct, 0.0f, 1.0f, "%.2f");
					changed |= ImGui::SliderFloat(Tr("Shout, s##prv", "Крик, с##prv"), &ps.shoutSec, 0.0f, 30.0f, "%.1fs");
					changed |= ImGui::SliderFloat(Tr("Sneak %##prv", "Скрытность %##prv"), &ps.sneakLevel, 0.0f, 100.0f, "%.0f%%");
					ImGui::PopItemWidth();
					changed |= ImGui::Checkbox(Tr("Boss target##prv", "Цель - босс##prv"), &ps.targetBoss);
					ImGui::SameLine();
					changed |= ImGui::Checkbox(Tr("Hostile##prv", "Враждебная##prv"), &ps.targetHostile);
					if (changed) engine->SetPreviewState(ps);
					ImGui::EndPopup();
				}
			}
			nextButton(Tr("Undo", "Отмена"));
			ImGui::BeginDisabled(!engine->CanUndo());
			if (ImGui::Button(Tr("Undo", "Отмена"))) engine->Undo();
			ImGui::EndDisabled();
			nextButton(Tr("Redo", "Повтор"));
			ImGui::BeginDisabled(!engine->CanRedo());
			if (ImGui::Button(Tr("Redo", "Повтор"))) engine->Redo();
			ImGui::EndDisabled();
			if (!cfg.simpleMode) {
				nextButton(Tr("+ Widget", "+ Виджет"));
				if (ImGui::Button(Tr("+ Widget", "+ Виджет"))) ImGui::OpenPopup("##addwidget");
				if (ImGui::BeginPopup("##addwidget")) {
					for (const auto kind : kKinds) {
						if (ImGui::MenuItem(HUD::WidgetKindTitle(kind))) {
							engine->AddWidget(kind);
							view_ = View::Widget;
							listFollow_ = true;
						}
					}
					ImGui::EndPopup();
				}
			}
			next(Px(210.0f));
			{
				// the preset in use, and another one in a click
				const auto pub = engine->GetPublished();
				const std::string name = pub ? pub->preset.name : std::string();
				ImGui::SetNextItemWidth(Px(210.0f));
				if (ImGui::BeginCombo("##barpreset", name.c_str(), ImGuiComboFlags_HeightLarge)) {
					for (const auto& n : engine->ListPresets()) {
						if (ImGui::Selectable(n.c_str(), FormUtils::IEquals(n, name)) && !FormUtils::IEquals(n, name)) engine->LoadPreset(n, presetFeedback_);
					}
					ImGui::EndCombo();
				}
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", Tr("The HUD preset", "Пресет HUD"));
			}
			if (!cfg.simpleMode) {
				nextButton(Tr("Canvas", "Холст"));
				if (ImGui::Button(Tr("Canvas", "Холст"))) ImGui::OpenPopup("##canvasopts");
				if (ImGui::BeginPopup("##canvasopts")) {
					bool snap = cfg.snapToGrid, guides = cfg.showGuides, other = cfg.studioOtherHuds, paused = session->IsGamePaused();
					if (ImGui::Checkbox(Tr("Snap to the grid", "Привязка к сетке"), &snap)) cm->Update([snap](Core::PluginConfig& c) { c.snapToGrid = snap; });
					if (ImGui::Checkbox(Tr("Alignment guides", "Линии выравнивания"), &guides)) cm->Update([guides](Core::PluginConfig& c) { c.showGuides = guides; });
					if (ImGui::Checkbox(Tr("Other mods' HUDs on the canvas", "HUD других модов на холсте"), &other)) cm->Update([other](Core::PluginConfig& c) { c.studioOtherHuds = other; });
					if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Show other mods' HUD elements (SkyUI widgets, HUD menus) on the canvas to move and scale them.",
						"Показать на холсте элементы HUD других модов (виджеты SkyUI, HUD-меню), чтобы двигать и масштабировать их."));
					if (ImGui::Checkbox(Tr("The game is paused", "Игра на паузе"), &paused)) session->SetGamePaused(paused);
					ImGui::EndPopup();
				}
			}
			// the HUD's size in the game: Studio lays it out at 100 %, where the places are kept
			if (const float size = cm->GetHudScaleFast(); std::abs(size - 1.0f) > 0.004f) {
				auto*             canvas = HUD::HudCanvasRenderer::GetSingleton();
				const std::string label = std::format("HUD {:.0f} %", size * 100.0f);
				nextButton(label.c_str());
				if (Toggle(label.c_str(), canvas->AtGameSize(), Tr("Show the HUD at its size in the game. Widgets are moved at 100 %: press again.", "Показать HUD в размере, как в игре. Виджеты двигаются при 100 %: нажмите ещё раз."))) canvas->ViewAtGameSize(!canvas->AtGameSize());
			}
			nextButton(Tr("Settings", "Настройки"));
			if (Toggle(Tr("Settings", "Настройки"), settingsOpen_, Tr("Everything besides the HUD: language, inventory, menus, keys...", "Всё, кроме HUD: язык, инвентарь, меню, клавиши..."))) {
				settingsOpen_ = !settingsOpen_;
				if (settingsOpen_ && cfg.simpleMode) SettingsCenter::GetSingleton()->OpenFirstPage();
			}
			nextButton(Tr("Simple mode", "Простой режим"));
			if (Toggle(Tr("Simple mode", "Простой режим"), cfg.simpleMode, Tr("Only the main choices, here and in the settings. Nothing you have set is lost.", "Только главное, здесь и в настройках. Ваши настройки не теряются."))) {
				SettingsCenter::GetSingleton()->SetSimple(!cfg.simpleMode);
			}
			nextButton(Tr("Panels", "Панели"));
			if (Toggle(Tr("Panels", "Панели"), !cfg.compactBar, Tr("Hide or show the panels on the left and right.", "Спрятать или показать панели слева и справа."))) {
				cm->Update([on = !cfg.compactBar](Core::PluginConfig& c) { c.compactBar = on; });
			}
			nextButton(Tr("Close", "Закрыть"));
			if (ImGui::Button(Tr("Close", "Закрыть"))) session->CloseEditor();

			g_barRows = rows;
			// never over the screen's edge (it grows and shrinks with its text)
			const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
			const ImVec2 in(std::clamp(wp.x, 0.0f, std::max(0.0f, disp.x - ws.x)), std::clamp(wp.y, 0.0f, std::max(0.0f, disp.y - ws.y)));
			if ((in.x != wp.x || in.y != wp.y) && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) ImGui::SetWindowPos(in);

			if (const auto toast = session->GetStatusToast(); !toast.empty()) ImGui::TextColored(Theme::kGood, "%s", toast.c_str());

			// a right click on a widget of the canvas: its menu
			const bool overWindow = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow);
			if (!overWindow && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
				if (const auto id = HUD::HudCanvasRenderer::GetSingleton()->WidgetAt(ImGui::GetIO().MousePos); !id.empty()) {
					engine->SetSelectedWidgetId(id);
					view_ = View::Widget;
					listFollow_ = true;
					ImGui::OpenPopup("##canvasmenu");
				}
			}
			if (ImGui::BeginPopup("##canvasmenu")) {
				const auto p = engine->GetPresetCopy();
				const auto it = std::ranges::find(p.widgets, engine->GetSelectedWidgetId(), &HUD::HudWidgetConfig::id);
				if (it != p.widgets.end()) RenderWidgetMenu(*it);
				else ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		}
		ImGui::End();
	}

	// ------------------------------------------------------------------ the list on the left
	void EditorWindow::RenderList()
	{
		auto*        engine = HUD::HudLayoutEngine::GetSingleton();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float  top = PanelsTop();
		ImGui::SetNextWindowPos(ImVec2(10.0f, top), g_place);
		ImGui::SetNextWindowSize(ImVec2(Px(250.0f), std::min(Px(640.0f), disp.y - top - Px(40.0f))), g_place);
		ImGui::SetNextWindowSizeConstraints(ImVec2(Px(190.0f), Px(240.0f)), ImVec2(disp.x * 0.5f, disp.y));
		if (ImGui::Begin(Tr("On the screen###EleriumStudioList", "На экране###EleriumStudioList"), nullptr, ImGuiWindowFlags_NoCollapse)) {
			auto section = [&](View a_v, const char* a_label) {
				if (ImGui::Selectable(a_label, view_ == a_v, 0, ImVec2(0.0f, Px(24.0f)))) view_ = a_v;
			};
			section(View::Presets, Tr("Presets and looks", "Пресеты и вид"));
			section(View::Elements, Tr("Who draws what", "Кто что рисует"));
			section(View::World, Tr("Bars over heads, damage", "Шкалы над головами, урон"));
			ImGui::SeparatorText(Tr("Widgets", "Виджеты"));
			const auto  preset = engine->GetPresetCopy();
			const auto  sel = engine->GetSelectedWidgetId();
			ImGui::BeginChild("##widgets", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
			for (const auto& w : preset.widgets) {
				ImGui::PushID(w.id.c_str());
				bool en = w.enabled;
				if (ImGui::Checkbox("##en", &en)) {
					engine->WithPresetWrite([id = w.id, en](HUD::HudPreset& p) {
						for (auto& i : p.widgets) {
							if (i.id == id) i.enabled = en;
						}
					});
				}
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", Tr("Shown / hidden", "Показан / скрыт"));
				ImGui::SameLine();
				const bool on = view_ == View::Widget && w.id == sel;
				if (!w.enabled) ImGui::PushStyleColor(ImGuiCol_Text, Theme::kMuted);
				if (ImGui::Selectable(std::format("{}{}###sel", HUD::WidgetLabel(w.label), w.locked ? Tr("  (locked)", "  (закреплён)") : "").c_str(), on)) {
					engine->SetSelectedWidgetId(w.id);
					view_ = View::Widget;
				}
				if (!w.enabled) ImGui::PopStyleColor();
				if (on && listFollow_) {
					listFollow_ = false;
					if (!ImGui::IsItemVisible()) ImGui::SetScrollHereY(0.5f);
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
					engine->SetSelectedWidgetId(w.id);
					view_ = View::Widget;
					ImGui::OpenPopup("##listmenu");
				}
				if (ImGui::BeginPopup("##listmenu")) {
					RenderWidgetMenu(w);
					ImGui::EndPopup();
				}
				ImGui::PopID();
			}
			if (preset.widgets.empty()) Wrapped(Theme::kMuted, Tr("No widgets: add one with \"+ Widget\" on the bar.", "Виджетов нет: добавьте кнопкой «+ Виджет» на панели сверху."));
			ImGui::EndChild();
		}
		ImGui::End();
	}

	// ------------------------------------------------------------------ the panel on the right
	void EditorWindow::RenderPanel()
	{
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float  top = PanelsTop();
		const float  w = Px(400.0f);
		ImGui::SetNextWindowPos(ImVec2(disp.x - w - 10.0f, top), g_place);
		ImGui::SetNextWindowSize(ImVec2(w, std::min(Px(760.0f), disp.y - top - Px(40.0f))), g_place);
		ImGui::SetNextWindowSizeConstraints(ImVec2(Px(330.0f), Px(260.0f)), ImVec2(disp.x * 0.7f, disp.y));
		const bool simple = Core::ConfigManager::GetSingleton()->Get().simpleMode;
		if (simple && view_ != View::Widget) {
			if (ImGui::Begin(Tr("Main###EleriumStudioPanel", "Главное###EleriumStudioPanel"), nullptr, ImGuiWindowFlags_NoCollapse)) {
				Wrapped(Theme::kMuted, Tr("Drag anything on the screen to move it, its handles to resize it. A click on it: its own settings.",
					"Тащите всё, что видно на экране, чтобы сдвинуть, за ручки - чтобы изменить размер. Щелчок - настройки этого элемента."));
				SettingsCenter::GetSingleton()->DrawSimple(true);
			}
			ImGui::End();
			return;
		}
		const char* title = view_ == View::Widget ? Tr("Widget###EleriumStudioPanel", "Виджет###EleriumStudioPanel")
		                    : view_ == View::Elements ? Tr("Who draws what###EleriumStudioPanel", "Кто что рисует###EleriumStudioPanel")
		                    : view_ == View::World ? Tr("Bars over heads, damage###EleriumStudioPanel", "Шкалы над головами, урон###EleriumStudioPanel")
		                                           : Tr("Presets and looks###EleriumStudioPanel", "Пресеты и вид###EleriumStudioPanel");
		if (ImGui::Begin(title, nullptr, ImGuiWindowFlags_NoCollapse)) {
			ImGui::PushID(static_cast<int>(view_));
			switch (view_) {
			case View::Widget:
				if (simple && ImGui::Button(Tr("< Main", "< Главное"))) view_ = View::Presets;
				RenderInspector();
				break;
			case View::Elements: RenderElements(); break;
			case View::World:
				ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.42f);  // the names beside the sliders are long
				EditorPanels::RenderWorldHudTab();
				ImGui::PopItemWidth();
				break;
			default: EditorPanels::RenderSkinsAndPresetsTab(newPresetName_, newSkinName_, presetFeedback_); break;
			}
			ImGui::PopID();
		}
		ImGui::End();
	}

	// ------------------------------------------------------------------ who draws what
	void EditorWindow::RenderElements()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		if (!Core::ConfigManager::GetSingleton()->Get().hudEnabled) {
			Wrapped(Theme::kAmber, Tr("Elerium's HUD is off: the game draws everything itself, whatever is chosen here.", "HUD Elerium выключен: игра рисует всё сама, что бы здесь ни было выбрано."));
			if (ImGui::Button(Tr("Turn Elerium's HUD on", "Включить HUD Elerium"))) Core::SessionManager::GetSingleton()->ToggleHudMaster();
			ImGui::Spacing();
		}
		Wrapped(Theme::kMuted, Tr("Each thing on the screen is drawn by Elerium, by the game, or not at all. No file of the game is changed; the choice is kept in the HUD preset.",
			"Каждую вещь на экране рисует Elerium, игра или никто. Файлы игры не меняются; выбор хранится в пресете HUD."));
		if (ImGui::Button(Tr("All from Elerium", "Всё от Elerium"))) SetAllScreenStates(ScreenState::Elerium);
		ImGui::SameLine();
		if (ImGui::Button(Tr("All from the game", "Всё от игры"))) SetAllScreenStates(ScreenState::Game);

		const auto preset = engine->GetPresetCopy();
		bool       both = false;
		if (ImGui::BeginTable("##elements", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
			ImGui::TableSetupColumn("##name", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn("##state", ImGuiTableColumnFlags_WidthFixed);
			int row = 0;
			for (const auto& e : ScreenElements()) {
				ImGui::PushID(row++);
				const auto s = GetScreenState(preset, e);
				both |= s == ScreenState::Both;
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				ImGui::AlignTextToFramePadding();
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextColored(s == ScreenState::Both ? Theme::kAmber : Theme::kText, "%s", e.name());
				ImGui::PopTextWrapPos();
				ImGui::TableSetColumnIndex(1);
				if (e.kind) {
					if (Toggle(Tr("Elerium##s", "Elerium##s"), s == ScreenState::Elerium || s == ScreenState::Both)) SetScreenState(e, ScreenState::Elerium);
					ImGui::SameLine(0.0f, 2.0f);
					if (Toggle(Tr("Game##s", "Игра##s"), s == ScreenState::Game || s == ScreenState::Both)) SetScreenState(e, ScreenState::Game);
				} else if (Toggle(Tr("Shown##s", "Виден##s"), s == ScreenState::Game)) {
					SetScreenState(e, ScreenState::Game);
				}
				ImGui::SameLine(0.0f, 2.0f);
				if (Toggle(Tr("Hidden##s", "Скрыт##s"), s == ScreenState::Hidden)) SetScreenState(e, ScreenState::Hidden);
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (both) Wrapped(Theme::kAmber, Tr("Orange: drawn twice, by Elerium and by the game. Choose one of them.", "Оранжевые рисуются дважды: и Elerium, и игрой. Выберите что-то одно."));

		ImGui::Spacing();
		ImGui::SeparatorText(Tr("Other mods' HUD elements", "Элементы HUD других модов"));
		RenderOtherHuds();
	}

	void EditorWindow::RenderOtherHuds()
	{
		auto*      engine = HUD::HudLayoutEngine::GetSingleton();
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		auto       flags = engine->GetVanillaFlags();
		bool       changed = false;
		ImGui::TextWrapped("%s", Tr("SkyUI widgets (iEquip, Frostfall, A Matter of Time...) and HUD menus of other mods (TrueHUD, detection meters...). Load a game, then Find.",
			"Виджеты SkyUI (iEquip, Frostfall, A Matter of Time...) и HUD-меню других модов (TrueHUD, индикаторы обнаружения...). Загрузите игру и нажмите «Найти»."));
		auto* sup = Game::VanillaHudSuppressor::GetSingleton();
		if (ImGui::Button(Tr("Find", "Найти"))) sup->RequestScan();
		ImGui::SameLine();
		{
			bool other = cfg.studioOtherHuds;
			if (ImGui::Checkbox(Tr("Show them on the canvas to move / scale", "Показывать их на холсте для сдвига / масштаба"), &other)) {
				Core::ConfigManager::GetSingleton()->Update([other](Core::PluginConfig& c) { c.studioOtherHuds = other; });
			}
		}
		const auto found = sup->ListExternal(flags);
		if (found.empty()) ImGui::TextDisabled("%s", Tr("(nothing found yet)", "(пока ничего не найдено)"));
		if (!found.empty()) {
			// one box for all of them: ticked - all hidden, a dash - some are
			const auto isHidden = [&](const auto& e) { return std::ranges::find(flags.hiddenExternal, e.key) != flags.hiddenExternal.end(); };
			const auto hiddenN = static_cast<std::size_t>(std::ranges::count_if(found, isHidden));
			bool       all = hiddenN > 0 && std::ranges::all_of(found, [&](const auto& e) { return e.working || isHidden(e); });
			ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, hiddenN > 0 && !all);
			const bool toggled = ImGui::Checkbox(Tr("Hide all of them##extall", "Скрыть все сразу##extall"), &all);
			ImGui::PopItemFlag();
			if (toggled) {
				sup->HideAllExternal(flags, all);
				changed = true;
			}
			ImGui::SameLine();
			ImGui::TextDisabled("%zu / %zu", hiddenN, found.size());
			ImGui::Separator();
		}
		// rows whose X / Y are unfolded; frames: what Studio has a frame for on the canvas now
		static std::unordered_set<std::string> s_extExact;
		const bool showFrames = cfg.studioOtherHuds;
		const auto frames = sup->ExternalBounds();
		for (std::size_t row = 0; row < found.size(); ++row) {
			const auto& k = found[row].key;
			ImGui::PushID(static_cast<int>(row));  // one id per row, whatever the keys look like
			bool hide = std::ranges::find(flags.hiddenExternal, k) != flags.hiddenExternal.end();
			const std::string& label = found[row].label;
			if (ImGui::Checkbox((std::string(Tr("Hide ", "Скрыть ")) + label + "##ext" + k).c_str(), &hide)) {
				if (hide) flags.hiddenExternal.push_back(k);
				else std::erase(flags.hiddenExternal, k);
				changed = true;
			}
			if (found[row].working) {
				ImGui::SameLine();
				ImGui::TextColored(hide ? Theme::kWarn : Theme::kMuted, "(!)");
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("A menu or a prompt one works with: hidden, it can't be used. \"Hide all of them\" leaves it alone.", "Рабочее меню или подсказка: скрытым пользоваться нельзя. «Скрыть все сразу» его не трогает."));
			}
			// where it is: moved / scaled over the mod's own place. Moving is done on the canvas (drag its
			// frame); here only the scale, a reset, and X / Y for what has no frame there to drag
			auto it = std::ranges::find(flags.movedExternal, k, &HUD::ExternalTransform::key);
			HUD::ExternalTransform t = it != flags.movedExternal.end() ? *it : HUD::ExternalTransform{ k, 0.0f, 0.0f, 1.0f };
			const bool moved = it != flags.movedExternal.end();
			const bool hasFrame = showFrames && frames.contains(k);
			ImGui::PushID(k.c_str());
			bool tc = false;
			ImGui::SameLine();
			ImGui::SetNextItemWidth(Px(80));
			tc |= ImGui::SliderFloat("##es", &t.scale, 0.3f, 2.5f, "x%.2f");
			if (moved) {
				ImGui::SameLine();
				if (ImGui::SmallButton(Tr("Reset##er", "Сброс##er"))) {
					std::erase_if(flags.movedExternal, [&](const HUD::ExternalTransform& e) { return e.key == k; });
					changed = true;
					tc = false;
				}
			}
			const bool offset = moved && (t.x != 0.0f || t.y != 0.0f);
			bool       open = s_extExact.contains(k);
			if (!hasFrame || offset) {
				ImGui::SameLine();
				if (ImGui::ArrowButton("##ep", open ? ImGuiDir_Down : ImGuiDir_Right)) {
					open = !open;
					if (open) s_extExact.insert(k);
					else s_extExact.erase(k);
				}
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", Tr("Exact position (for what has no frame on the canvas now)", "Точная позиция (для того, у чего сейчас нет рамки на холсте)"));
				}
			} else {
				open = false;
			}
			if (open) {
				ImGui::Indent(24.0f);
				ImGui::SetNextItemWidth(Px(100));
				tc |= ImGui::SliderFloat("X##ex", &t.x, -0.5f, 0.5f, "%.3f");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(Px(100));
				tc |= ImGui::SliderFloat("Y##ey", &t.y, -0.5f, 0.5f, "%.3f");
				ImGui::Unindent(24.0f);
			}
			if (tc && std::ranges::find(flags.movedExternal, k, &HUD::ExternalTransform::key) == flags.movedExternal.end()) {
				flags.movedExternal.push_back(t);
				changed = true;
			} else if (tc) {
				*std::ranges::find(flags.movedExternal, k, &HUD::ExternalTransform::key) = t;
				changed = true;
			}
			ImGui::PopID();
			ImGui::PopID();
		}
		ImGui::TextDisabled("%s", Tr("Their frames show on the canvas (orange, dashed): drag to move, wheel to scale. Mods that draw with ImGui / Direct3D themselves (Wheeler...) can't be hidden or moved from here.",
			"Их рамки видны на холсте (оранжевые, пунктир): тащите — сдвиг, колесо — масштаб. Моды, которые рисуют сами через ImGui / Direct3D (Wheeler...), отсюда не скрыть и не сдвинуть."));
		if (changed) {
			engine->WithPresetWrite([&flags](HUD::HudPreset& p) {
				p.vanillaHud.hiddenExternal = flags.hiddenExternal;
				p.vanillaHud.movedExternal = flags.movedExternal;
			}, undoArmed_);
			undoArmed_ = false;
		}
		if (!ImGui::IsAnyItemActive()) undoArmed_ = true;
	}
}
