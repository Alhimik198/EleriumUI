#include "UI/InventoryWindow.h"
#include "InventoryWindowShared.h"
#include "HUD/IconPrewarm.h"
#include "UI/SettingsItems.h"

namespace Elerium::UI
{
	namespace SI = SettingsItems;

	// The inventory's settings: a window of its own beside the panel (not a popup over it), so what
	// changes shows at once in the open inventory. Groups fold like an accordion.
	// The settings window: the inventory page of the settings, beside the panel.
	void InventoryWindow::RenderSettingsPopup()
	{
		// called by the bag's popups and by the top menu: once a frame
		if (settingsFrame_ == ImGui::GetFrameCount()) return;
		settingsFrame_ = ImGui::GetFrameCount();
		if (openSettings_) {
			settingsPanel_ = !settingsPanel_;
			openSettings_ = false;
			if (settingsPanel_) SettingsCenter::GetSingleton()->SetPage(pendingPage_ >= 0 ? static_cast<SettingsPage>(pendingPage_) : SettingsPage::Inventory);
			pendingPage_ = -1;
		}
		if (!settingsPanel_) return;
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float  u = ImGui::GetFontSize() / 17.5f;  // the interface scale
		const float  sw = std::min({ 820.0f * u, std::max(600.0f * u, disp.x * 0.40f), disp.x - 16.0f });
		const bool   left = panelPos_.x > disp.x - (panelPos_.x + panelSize_.x);
		const float  sx = left ? std::max(8.0f, panelPos_.x - sw - 12.0f) : std::min(disp.x - sw - 8.0f, panelPos_.x + panelSize_.x + 12.0f);
		SettingsCenter::GetSingleton()->RenderWindow(settingsPanel_, ImVec2(sx, panelPos_.y), ImVec2(sw, std::max(420.0f, panelSize_.y)));
	}

	int InventoryWindow::GridWheel(float& a_v, float a_step, float a_lo, float a_hi, bool a_pct)
	{
		const int frame = ImGui::GetFrameCount();
		if (gridWheelFrame_ == frame || layoutEdit_ || editMode_ || !ImGui::GetIO().KeyCtrl) return 0;
		if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return 0;
		gridWheelFrame_ = frame;  // one grid a frame: the innermost asks first
		const float w = OverlayRenderer::GetSingleton()->CtrlWheel();
		const bool  reset = ImGui::IsMouseClicked(ImGuiMouseButton_Middle);
		int         result = 0;
		if (reset) {
			result = 2;
		} else if (w != 0.0f) {
			const float nv = std::clamp(std::round(a_v / a_step) * a_step + (w > 0.0f ? a_step : -a_step), a_lo, std::max(a_lo, a_hi));
			result = std::abs(nv - a_v) > 0.001f ? 1 : 0;
			a_v = nv;
		}
		// the badge: after the wheel / the reset; Ctrl only held (not clicking to pick items): after a moment, as a hint
		const double now = ImGui::GetTime();
		const bool   acted = reset || w != 0.0f;
		if (!acted && (ctrlClicked_ || ctrlDownAt_ < 0.0 || now - ctrlDownAt_ < 0.6)) return result;
		const std::string val = reset ? std::string(Tr("default", "по умолчанию")) : a_pct ? std::format("{:.0f}%", a_v * 100.0f) : std::format("{:.0f}", a_v);
		const char*       edge = reset ? "" : a_v >= a_hi - 0.001f ? Tr(" - the largest that fits", " - крупнее не влезает") : a_v <= a_lo + 0.001f ? Tr(" - the smallest", " - мельче нельзя") : "";
		cellBadge_ = std::format("{} {}{}", Tr("Cells", "Ячейки"), val, edge);
		const auto* lay = InventoryLayouts::GetSingleton()->Active();
		cellBadgeSub_ = std::format("{}\n{}",
			lay ? std::format("{} \"{}\"", Tr("Saved in the layout", "Сохраняется в макет"), lay->name) : std::string(Tr("Saved in the inventory settings", "Сохраняется в настройки инвентаря")),
			Tr("Ctrl + wheel: bigger / smaller    Ctrl + middle button: default", "Ctrl + колесо: крупнее / мельче    Ctrl + средняя кнопка: по умолчанию"));
		cellBadgeUntil_ = std::max(cellBadgeUntil_, now + (acted ? 1.6 : 0.05));
		return result;
	}

	void InventoryWindow::DrawCellBadge()
	{
		// Ctrl held: since when, and whether it clicked meanwhile (Ctrl + click picks items: no hint then)
		const auto& io = ImGui::GetIO();
		if (!io.KeyCtrl) {
			ctrlDownAt_ = -1.0;
			ctrlClicked_ = false;
		} else {
			if (ctrlDownAt_ < 0.0) ctrlDownAt_ = ImGui::GetTime();
			if (ImGui::IsAnyMouseDown()) ctrlClicked_ = true;
		}
		if (cellBadge_.empty() || ImGui::GetTime() > cellBadgeUntil_) return;
		auto*        dl = ImGui::GetForegroundDrawList();
		const ImVec2 m = io.MousePos;
		const float  fs = ImGui::GetFontSize();
		const ImVec2 t1 = ImGui::CalcTextSize(cellBadge_.c_str());
		ImFont*      f = ImGui::GetFont();
		const ImVec2 t2 = f->CalcTextSizeA(fs * 0.85f, FLT_MAX, 0.0f, cellBadgeSub_.c_str());
		const ImVec2 sz(std::max(t1.x, t2.x) + 16.0f, t1.y + t2.y + 14.0f);
		const ImVec2 disp = io.DisplaySize;
		ImVec2       p0(m.x + 18.0f, m.y + 18.0f);
		if (p0.x + sz.x > disp.x - 4.0f) p0.x = m.x - 12.0f - sz.x;  // kept on the screen
		if (p0.y + sz.y > disp.y - 4.0f) p0.y = m.y - 12.0f - sz.y;
		const ImVec2 p1(p0.x + sz.x, p0.y + sz.y);
		dl->AddRectFilled(p0, p1, SkinCol(MS().panelBg, 0.95f), 4.0f);
		dl->AddRect(p0, p1, Col(kFrame, 0.9f), 4.0f);
		dl->AddText(ImVec2(p0.x + 8.0f, p0.y + 5.0f), Col(kGoldText), cellBadge_.c_str());
		dl->AddText(f, fs * 0.85f, ImVec2(p0.x + 8.0f, p0.y + 9.0f + t1.y), Col(Theme::kMuted), cellBadgeSub_.c_str());
	}

	void InventoryWindow::FlushCellSizes()
	{
		cellSaveAt_ = 0.0;
		auto* lays = InventoryLayouts::GetSingleton();
		if (layCellDirty_) {
			layCellDirty_ = false;
			if (const auto* l = lays->Active()) lays->Write(*l);
		}
		const float cell = std::round(cellSize_);
		Core::ConfigManager::GetSingleton()->Update([cell](Core::PluginConfig& c) { c.inventoryCellSize = cell; });
		lays->FlushGrids();
	}

	// The gear in the top-left corner of the screen, whatever the layout draws: settings, layout, skin,
	// cells. A layout that hides the bag (and with it the bag's gear) still leaves a way out.
	void InventoryWindow::RenderTopMenu()
	{
		const float sz = std::round(ImGui::GetFontSize() + 14.0f);
		ImGui::SetNextWindowPos(ImVec2(6.0f, 6.0f), ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(sz, sz), ImGuiCond_Always);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		                                    ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBackground;
		if (ImGui::Begin("##eleriumtopmenu", nullptr, kFlags)) {
			ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());  // over a block that reaches the corner
			auto*        dl = ImGui::GetWindowDrawList();
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			ImGui::InvisibleButton("##topbtn", ImVec2(sz, sz));
			const bool   open = ImGui::IsPopupOpen("##invtop");
			const bool   hov = ImGui::IsItemHovered() || open;
			if (ImGui::IsItemClicked()) ImGui::OpenPopup("##invtop");
			if (ImGui::IsItemHovered() && !open) ImGui::SetTooltip("%s", Tr("Elerium menu", "Меню Elerium"));
			const ImVec2 p1(p0.x + sz, p0.y + sz);
			// bright for a moment when the window opens (so it is found), then faint until the pointer is on it
			const double now = ImGui::GetTime();
			if (gearShownAt_ < 0.0) gearShownAt_ = now;
			const float  since = static_cast<float>(now - gearShownAt_);
			const float  intro = since < 1.5f ? 1.0f : std::max(0.0f, 1.0f - (since - 1.5f) / 1.5f);
			const float  lit = hov ? 1.0f : intro;
			if (lit > 0.0f) {
				dl->AddRectFilled(p0, p1, SkinCol(MS().panelBg, 0.9f * lit), 5.0f);
				dl->AddRect(p0, p1, Col(kFrame, 0.8f * lit), 5.0f);
			}
			const char*  g = "⚙";
			const ImVec2 ts = ImGui::CalcTextSize(g);
			dl->AddText(ImVec2(p0.x + (sz - ts.x) * 0.5f, p0.y + (sz - ts.y) * 0.5f), Col(lit > 0.5f ? kGoldText : Theme::kMuted, 0.45f + 0.55f * lit), g);

			ImGui::SetNextWindowPos(ImVec2(p0.x, p1.y + 2.0f));
			if (ImGui::BeginPopup("##invtop")) {
				const auto cfg = Core::ConfigManager::GetSingleton()->Get();
				auto       tip = [](const char* a_t) {
					if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", a_t);
				};
				// --- what the window is: the layout and the skin, the current one in the item itself ---
				ImGui::SeparatorText(Tr("Window", "Окно"));
				auto*             lays = InventoryLayouts::GetSingleton();
				const bool        missing = !cfg.inventoryLayout.empty() && !lays->Active();
				const std::string layLbl = std::format("{}: {}###toplay", Tr("Layout", "Макет"),
					cfg.inventoryLayout.empty() ? Tr("Automatic", "Автоматический") : cfg.inventoryLayout.c_str());
				const bool layOpen = ImGui::BeginMenu(layLbl.c_str());
				if (layOpen) {
					auto pick = [&](const std::string& a_name) {
						Core::ConfigManager::GetSingleton()->Update([a_name](Core::PluginConfig& c) { c.inventoryLayout = a_name; });
						Core::ConfigManager::GetSingleton()->FlushIfDirty();
						lays->Invalidate();
					};
					if (missing) {
						ImGui::TextColored(Theme::kBad, "%s", Tr("Not found - the automatic window is used.", "Не найден - используется автоматическое окно."));
						ImGui::Separator();
					}
					if (ImGui::MenuItem(Tr("Automatic", "Автоматический"), nullptr, cfg.inventoryLayout.empty())) pick({});
					for (const auto& n : lays->List()) {
						if (ImGui::MenuItem(n.c_str(), nullptr, n == cfg.inventoryLayout)) pick(n);
					}
					ImGui::EndMenu();
				}
				if (!layOpen) tip(Tr("Where the character, the bag and the panels stand.", "Как расставлены персонаж, сумка и панели."));
				const std::string skinLbl = std::format("{}: {}###topskin", Tr("Skin", "Скин"), MS().name);
				const bool skinOpen = ImGui::BeginMenu(skinLbl.c_str());
				if (skinOpen) {
					auto*       msm = MenuSkinManager::GetSingleton();
					const auto& cur = MS().name;
					for (const auto& n : msm->List()) {
						if (ImGui::MenuItem(n.c_str(), nullptr, n == cur)) msm->Load(n);
					}
					ImGui::Separator();
					if (ImGui::MenuItem(Tr("Edit the skin...", "Настроить скин..."), nullptr, skinEditor_)) skinEditor_ = !skinEditor_;
					ImGui::EndMenu();
				}
				if (!skinOpen) tip(Tr("Colours, frames and fonts of the windows.", "Цвета, рамки и шрифты окон."));

				// --- changed right on the screen ---
				ImGui::SeparatorText(Tr("Adjust on the screen", "Поправить на экране"));
				if (ImGui::MenuItem(Tr("Move and resize the blocks...", "Двигать и растягивать блоки..."))) startLayoutEdit_ = true;
				tip(cfg.inventoryLayout.empty() ? Tr("Drag the parts of the window with the mouse. The automatic window becomes a new layout.", "Перетаскивайте части окна мышкой. Автоматическое окно станет новым макетом.")
				                                : Tr("Drag the parts of the window with the mouse.", "Перетаскивайте части окна мышкой."));
				if (ImGui::MenuItem(Tr("Arrange the character's cells", "Расставить ячейки персонажа"), nullptr, editMode_)) {
					editMode_ = !editMode_;
					editDrag_ = -1;
				}
				tip(Tr("Move, add or remove the equipment cells around the character.", "Двигать, добавлять и убирать ячейки снаряжения вокруг персонажа."));
				ImGui::TextColored(Theme::kMuted, "%s:  %s", Tr("Cell size", "Размер ячеек"), Tr("Ctrl + wheel over a grid", "Ctrl + колесо над сеткой"));
				tip(Tr("Hold Ctrl and turn the wheel over any grid: the bag, the container, magic, quick slots or the character. Each keeps its own size, saved by itself: in the layout in use, or without a layout in these settings.",
					"Зажмите Ctrl и крутите колесо над любой сеткой: сумкой, контейнером, магией, быстрыми слотами или персонажем. У каждой свой размер, он сохраняется сам: в текущий макет, а без макета - в эти настройки."));
				if (ImGui::MenuItem(Tr("Default cell sizes", "Размеры ячеек по умолчанию"))) ResetCellSizes();

				// --- the rest ---
				ImGui::SeparatorText(Tr("Settings", "Настройки"));
				if (ImGui::MenuItem(Tr("Inventory...", "Инвентарь..."), nullptr, settingsPanel_)) {
					if (settingsPanel_) SettingsCenter::GetSingleton()->SetPage(SettingsPage::Inventory);
					else openSettings_ = true;
				}
				if (ImGui::MenuItem(Tr("All Elerium settings...", "Все настройки Elerium..."))) {
					if (settingsPanel_) {
						SettingsCenter::GetSingleton()->OpenFirstPage();
					} else {
						openSettings_ = true;
						pendingPage_ = static_cast<int>(Core::ConfigManager::GetSingleton()->Get().simpleMode ? SettingsPage::Simple : SettingsPage::General);
					}
				}
				ImGui::EndPopup();
			}
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
		RenderSettingsPopup();
		DrawCellBadge();
		popupOpen_ = popupOpen_ || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
		wantsText_ = wantsText_ || ImGui::GetIO().WantTextInput;
	}

	void InventoryWindow::DrawSettingsInventory()
	{
		auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		bool  changed = false;
		if (SI::Header(Tr("The window and its layout", "Окно и макет"), true)) {
			{
				// a hand-made layout, or the automatic window laid out by the settings below
				auto*       lays = InventoryLayouts::GetSingleton();
				const auto  names = lays->List();
				const char* autoName = Tr("Automatic", "Автоматический");
				ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
				if (UI::BeginComboW(Tr("Layout", "Макет"), cfg.inventoryLayout.empty() ? autoName : cfg.inventoryLayout.c_str())) {
					if (UI::ComboItem(autoName, cfg.inventoryLayout.empty())) {
						cfg.inventoryLayout.clear();
						changed = true;
					}
					for (const auto& n : names) {
						if (UI::ComboItem(n.c_str(), n == cfg.inventoryLayout)) {
							cfg.inventoryLayout = n;
							lays->Invalidate();
							changed = true;
						}
					}
					UI::EndComboW();
				}
				SI::Spot::Item(Tr("Layout", "Макет"));
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", Tr("Automatic: one window laid out by the settings below.\nA layout: the character, the bag and panels with tabs (stats, magic, effects, sets, the container) placed by hand (InventoryLayouts/<name>.json).",
						"Автоматический: одно окно, которое раскладывается настройками ниже.\nМакет: персонаж, сумка и панели с вкладками (характеристики, магия, эффекты, комплекты, контейнер), расставленные вручную (InventoryLayouts/<имя>.json)."));
				}
				ImGui::SameLine();
				const bool invOpen = OverlayRenderer::GetSingleton()->IsInventoryOpen();
				ImGui::BeginDisabled(!invOpen);
				if (SI::Button(Tr("Move the blocks with the mouse...", "Двигать блоки мышкой..."))) startLayoutEdit_ = true;
				ImGui::EndDisabled();
				if (!invOpen && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
					ImGui::SetTooltip("%s", Tr("Open the Elerium inventory: the layout is edited over it.", "Откройте инвентарь Elerium: макет редактируется прямо поверх него."));
				}
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", Tr("Move and resize the blocks of the window right here. From the automatic window: a new layout starts from it as it stands.",
						"Перемещать и менять размер блоков окна прямо здесь. Из автоматического окна новый макет начинается с того, как оно стоит сейчас."));
				}
				if (cfg.inventoryLayout.empty()) {  // a hand-made layout has all of these inside itself
					const char* sides[] = { Tr("Right", "Справа"), Tr("Centre", "По центру"), Tr("Left", "Слева") };
					ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
					changed |= SI::WheelCombo(Tr("Position", "Положение"), &cfg.inventoryPanelSide, sides, 3);
					const char* bags[] = { Tr("Below the character", "Под персонажем"), Tr("A column on the right", "Колонкой справа"), Tr("A column on the left", "Колонкой слева") };
					ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
					changed |= SI::WheelCombo(Tr("The bag", "Сумка"), &cfg.inventoryBagLayout, bags, 3);
					if (ImGui::IsItemHovered()) {
						ImGui::SetTooltip("%s", Tr("Below: the character on top, the bag under it.\nA column: stats, the character the whole height and the bag side by side; the window grows wider.\nOn a screen too narrow for four cells across the bag goes below.",
							"Снизу: персонаж сверху, сумка под ним.\nКолонкой: характеристики, персонаж во всю высоту и сумка рядом; окно становится шире.\nЕсли на экране не помещаются четыре ячейки в ряд, сумка уходит вниз."));
					}
					ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
					changed |= SI::SliderFloat(Tr("Height", "Высота"), &cfg.inventoryPanelHeight, 0.6f, 1.0f, "%.2f");
					ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
					changed |= SI::SliderFloat(Tr("Width", "Ширина"), &cfg.inventoryPanelWidth, 0.7f, 1.4f, "x%.2f");
					ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
					changed |= SI::SliderFloat(Tr("Loot / magic pane", "Панель лута / магии"), &cfg.inventorySidePane, 0.18f, 0.40f, "%.2f");
				}
				ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
				changed |= SI::SliderFloat(Tr("Background opacity", "Непрозрачность фона"), &cfg.inventoryPanelOpacity, 0.3f, 1.0f, "%.2f");
				ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
				changed |= SI::SliderFloat(Tr("Text size", "Размер текста"), &cfg.inventoryFontScale, 0.8f, 1.3f, "x%.2f");
				ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
				changed |= SI::SliderFloat(Tr("Darken the world beside the window", "Затемнение мира рядом с окном"), &cfg.inventoryWorldDimAround, 0.0f, 1.0f, "%.2f");
			}
		}
		if (SI::Header(Tr("The character in the middle", "Персонаж в центре"))) {
			changed |= SI::Checkbox(Tr("Show my character in the middle", "Показывать персонажа в центре"), &cfg.inventoryShowCharacter);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Applies the next time the inventory opens", "Применится при следующем открытии"));
			changed |= SI::Checkbox(Tr("Animate the character while paused", "Анимировать персонажа на паузе"), &cfg.inventoryAnimateCharacter);
			changed |= SI::Checkbox(Tr("Rebuild the character after changing clothes", "Перестраивать модель после переодевания"), &cfg.inventoryRefreshModel);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", Tr("Fixes pieces that don't appear (or leave the body part invisible) and physics hair/cloth out of place",
					"Чинит невидимые вещи и пустые места на теле, а также сбитую физику волос и ткани"));
			}
			ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
			changed |= SI::SliderFloat(Tr("Darken the world behind the character", "Затемнение мира за персонажем"), &cfg.inventoryWorldDim, 0.0f, 1.0f, "%.2f");
			ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
			changed |= SI::SliderFloat(Tr("Light on the character", "Подсветка персонажа"), &cfg.inventoryCharLight, 0.0f, 3.0f, "%.2f");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("0 = off", "0 = выключено"));
			changed |= SI::Checkbox(Tr("Light only when it's dark", "Подсветка только в темноте"), &cfg.inventoryCharLightAuto);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Off outdoors from 7:00 to 19:00", "Не светит на улице с 7:00 до 19:00"));
			changed |= SI::Checkbox(Tr("Live rotating 3D preview", "Живой вращающийся 3D-просмотр"), &cfg.inventoryLivePreview);
		}
		if (SI::Header(Tr("Cell sizes", "Размер ячеек"))) {
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420.0f);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Hold Ctrl and turn the wheel over any grid: the bag, the container, magic, quick slots or the character. Each keeps its own size, saved by itself: in the layout in use, or without a layout in these settings.",
				"Зажмите Ctrl и крутите колесо над любой сеткой: сумкой, контейнером, магией, быстрыми слотами или персонажем. У каждой свой размер, он сохраняется сам: в текущий макет, а без макета - в эти настройки."));
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Ctrl + the middle button over a grid: its default size.", "Ctrl + средняя кнопка над сеткой: её размер по умолчанию."));
			ImGui::PopTextWrapPos();
			if (SI::Button(Tr("Default cell sizes", "Размеры ячеек по умолчанию"))) ResetCellSizes();
		}
		if (SI::Header(Tr("Bag and quick slots", "Сумка и быстрые слоты"))) {
			changed |= SI::Checkbox(Tr("Keep equipped items in the bag", "Оставлять надетое в сумке"), &cfg.inventoryShowWornInBag);
			changed |= SI::Checkbox(Tr("Mark new items", "Отмечать новые предметы"), &cfg.inventoryShowNew);
			if (SI::Checkbox(Tr("Quick slots hold the whole stack", "Быстрые слоты забирают всю пачку"), &cfg.quickSlotsHoldItems)) {
				changed = true;
				InventoryModel::GetSingleton()->MarkDirty();
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", Tr("On: potions, food, poisons, scrolls put on a quick slot leave the bag and live in the slot (as arrows in the quiver).\nOff: the slot only points at what stays in the bag.",
				                           "Вкл: зелья, еда, яды, свитки на быстром слоте уходят из сумки и лежат в слоте (как стрелы в колчане).\nВыкл: слот только указывает на то, что лежит в сумке."));
			}
		}
		if (SI::Header(Tr("Icons", "Значки"))) {
			changed |= SI::Checkbox(Tr("Real 3D item icons", "Настоящие 3D-значки предметов"), &cfg.inventory3DIcons);
			ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
			if (SI::SliderInt(Tr("Icon resolution", "Разрешение значков"), &cfg.inventoryIconSize, 64, 256)) {
				changed = true;
				HUD::ItemCapture::GetSingleton()->SetIconSize(cfg.inventoryIconSize);
			}
			changed |= SI::Checkbox(Tr("Even out icon brightness", "Выравнивать яркость значков"), &cfg.inventoryIconNormalize);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", Tr("Dark items are brightened when their icon is captured. Re-capture the icons to apply.",
					"Тёмные вещи осветляются при съёмке значка. Чтобы применить к готовым значкам - перерисуйте их."));
			}
			ImGui::BeginDisabled(!cfg.inventoryIconNormalize);
			ImGui::SetNextItemWidth(160.0f * ImGui::GetFontSize() / 17.5f);
			changed |= SI::SliderFloat(Tr("Icon brightness", "Яркость значков"), &cfg.inventoryIconBrightness, 0.05f, 0.8f, "%.2f");
			ImGui::EndDisabled();
			HUD::ItemCapture::GetSingleton()->SetBrightness(cfg.inventoryIconNormalize ? cfg.inventoryIconBrightness : 0.0f);
		}
		if (changed) {
			const auto copy = cfg;
			Core::ConfigManager::GetSingleton()->Update([copy](Core::PluginConfig& c) {
				c.inventory3DIcons = copy.inventory3DIcons;
				c.inventoryLivePreview = copy.inventoryLivePreview;
				c.inventoryShowNew = copy.inventoryShowNew;
				c.inventoryShowCharacter = copy.inventoryShowCharacter;
				c.inventoryShowWornInBag = copy.inventoryShowWornInBag;
				c.quickSlotsHoldItems = copy.quickSlotsHoldItems;
				c.inventoryPanelSide = copy.inventoryPanelSide;
				c.inventoryBagLayout = copy.inventoryBagLayout;
				c.inventoryLayout = copy.inventoryLayout;
				c.inventoryPanelHeight = copy.inventoryPanelHeight;
				c.inventoryPanelWidth = copy.inventoryPanelWidth;
				c.inventorySidePane = copy.inventorySidePane;
				c.inventoryPanelOpacity = copy.inventoryPanelOpacity;
				c.inventoryFontScale = copy.inventoryFontScale;
				c.inventoryWorldDimAround = copy.inventoryWorldDimAround;
				c.inventoryAnimateCharacter = copy.inventoryAnimateCharacter;
				c.inventoryRefreshModel = copy.inventoryRefreshModel;
				c.inventoryWorldDim = copy.inventoryWorldDim;
				c.inventoryCharLight = copy.inventoryCharLight;
				c.inventoryCharLightAuto = copy.inventoryCharLightAuto;
				c.inventoryIconSize = copy.inventoryIconSize;
				c.inventoryIconNormalize = copy.inventoryIconNormalize;
				c.inventoryIconBrightness = copy.inventoryIconBrightness;
			});
		}
	}

	// the upkeep of the 3D icons: made ahead of time, made again (the settings' Advanced page)
	void InventoryWindow::DrawSettingsIcons()
	{
		bool nearby = Core::ConfigManager::GetSingleton()->Get().inventoryIconPrewarm;
		if (SI::Checkbox(Tr("Icons for nearby items in the background", "Фоновые значки для предметов вокруг"), &nearby)) {
			Core::ConfigManager::GetSingleton()->Update([nearby](Core::PluginConfig& c) { c.inventoryIconPrewarm = nearby; });
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s", Tr("While this window is open: items lying around, in containers and bodies nearby, and what the workbenches around make.",
				"Пока открыто это окно: предметы вокруг, в контейнерах и телах рядом и то, что делают ближайшие станки."));
		}
		auto* cap = HUD::ItemCapture::GetSingleton();
		ImGui::TextColored(Theme::kMuted, Tr("Icons: %zu in memory, %zu queued", "Значки: %zu в памяти, %zu в очереди"), cap->CachedCount(), cap->QueueSize());
		if (!cap->IsSupported()) {
			ImGui::TextColored(Theme::kBad, "%s", Tr("This back buffer format cannot be captured; vector icons are used.",
				"Этот формат кадра не поддерживается для захвата; используются векторные значки."));
		}
		if (SI::Button(Tr("Render icons for the whole inventory", "Отрендерить значки всего инвентаря"))) {
			cap->QueueAllInventory();
		}
		{
			// every item of the game and its plugins, captured in the background while this window is open
			const std::size_t total = HUD::IconPrewarm::WarmupTotal();
			if (total == 0) {
				if (SI::Button(Tr("Generate icons for every item of the game", "Сгенерировать значки для всех предметов игры"))) {
					HUD::IconPrewarm::StartFullWarmup();
				}
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", Tr("Once, while this window is open: then the loot panel and the workbenches have every icon. Items that have one already are skipped; it can be stopped and started again.",
						"Один раз, пока открыто это окно: потом у панели лута и станков будут все значки. Уже готовые пропускаются; можно остановить и продолжить позже."));
				}
			} else {
				const std::size_t left = HUD::IconPrewarm::WarmupLeft();
				const float       frac = total ? static_cast<float>(total - left) / static_cast<float>(total) : 1.0f;
				const std::string lbl = std::format("{} / {}", total - left, total);
				ImGui::ProgressBar(frac, ImVec2(220, 0), lbl.c_str());
				ImGui::SameLine();
				if (SI::Button(Tr("Stop", "Остановить"))) HUD::IconPrewarm::StopFullWarmup();
			}
		}
		if (SI::Button(Tr("Re-capture all icons (after retexture mods)", "Перерисовать все значки (после смены текстур)"))) {
			Core::QueueMainTask([]() { HUD::ItemCapture::GetSingleton()->ResetCache(true); });  // after this frame is drawn
		}
		ImGui::TextColored(Theme::kMuted, "%s", Tr("Tip: icons are lit by the world's ambient light - capture them in daylight.",
			"Совет: на значки влияет освещение мира - лучше рендерить днём на улице."));
	}

	// the cells of every grid back to their defaults, in the layout in use (its own sizes dropped) or in [Inventory]
	void InventoryWindow::ResetCellSizes()
	{
		auto* lays = InventoryLayouts::GetSingleton();
		if (const auto* l = lays->Active()) {
			InvLayout c = *l;
			c.cell = c.cellDef;
			c.doll = c.dollDef;
			for (int i = 0; i < 3; ++i) c.grids[i] = c.gridsDef[i];
			lays->Write(c);
			layCellDirty_ = false;
			return;
		}
		const Core::PluginConfig d{};
		cellSize_ = d.inventoryCellSize;
		Core::ConfigManager::GetSingleton()->Update([&d](Core::PluginConfig& c) {
			c.inventoryCellSize = d.inventoryCellSize;
			c.inventoryContainerCell = d.inventoryContainerCell;
			c.inventoryMagicCell = d.inventoryMagicCell;
			c.inventoryQuickCell = d.inventoryQuickCell;
			c.inventoryDollCell = d.inventoryDollCell;
		});
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
	}

	void InventoryWindow::ResetInventorySettings()
	{
		const Core::PluginConfig d{};
		Core::ConfigManager::GetSingleton()->Update([&d](Core::PluginConfig& c) {
			c.inventory3DIcons = d.inventory3DIcons;
			c.inventoryLivePreview = d.inventoryLivePreview;
			c.inventoryShowNew = d.inventoryShowNew;
			c.inventoryShowCharacter = d.inventoryShowCharacter;
			c.inventoryShowWornInBag = d.inventoryShowWornInBag;
			c.quickSlotsHoldItems = d.quickSlotsHoldItems;
			c.inventoryPanelSide = d.inventoryPanelSide;
			c.inventoryBagLayout = d.inventoryBagLayout;
			c.inventoryLayout = d.inventoryLayout;
			c.inventoryPanelHeight = d.inventoryPanelHeight;
			c.inventoryPanelWidth = d.inventoryPanelWidth;
			c.inventorySidePane = d.inventorySidePane;
			c.inventoryPanelOpacity = d.inventoryPanelOpacity;
			c.inventoryFontScale = d.inventoryFontScale;
			c.inventoryWorldDimAround = d.inventoryWorldDimAround;
			c.inventoryAnimateCharacter = d.inventoryAnimateCharacter;
			c.inventoryRefreshModel = d.inventoryRefreshModel;
			c.inventoryWorldDim = d.inventoryWorldDim;
			c.inventoryCharLight = d.inventoryCharLight;
			c.inventoryCharLightAuto = d.inventoryCharLightAuto;
			c.inventoryIconSize = d.inventoryIconSize;
			c.inventoryIconPrewarm = d.inventoryIconPrewarm;
			c.inventoryIconNormalize = d.inventoryIconNormalize;
			c.inventoryIconBrightness = d.inventoryIconBrightness;
			c.inventoryContainerCell = d.inventoryContainerCell;
			c.inventoryMagicCell = d.inventoryMagicCell;
			c.inventoryQuickCell = d.inventoryQuickCell;
			c.inventoryDollCell = d.inventoryDollCell;
		});
		HUD::ItemCapture::GetSingleton()->SetIconSize(d.inventoryIconSize);
		HUD::ItemCapture::GetSingleton()->SetBrightness(d.inventoryIconNormalize ? d.inventoryIconBrightness : 0.0f);
		InventoryLayouts::GetSingleton()->Invalidate();
	}
}
