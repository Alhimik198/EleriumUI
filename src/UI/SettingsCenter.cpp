#include "UI/SettingsCenter.h"
#include "UI/Themes.h"
#include "HUD/HudCanvasRenderer.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Core/PerfMonitor.h"
#include "Core/SessionManager.h"
#include "Game/Loadouts.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/TextureManager.h"
#include "UI/Bundles.h"
#include "UI/Diagnostics.h"
#include "UI/EditorPanels.h"
#include "UI/HotkeyManager.h"
#include "UI/InventoryWindow.h"
#include "UI/Localization.h"
#include "UI/LootPanel.h"
#include "UI/MenuSkin.h"
#include "UI/OverlayRenderer.h"
#include "UI/ScreenElements.h"
#include "UI/ShareSet.h"
#include "UI/Theme.h"
#include "UI/SettingsItems.h"
#include "UI/SetupWizard.h"
#include "UI/SleepWaitWindow.h"
#include "UI/TweenWindow.h"
#include "UI/WheelCombo.h"
#include "Utils/FormUtils.h"
#include "Utils/KeyCodes.h"
#include "Utils/UserFiles.h"

namespace Elerium::UI
{
	namespace SI = SettingsItems;

	namespace
	{
		// lower case of UTF-8 text (Cyrillic and the rest too), for the search
		std::wstring Lower(std::string_view a_s)
		{
			if (a_s.empty()) return {};
			const int n = ::MultiByteToWideChar(CP_UTF8, 0, a_s.data(), static_cast<int>(a_s.size()), nullptr, 0);
			std::wstring w(static_cast<std::size_t>(std::max(0, n)), L'\0');
			if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, a_s.data(), static_cast<int>(a_s.size()), w.data(), n);
			if (!w.empty()) ::CharLowerBuffW(w.data(), static_cast<DWORD>(w.size()));
			return w;
		}

		const char* PageName(SettingsPage a_p)
		{
			switch (a_p) {
			case SettingsPage::Simple: return Tr("Main", "Главное");
			case SettingsPage::General: return Tr("General", "Общее");
			case SettingsPage::Themes: return Tr("Themes", "Темы");
			case SettingsPage::Inventory: return Tr("Inventory", "Инвентарь");
			case SettingsPage::Menus: return Tr("Menus and looting", "Меню и лут");
			case SettingsPage::Look: return Tr("Look of the windows", "Вид окон");
			case SettingsPage::Keys: return Tr("Keys", "Клавиши");
			case SettingsPage::Advanced: return Tr("Advanced", "Дополнительно");
			case SettingsPage::Diagnostics: return Tr("Diagnostics", "Диагностика");
			default: return "";
			}
		}

		const char* PageHint(SettingsPage a_p)
		{
			switch (a_p) {
			case SettingsPage::Simple: return Tr("The style, the size and what is on the screen. Everything else is under Advanced on the left.", "Стиль, размер и что видно на экране. Всё остальное - слева, в «Расширенных».");
			case SettingsPage::Themes: return Tr("The whole look by a picture. What you had can always be brought back.", "Весь вид одним нажатием на картинку. Прежний всегда можно вернуть.");
			case SettingsPage::General: return Tr("The language, the size of everything, the setup wizard, the HUD editor.", "Язык, размер всего интерфейса, мастер настройки, редактор HUD.");
			case SettingsPage::Inventory: return Tr("The window, the character in the middle, the bag, the icons.", "Окно, персонаж в центре, сумка, значки.");
			case SettingsPage::Menus: return Tr("Which of the game's menus Elerium replaces. Off: the game's own menu.", "Какие меню игры заменяет Elerium. Выкл: родное меню игры.");
			case SettingsPage::Look: return Tr("Colours and shapes of the windows, the Tab menu, the sleep / wait panel.", "Цвета и формы окон, меню Tab, панель сна / ожидания.");
			case SettingsPage::Keys: return Tr("Every key of Elerium in one list. Click a key, then press the new one.", "Все клавиши Elerium одним списком. Нажмите на клавишу, затем новую.");
			case SettingsPage::Advanced: return Tr("Upkeep and diagnostics: rarely needed.", "Обслуживание и диагностика: нужно редко.");
			case SettingsPage::Diagnostics: return Tr("What does not work and why: something hidden is seen, drawn twice, a menu is not replaced, a file is damaged.", "Что не работает и почему: скрытое видно, что-то двоится, меню не заменилось, файл повреждён.");
			default: return "";
			}
		}

		// names of the settings each page holds, for the search: the labels as they read on the page (the start of
		// one is enough), so that the search can jump to the setting (SettingsItems::Spot)
		std::vector<TrPair> PageWords(SettingsPage a_p)
		{
			switch (a_p) {
			case SettingsPage::General:
				return { TrP("UI Language", "Язык интерфейса"), TrP("Interface scale", "Масштаб интерфейса"), TrP("HUD size", "Размер HUD"), TrP("Outline of the HUD's text", "Обводка текста HUD"), TrP("The time of day", "Время суток"), TrP("Window style", "Стиль окон"), TrP("Setup wizard...", "Мастер настройки..."),
					TrP("Pause game while editor is open", "Пауза мира при открытом редакторе"), TrP("Show magnetic alignment guides", "Показывать линии выравнивания"),
					TrP("Snap Grid Step (px)", "Шаг сетки (px)") };
			case SettingsPage::Themes:
				return { TrP("My themes", "Мои темы"), TrP("Main colour", "Основной цвет"), TrP("Background", "Фон"), TrP("Opacity", "Непрозрачность"), TrP("Text size", "Размер текста"), TrP("Bring back what was", "Вернуть, как было") };
			case SettingsPage::Inventory:
				return { TrP("Layout", "Макет"), TrP("Move the blocks with the mouse...", "Двигать блоки мышкой..."), TrP("Position", "Положение"), TrP("The bag", "Сумка"),
					TrP("Height", "Высота"), TrP("Width", "Ширина"), TrP("Loot / magic pane", "Панель лута / магии"), TrP("Background opacity", "Непрозрачность фона"), TrP("Text size", "Размер текста"),
					TrP("Darken the world beside the window", "Затемнение мира рядом с окном"), TrP("Default cell sizes", "Размеры ячеек по умолчанию"),
					TrP("Show my character in the middle", "Показывать персонажа в центре"), TrP("Animate the character while paused", "Анимировать персонажа на паузе"),
					TrP("Rebuild the character after changing clothes", "Перестраивать модель после переодевания"), TrP("Darken the world behind the character", "Затемнение мира за персонажем"),
					TrP("Light on the character", "Подсветка персонажа"), TrP("Light only when it's dark", "Подсветка только в темноте"),
					TrP("Live rotating 3D preview", "Живой вращающийся 3D-просмотр"), TrP("Keep equipped items in the bag", "Оставлять надетое в сумке"), TrP("Mark new items", "Отмечать новые предметы"),
					TrP("Quick slots hold the whole stack", "Быстрые слоты забирают всю пачку"), TrP("Real 3D item icons", "Настоящие 3D-значки предметов"),
					TrP("Icon resolution", "Разрешение значков"), TrP("Even out icon brightness", "Выравнивать яркость значков"), TrP("Icon brightness", "Яркость значков") };
			case SettingsPage::Menus:
				return { TrP("Elerium's inventory and menus", "Инвентарь и меню Elerium"), TrP("Inventory (I / Tab)", "Инвентарь (I / Tab)"), TrP("A follower's inventory", "Инвентарь спутника"), TrP("Gifts", "Подарки"),
					TrP("Magic (P)", "Магия (P)"), TrP("Favourites (Q)", "Избранное (Q)"), TrP("Looting", "Лут"),
					TrP("Loot window: container as a separate left pane", "Окно лута: контейнер отдельной панелью слева"), TrP("Containers and bodies", "Контейнеры и трупы"), TrP("Trading", "Торговля"),
					TrP("Trade as a deal (offer, then confirm)", "Торговля сделкой (предложение, затем подтверждение)"), TrP("Pickpocketing", "Карманная кража"),
					TrP("Crafting (forge, tanning, cooking)", "Крафт (кузня, дубильня, готовка)"), TrP("Tempering", "Заточка"), TrP("Alchemy", "Алхимия"),
					TrP("Leave benches to hand-crafting mods", "Уступать станки модам ручного крафта"), TrP("The Tab menu", "Меню Tab"), TrP("Sleep / wait", "Сон / ожидание") };
			case SettingsPage::Look:
				return { TrP("Window skin", "Скин окна"), TrP("Look of the Tab menu", "Вид меню Tab"), TrP("Look of sleep / wait", "Вид сна / ожидания") };
			case SettingsPage::Keys:
				return { TrP("Editor Hotkey", "Клавиша редактора"), TrP("Show / hide the HUD", "Показать / скрыть HUD"), TrP("Elerium inventory", "Инвентарь Elerium"),
					TrP("Vanilla menus for a while", "Ванильные меню на время"), TrP("Take", "Взять"), TrP("Take all", "Взять всё"), TrP("Open the window", "Открыть окно"),
					TrP("Next outfit", "След. комплект одежды"), TrP("Outfit", "Одежда"), TrP("Next weapons", "След. комплект оружия"), TrP("Weapons", "Оружие"), TrP("Quick slot", "Быстрый слот") };
			case SettingsPage::Advanced:
				return { TrP("Render icons for the whole inventory", "Отрендерить значки всего инвентаря"), TrP("Generate icons for every item of the game", "Сгенерировать значки для всех предметов игры"),
					TrP("Re-capture all icons (after retexture mods)", "Перерисовать все значки (после смены текстур)"), TrP("Icons for nearby items in the background", "Фоновые значки для предметов вокруг"),
					TrP("Reload Custom Textures", "Перезагрузить текстуры (.png/.dds)"), TrP("Save EleriumUI.ini", "Сохранить EleriumUI.ini"),
					TrP("Your files", "Ваши файлы"), TrP("Everything in one file: keep, move, share", "Всё одним файлом: сохранить, перенести, поделиться"),
					TrP("Performance", "Производительность"), TrP("For developers", "Для разработчиков") };
			case SettingsPage::Diagnostics:
				return { TrP("Check again", "Проверить снова"), TrP("Save a report", "Сохранить отчёт") };
			default:
				return {};
			}
		}

		bool CanReset(SettingsPage a_p) { return a_p != SettingsPage::Look && a_p != SettingsPage::Advanced && a_p != SettingsPage::Diagnostics && a_p != SettingsPage::Simple && a_p != SettingsPage::Themes; }

		void Help(const char* a_text)
		{
			ImGui::SameLine();
			ImGui::TextColored(Theme::kMuted, "(?)");
			if (ImGui::IsItemHovered()) {
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
				ImGui::TextUnformatted(a_text);
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
		}
	}

	SettingsCenter* SettingsCenter::GetSingleton()
	{
		static SettingsCenter instance;
		return &instance;
	}

	void SettingsCenter::CancelKeyCapture()
	{
		if (capturing_ >= 0) HotkeyManager::GetSingleton()->ClearCaptureCallback();
		capturing_ = -1;
	}

	void SettingsCenter::RenderWindow(bool& a_open, ImVec2 a_pos, ImVec2 a_size)
	{
		ImGui::SetNextWindowPos(a_pos, ImGuiCond_Appearing);
		ImGui::SetNextWindowSize(a_size, ImGuiCond_Appearing);
		const float u = ImGui::GetFontSize() / 17.5f;
		const auto& screen = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(560.0f * u, screen.x), std::min(360.0f * u, screen.y)), screen);
		// the settings themselves are dark: round them a light skin would be a pale frame
		const auto ground = SkinIsLight() ? ImGui::GetStyleColorVec4(ImGuiCol_WindowBg) : MS().panelBg;
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(ground.x, ground.y, ground.z, 0.97f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(MS().frame.x, MS().frame.y, MS().frame.z, 0.7f));
		const bool shown = ImGui::Begin(Tr("Elerium settings###EleriumSettingsCenter", "Настройки Elerium###EleriumSettingsCenter"), &a_open,
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
		ImGui::PopStyleColor(2);
		if (shown) DrawBody();
		ImGui::End();
		if (!a_open) CancelKeyCapture();
	}

	void SettingsCenter::DrawBody()
	{
		// --- the pages, with the search
		const float listW = 210.0f * ImGui::GetFontSize() / 17.5f;
		ImGui::BeginChild("##setpages", ImVec2(listW, 0), ImGuiChildFlags_Borders);
		ImGui::SetNextItemWidth(-1);
		ImGui::InputTextWithHint("##setsearch", Tr("Search settings...", "Поиск настроек..."), &search_);
		const bool simple = Core::ConfigManager::GetSingleton()->Get().simpleMode;
		{
			bool on = simple;
			if (ImGui::Checkbox(Tr("Simple mode", "Простой режим"), &on)) SetSimple(on);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
				ImGui::SetTooltip("%s", Tr("Only the main choices, here and in Studio. Nothing you have set is lost.", "Только главное, здесь и в Студии. Ваши настройки не теряются."));
			}
		}
		if (!simple && page_ == SettingsPage::Simple) page_ = SettingsPage::Themes;
		ImGui::Spacing();
		const std::wstring q = Lower(search_);
		bool anyShown = false;
		bool folded = false;
		if (simple) {
			if (ImGui::Selectable(PageName(SettingsPage::Simple), page_ == SettingsPage::Simple, 0, ImVec2(0, ImGui::GetFontSize() * 1.5f))) SetPage(SettingsPage::Simple);
			anyShown = true;
			// a page of these open (a link, the inventory's gear): not hidden under the fold
			if (!q.empty() || page_ != SettingsPage::Simple) ImGui::SetNextItemOpen(true);
			folded = !ImGui::CollapsingHeader(Tr("Advanced###advpages", "Расширенные###advpages"));
		}
		constexpr int kPages = static_cast<int>(SettingsPage::COUNT);
		for (int n = 0; n < kPages && !folded; ++n) {
			// Themes first, the rest as they are numbered
			const int  i = n == 0 ? static_cast<int>(SettingsPage::Themes) : n - 1;
			const auto p = static_cast<SettingsPage>(i);
			if (p == SettingsPage::Simple) continue;
			const bool pageHit = Lower(PageName(p)).find(q) != std::wstring::npos;
			std::vector<std::string> hits;  // the settings found on this page
			if (!q.empty()) {
				for (const auto& w : PageWords(p)) {
					if (Lower(w()).find(q) != std::wstring::npos) hits.emplace_back(w());
				}
				if (hits.empty() && !pageHit) continue;
			}
			anyShown = true;
			ImGui::PushID(i);
			if (ImGui::Selectable(PageName(p), page_ == p, 0, ImVec2(0, ImGui::GetFontSize() * 1.5f))) SetPage(p);
			ImGui::Indent(10.0f);
			for (std::size_t k = 0; k < hits.size(); ++k) {
				// a setting found: its page, scrolled to it
				ImGui::PushID(static_cast<int>(k));
				const ImVec2 at = ImGui::GetCursorPos();
				const float  wrap = ImGui::GetContentRegionAvail().x;
				const float  hgt = ImGui::CalcTextSize(hits[k].c_str(), nullptr, false, wrap).y;
				if (ImGui::Selectable("##hit", false, 0, ImVec2(0, hgt))) {
					SetPage(p);
					SI::Spot::Show(hits[k]);
				}
				const ImVec2 next = ImGui::GetCursorPos();
				ImGui::SetCursorPos(at);
				ImGui::PushTextWrapPos(at.x + wrap);
				ImGui::TextColored(Theme::kMuted, "%s", hits[k].c_str());
				ImGui::PopTextWrapPos();
				ImGui::SetCursorPos(next);
				ImGui::Dummy(ImVec2(0, 0));
				ImGui::PopID();
			}
			ImGui::Unindent(10.0f);
			ImGui::PopID();
		}
		if (!anyShown) ImGui::TextColored(Theme::kMuted, "%s", Tr("Nothing found.", "Ничего не найдено."));
		ImGui::EndChild();
		ImGui::SameLine();

		// --- the page
		ImGui::BeginChild("##setpage", ImVec2(0, 0), ImGuiChildFlags_None);
		ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.2f);
		ImGui::TextColored(Theme::kAccent, "%s", PageName(page_));
		ImGui::PopFont();
		if (CanReset(page_)) {
			const char* rl = Tr("Reset this page", "Сбросить раздел");
			ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 20.0f, ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(rl).x - 18.0f));
			if (ImGui::SmallButton(rl)) {
				ImGui::OpenPopup("##setreset");
			}
			if (ImGui::BeginPopup("##setreset")) {
				ImGui::Text(Tr("Put every setting of \"%s\" back to its default?", "Вернуть все настройки раздела «%s» к значениям по умолчанию?"), PageName(page_));
				if (ImGui::Button(Tr("Reset", "Сбросить"), ImVec2(120, 0))) {
					ResetPage(page_);
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (ImGui::Button(Tr("Cancel", "Отмена"), ImVec2(120, 0))) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		}
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(Theme::kMuted, "%s", PageHint(page_));
		ImGui::PopTextWrapPos();
		ImGui::Separator();
		ImGui::BeginChild("##setbody", ImVec2(0, 0), ImGuiChildFlags_None);
		switch (page_) {
		case SettingsPage::Simple: DrawSimple(false); break;
		case SettingsPage::General: DrawGeneral(); break;
		case SettingsPage::Themes: Themes::GetSingleton()->DrawPage(); break;
		case SettingsPage::Inventory: InventoryWindow::GetSingleton()->DrawSettingsInventory(); break;
		case SettingsPage::Menus: DrawMenus(); break;
		case SettingsPage::Look: DrawLook(); break;
		case SettingsPage::Keys: DrawKeys(); break;
		case SettingsPage::Advanced: DrawAdvanced(); break;
		case SettingsPage::Diagnostics: Diagnostics::GetSingleton()->Draw(); break;
		default: break;
		}
		ImGui::EndChild();
		ImGui::EndChild();
	}

	// ------------------------------------------------------------------ general
	void SettingsCenter::DrawLanguage()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		ImGui::AlignTextToFramePadding();
		ImGui::Text("%s:", Tr("UI Language", "Язык интерфейса"));
		SI::Spot::Item(Tr("UI Language", "Язык интерфейса"));
		ImGui::SameLine();
		const bool isEn = cfg.language == "en" || cfg.language.empty();
		const bool isRu = cfg.language == "ru";
		if (isEn) Theme::PushActiveButtonStyle();
		if (ImGui::Button("English##langEn", ImVec2(95.0f * ImGui::GetFontSize() / 17.5f, 0.0f))) {
			SetUiLanguage(UiLang::English);
			Core::ConfigManager::GetSingleton()->FlushIfDirty();
		}
		if (isEn) Theme::PopActiveButtonStyle();
		ImGui::SameLine();
		if (isRu) Theme::PushActiveButtonStyle();
		if (ImGui::Button("Русский##langRu", ImVec2(95.0f * ImGui::GetFontSize() / 17.5f, 0.0f))) {
			SetUiLanguage(UiLang::Russian);
			Core::ConfigManager::GetSingleton()->FlushIfDirty();
		}
		if (isRu) Theme::PopActiveButtonStyle();
		{
			const auto langs = AvailableLanguages();  // other languages: Lang/<code>.json
			if (langs.size() > 2) {
				ImGui::SameLine();
				std::string cur = cfg.language;
				for (const auto& l : langs) {
					if (l.code == cfg.language) cur = l.name;
				}
				ImGui::SetNextItemWidth(150.0f * ImGui::GetFontSize() / 17.5f);
				if (UI::BeginComboW("##langOther", cur.c_str())) {
					if (ImGui::IsWindowAppearing()) RefreshLanguages();  // new files show from the next frame
					for (const auto& l : langs) {
						if (UI::ComboItem(l.name.c_str(), l.code == cfg.language)) {
							SetUiLanguageCode(l.code);
							Core::ConfigManager::GetSingleton()->FlushIfDirty();
						}
					}
					UI::EndComboW();
				}
			}
		}
		const char* const formats[] = { Tr("As in the language", "Как принято в языке"), Tr("24 hours (14:05)", "24 часа (14:05)"), Tr("AM / PM (2:05 PM)", "AM / PM (2:05 PM)") };
		int               format = cfg.timeFormat;
		ImGui::SetNextItemWidth(230.0f * ImGui::GetFontSize() / 17.5f);
		if (SI::WheelCombo(Tr("The time of day", "Время суток"), &format, formats, 3)) {
			Core::ConfigManager::GetSingleton()->Update([format](Core::PluginConfig& c) { c.timeFormat = format; });
		}
	}

	void SettingsCenter::DrawScale()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		{
			// applied when the slider is let go: the window under the pointer must not change its size meanwhile
			float pct = (scaleEdit_ > 0.0f ? scaleEdit_ : cfg.uiScale) * 100.0f;
			ImGui::SetNextItemWidth(220.0f * ImGui::GetFontSize() / 17.5f);
			if (SI::SliderFloat(Tr("Interface scale", "Масштаб интерфейса"), &pct, 60.0f, 250.0f, "%.0f %%")) scaleEdit_ = std::round(pct / 5.0f) * 0.05f;
			if (scaleEdit_ > 0.0f && !ImGui::IsItemActive()) {
				const float v = std::exchange(scaleEdit_, 0.0f);
				Core::ConfigManager::GetSingleton()->Update([v](Core::PluginConfig& c) { c.uiScale = v; });
				Core::ConfigManager::GetSingleton()->FlushIfDirty();
				OverlayRenderer::GetSingleton()->RequestThemeApply();
			}
			Help(Tr("The text and controls of every Elerium window. The HUD has a size of its own, below. For a 4K screen: 150 - 200 %.",
				"Текст и элементы всех окон Elerium. У HUD свой размер, ниже. Для экрана 4K: 150 - 200 %."));
			float hud = cfg.hudScale * 100.0f;
			ImGui::SetNextItemWidth(230.0f * ImGui::GetFontSize() / 17.5f);
			if (SI::SliderFloat(Tr("HUD size", "Размер HUD"), &hud, 60.0f, 200.0f, "%.0f %%")) {
				const float v = std::round(hud / 5.0f) * 0.05f;
				Core::ConfigManager::GetSingleton()->Update([v](Core::PluginConfig& c) { c.hudScale = v; });
			}
			if (ImGui::IsItemActive()) HUD::HudCanvasRenderer::GetSingleton()->PeekAtGameSize();
			Help(Tr("Bars, gaps, pictures and words of the HUD together, each part of the screen from its own edge. Where two parts would meet, they stop growing. Places in Studio are kept as at 100 %.",
				"Полоски, отступы, картинки и текст HUD вместе, каждая часть экрана от своего края. Где две части упёрлись бы друг в друга, они перестают расти. Места виджетов в Студии хранятся как при 100 %."));
		}
	}

	// ------------------------------------------------------------------ the simple mode
	void SettingsCenter::SetSimple(bool a_on)
	{
		Core::ConfigManager::GetSingleton()->Update([a_on](Core::PluginConfig& c) { c.simpleMode = a_on; });
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
		OpenFirstPage();
	}

	void SettingsCenter::OpenFirstPage()
	{
		SetPage(Core::ConfigManager::GetSingleton()->Get().simpleMode ? SettingsPage::Simple : SettingsPage::Themes);
	}

	void SettingsCenter::DrawElements()
	{
		auto*      engine = HUD::HudLayoutEngine::GetSingleton();
		const auto preset = engine->GetPresetCopy();
		const bool hud = Core::ConfigManager::GetSingleton()->Get().hudEnabled;
		if (!ImGui::BeginTable("##whattoshow", 2, ImGuiTableFlags_SizingStretchSame)) return;
		int row = 0;
		for (const auto& e : ScreenElements()) {
			ImGui::TableNextColumn();
			ImGui::PushID(row++);
			// with Elerium's HUD off the game draws everything: nothing here has an effect
			ImGui::BeginDisabled(!hud);
			bool on = GetScreenState(preset, e) != ScreenState::Hidden;
			// the short name (what is in brackets goes to the tip), whole in the tip when it does not fit
			const std::string full = e.name();
			const std::string brief = full.substr(0, full.find(" ("));
			const float       room = ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x;
			const bool        hit = ImGui::Checkbox(brief.c_str(), &on);
			if ((brief != full || ImGui::CalcTextSize(brief.c_str()).x > room) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", full.c_str());
			if (hit) SetScreenState(e, !on ? ScreenState::Hidden : e.kind ? ScreenState::Elerium : ScreenState::Game);
			ImGui::EndDisabled();
			ImGui::PopID();
		}
		// what only Elerium has: quick slots, effects, the clock...
		for (const auto& w : preset.widgets) {
			if (std::ranges::any_of(ScreenElements(), [&](const ScreenElement& e) { return e.kind && *e.kind == w.kind; })) continue;
			ImGui::TableNextColumn();
			ImGui::PushID(w.id.c_str());
			ImGui::BeginDisabled(!hud);
			bool on = w.enabled;
			if (ImGui::Checkbox(HUD::WidgetLabel(w.label), &on)) {
				engine->WithPresetWrite([id = w.id, on](HUD::HudPreset& p) {
					for (auto& x : p.widgets) {
						if (x.id == id) x.enabled = on;
					}
				});
			}
			ImGui::EndDisabled();
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	void SettingsCenter::DrawSimple(bool a_studio)
	{
		auto*      cm = Core::ConfigManager::GetSingleton();
		const auto cfg = cm->Get();
		ImGui::SeparatorText(Tr("Style", "Стиль"));
		Themes::GetSingleton()->DrawTiles(true);
		ImGui::SeparatorText(Tr("Size", "Размер"));
		DrawScale();
		ImGui::SeparatorText(Tr("What to show", "Что показывать"));
		if (!a_studio) {  // Studio has it on its bar
			bool hud = cfg.hudEnabled;
			if (ImGui::Checkbox(Tr("Elerium's HUD", "HUD Elerium"), &hud)) Core::SessionManager::GetSingleton()->ToggleHudMaster();
			ImGui::SameLine();
			bool menus = cfg.inventoryEnabled;
			if (ImGui::Checkbox(Tr("Elerium's inventory and menus", "Инвентарь и меню Elerium"), &menus)) cm->Update([menus](Core::PluginConfig& c) { c.inventoryEnabled = menus; });
			ImGui::Separator();
		}
		DrawElements();
		if (!a_studio) {
			ImGui::SeparatorText(Tr("Language", "Язык"));
			DrawLanguage();
		}
	}

	void SettingsCenter::DrawGeneral()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		ImGui::SeparatorText(Tr("Language", "Язык"));
		DrawLanguage();
		ImGui::SeparatorText(Tr("Size and style", "Размер и стиль"));
		DrawScale();
		{
			float edge = cfg.hudTextOutline * 100.0f;
			ImGui::SetNextItemWidth(230.0f * ImGui::GetFontSize() / 17.5f);
			if (SI::SliderFloat(Tr("Outline of the HUD's text", "Обводка текста HUD"), &edge, 0.0f, 100.0f, "%.0f %%")) {
				Core::ConfigManager::GetSingleton()->Update([edge](Core::PluginConfig& c) { c.hudTextOutline = edge * 0.01f; });
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("A dark edge around the words, so that they read on snow and sky.", "Тёмный край вокруг букв, чтобы их было видно на снегу и небе."));
		}
		ImGui::AlignTextToFramePadding();
		ImGui::Text("%s:", Tr("Window style", "Стиль окон"));
		SI::Spot::Item(Tr("Window style", "Стиль окон"));
		ImGui::SameLine();
		for (int t = 0; t < 2; ++t) {
			if (t) ImGui::SameLine();
			const bool on = cfg.uiTheme == t;
			if (on) Theme::PushActiveButtonStyle();
			const char* label = t == 0 ? Tr("Hearth (inventory)##thm0", "Очаг (как инвентарь)##thm0") : Tr("Slate (classic)##thm1", "Сланец (классика)##thm1");
			if (ImGui::Button(label) && !on) {
				Core::ConfigManager::GetSingleton()->Update([t](Core::PluginConfig& c) { c.uiTheme = t; });
				Core::ConfigManager::GetSingleton()->FlushIfDirty();
				OverlayRenderer::GetSingleton()->RequestThemeApply();  // from the next frame
			}
			if (on) Theme::PopActiveButtonStyle();
		}
		Help(Tr("The frames and buttons of Studio, the settings and the wizard. The colours of the inventory and the other game windows: Look of the windows.",
			"Рамки и кнопки Студии, настроек и мастера. Цвета инвентаря и других игровых окон: раздел «Вид окон»."));

		ImGui::SeparatorText(Tr("The HUD editor (Studio)", "Редактор HUD (Студия)"));
		bool pauseEdit = cfg.pauseInEditor;
		if (SI::Checkbox(Tr("Pause game while editor is open", "Пауза мира при открытом редакторе"), &pauseEdit)) {
			Core::ConfigManager::GetSingleton()->Update([pauseEdit](Core::PluginConfig& c) { c.pauseInEditor = pauseEdit; });
			if (OverlayRenderer::GetSingleton()->IsEditorOpen()) Core::SessionManager::GetSingleton()->SetGamePaused(pauseEdit);
		}
		bool guides = cfg.showGuides;
		if (SI::Checkbox(Tr("Show magnetic alignment guides", "Показывать линии выравнивания"), &guides)) {
			Core::ConfigManager::GetSingleton()->Update([guides](Core::PluginConfig& c) { c.showGuides = guides; });
		}
		Help(Tr("Lines that show when a dragged widget lines up with another one or the screen's middle.",
			"Линии, которые появляются, когда перетаскиваемый виджет выровнен с другим или с центром экрана."));
		float gridSz = cfg.gridSize;
		ImGui::SetNextItemWidth(180.0f * ImGui::GetFontSize() / 17.5f);
		if (SI::SliderFloat(Tr("Snap Grid Step (px)", "Шаг сетки (px)"), &gridSz, 2.0f, 32.0f, "%.0f px")) {
			Core::ConfigManager::GetSingleton()->Update([gridSz](Core::PluginConfig& c) { c.gridSize = gridSz; });
		}

		ImGui::SeparatorText(Tr("First steps", "Первые шаги"));
		if (SI::Button(Tr("Setup wizard...", "Мастер настройки..."))) {
			Core::QueueMainTask([]() { SetupWizard::GetSingleton()->Open(false); });  // closes this window
		}
		Help(Tr("Language, HUD, inventory, which menus to replace, looting, the look - in one window.",
			"Язык, HUD, инвентарь, какие меню заменять, лут, внешний вид - в одном окне."));
	}

	// ------------------------------------------------------------------ keys
	void SettingsCenter::KeyButton(int a_id, std::uint32_t a_cur, bool a_combo, bool a_canClear, const char* a_unset,
		std::function<void(std::uint32_t)> a_set, float a_width)
	{
		const bool  waiting = capturing_ == a_id;
		std::string lbl;
		if (waiting) lbl = a_combo ? Tr("Press a key or a combo...", "Нажмите клавишу или сочетание...")
		                           : a_canClear ? Tr("Press a key... (Esc: none)", "Нажмите клавишу... (Esc: нет)") : Tr("Press key...", "Нажмите клавишу...");
		else if (a_cur) lbl = a_combo ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(a_cur)) : Utils::KeyCodes::FormatKeyBadge(static_cast<int>(a_cur));
		else lbl = a_unset;
		ImGui::PushID(a_id);
		if (waiting) Theme::PushActiveButtonStyle();
		if (ImGui::Button((lbl + "##key").c_str(), ImVec2(a_width * ImGui::GetFontSize() / 17.5f, 0.0f))) {
			if (waiting) {
				CancelKeyCapture();
			} else {
				CancelKeyCapture();
				capturing_ = a_id;
				HotkeyManager::GetSingleton()->SetCaptureCallback([this, a_combo, a_canClear, a_set](int dx) {
					// a modifier alone: keep waiting for the key it goes with
					if (a_combo && (dx == 0x2A || dx == 0x36 || dx == 0x1D || dx == 0x9D || dx == 0x38 || dx == 0xB8)) return;
					HotkeyManager::GetSingleton()->ClearCaptureCallback();
					capturing_ = -1;
					if (dx < 1 || dx > 0xFFFF) return;
					if (dx == 1 && !a_canClear) return;  // Esc: keep it
					std::uint32_t v = 0;
					if (dx != 1) {
						v = static_cast<std::uint32_t>(dx);
						if (a_combo) {
							if (::GetAsyncKeyState(VK_CONTROL) & 0x8000) v |= Utils::KeyCodes::kModCtrl;
							if (::GetAsyncKeyState(VK_SHIFT) & 0x8000) v |= Utils::KeyCodes::kModShift;
							if (::GetAsyncKeyState(VK_MENU) & 0x8000) v |= Utils::KeyCodes::kModAlt;
						}
					}
					a_set(v);
					Core::ConfigManager::GetSingleton()->FlushIfDirty();
					HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
				});
			}
		}
		if (waiting) Theme::PopActiveButtonStyle();
		ImGui::PopID();
	}

	void SettingsCenter::DrawKeys()
	{
		const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		const float col = 250.0f * ImGui::GetFontSize() / 17.5f;
		auto*       cm = Core::ConfigManager::GetSingleton();
		auto label = [&](const std::string& a_name) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(a_name.c_str());
			SI::Spot::Item(a_name);
			ImGui::SameLine(col);
		};
		const char* none = Tr("not set", "не назначена");

		ImGui::SeparatorText(Tr("Windows", "Окна"));
		label(Tr("Editor Hotkey", "Клавиша редактора"));
		KeyButton(1, cfg.toggleEditorKey, true, false, none, [cm](std::uint32_t v) { cm->Update([v](Core::PluginConfig& c) { c.toggleEditorKey = v; }); });
		Help(Tr("Opens Studio, the HUD editor. Shift + this key shows / hides the HUD.", "Открывает Студию, редактор HUD. Shift + эта клавиша показывает / скрывает HUD."));
		label(Tr("Show / hide the HUD", "Показать / скрыть HUD"));
		KeyButton(2, cfg.toggleHudKey, true, true, none, [cm](std::uint32_t v) { cm->Update([v](Core::PluginConfig& c) { c.toggleHudKey = v; }); });
		label(Tr("Elerium inventory", "Инвентарь Elerium"));
		KeyButton(3, cfg.toggleInventoryKey, true, true, none, [cm](std::uint32_t v) { cm->Update([v](Core::PluginConfig& c) { c.toggleInventoryKey = v; }); });
		Help(Tr("Its own key, besides I / Tab when the vanilla inventory is replaced.", "Своя клавиша, кроме I / Tab, когда ванильный инвентарь заменён."));
		label(Tr("Vanilla menus for a while", "Ванильные меню на время"));
		KeyButton(4, cfg.vanillaMenusKey, true, true, none, [cm](std::uint32_t v) { cm->Update([v](Core::PluginConfig& c) { c.vanillaMenusKey = v; }); });
		Help(Tr("Press: the game's own inventory, magic, containers, trading... open instead of Elerium's, until pressed again (not saved). "
		        "For a mod that only works with the vanilla menu. Elerium's inventory key still opens Elerium's.",
		        "Нажатие: вместо меню Elerium открываются игровые - инвентарь, магия, контейнеры, торговля..., пока не нажать ещё раз (не сохраняется). "
		        "Для мода, который работает только с ванильным меню. Клавиша инвентаря Elerium по-прежнему открывает Elerium."));

		ImGui::SeparatorText(Tr("Outfit and weapon sets", "Комплекты одежды и оружия"));
		for (int i = 0; i < Core::PluginConfig::kLoadoutKeyCount; ++i) {
			static constexpr TrPair kNames[4] = { TrP("Next outfit", "След. комплект одежды"), TrP("Previous outfit", "Пред. комплект одежды"),
				TrP("Next weapons", "След. комплект оружия"), TrP("Previous weapons", "Пред. комплект оружия") };
			const std::string name = i < 4 ? std::string(kNames[i]())
			                         : i < 9 ? std::format("{} {}", Tr("Outfit", "Одежда"), i - 3)
			                                 : std::format("{} {}", Tr("Weapons", "Оружие"), i - 8);
			label(name);
			KeyButton(100 + i, cfg.LoadoutKey(i), true, true, none, [cm, i](std::uint32_t v) { cm->Update([i, v](Core::PluginConfig& c) { c.LoadoutKey(i) = v; }); });
		}

		ImGui::SeparatorText(Tr("Quick slots", "Быстрые слоты"));
		for (int i = 0; i < Core::PluginConfig::kQuickSlots; ++i) {
			label(std::format("{} {}", Tr("Quick slot", "Быстрый слот"), i + 1));
			KeyButton(200 + i, cfg.quickKeys[static_cast<std::size_t>(i)], true, true, none, [cm, i](std::uint32_t v) {
				cm->Update([i, v](Core::PluginConfig& c) {
					if (v) {
						for (auto& q : c.quickKeys) {  // a key works one slot only
							if (q == v) q = 0;
						}
					}
					c.quickKeys[static_cast<std::size_t>(i)] = v;
				});
			});
		}

		ImGui::SeparatorText(Tr("Quick loot", "Быстрый лут"));
		ImGui::TextColored(Theme::kMuted, "%s", Tr("A key or a combo with Ctrl / Shift / Alt. Esc while waiting: the game's key.",
			"Клавиша или сочетание с Ctrl / Shift / Alt. Esc при ожидании: клавиша игры."));
		const auto labels = LootPanel::KeyLabels();
		static constexpr TrPair kLootKeyNames[3] = { TrP("Take", "Взять"), TrP("Take all", "Взять всё"), TrP("Open the window", "Открыть окно") };
		for (int k = 0; k < 3; ++k) {
			const std::uint32_t set = k == 0 ? cfg.lootKeyTake : k == 1 ? cfg.lootKeyTakeAll : cfg.lootKeyOpen;
			label(kLootKeyNames[k]());
			const std::string game = labels[static_cast<std::size_t>(k)] + Tr("  (game)", "  (игры)");
			KeyButton(300 + k, set, true, true, game.c_str(), [cm, k](std::uint32_t v) {
				cm->Update([k, v](Core::PluginConfig& c) { (k == 0 ? c.lootKeyTake : k == 1 ? c.lootKeyTakeAll : c.lootKeyOpen) = v; });
			});
		}
		if (cfg.lootMode != 2) {
			ImGui::TextColored(Theme::kAmber, "%s", Tr("They work with the looting mode \"Elerium quick loot\" (page Menus and looting).",
				"Работают в режиме лута «Быстрый лут Elerium» (раздел «Меню и лут»)."));
		}
	}

	// ------------------------------------------------------------------ menus
	void SettingsCenter::DrawMenus()
	{
		auto cfg = Core::ConfigManager::GetSingleton()->Get();
		bool changed = false;
		auto box = [&](const char* a_label, bool* a_v, const char* a_help = nullptr) {
			changed |= SI::Checkbox(a_label, a_v);
			if (a_help) Help(a_help);
		};
		box(Tr("Elerium's inventory and menus", "Инвентарь и меню Elerium"), &cfg.inventoryEnabled,
			Tr("Off: Elerium leaves every menu of the game alone; its HUD works on its own.", "Выкл: Elerium не трогает ни одно меню игры; HUD работает сам по себе."));
		ImGui::BeginDisabled(!cfg.inventoryEnabled);
		ImGui::SeparatorText(Tr("Items and magic", "Предметы и магия"));
		box(Tr("Inventory (I / Tab)", "Инвентарь (I / Tab)"), &cfg.replaceVanillaInventory);
		ImGui::Indent();
		ImGui::BeginDisabled(!cfg.replaceVanillaInventory);
		box(Tr("A follower's inventory", "Инвентарь спутника"), &cfg.replaceFollowerMenu);
		box(Tr("Gifts", "Подарки"), &cfg.replaceGiftMenu, Tr("Spouse, children, quests.", "Супруг, дети, квесты."));
		ImGui::EndDisabled();
		ImGui::Unindent();
		box(Tr("Magic (P)", "Магия (P)"), &cfg.replaceMagicMenu);
		box(Tr("Favourites (Q)", "Избранное (Q)"), &cfg.replaceFavoritesMenu);
		ImGui::EndDisabled();
		ImGui::SeparatorText(Tr("Looting", "Лут"));
		DrawLoot();
		ImGui::BeginDisabled(!cfg.inventoryEnabled);
		ImGui::SeparatorText(Tr("Other people's things", "Чужие вещи"));
		box(Tr("Containers and bodies", "Контейнеры и трупы"), &cfg.replaceContainerMenu, Tr("The full window when a container is opened; how looting starts is chosen above.", "Полное окно при открытии контейнера; как начинается обыск, выбирается выше."));
		box(Tr("Trading", "Торговля"), &cfg.replaceBarterMenu, Tr("Vanilla prices and rules.", "Ванильные цены и правила."));
		ImGui::Indent();
		ImGui::BeginDisabled(!cfg.replaceBarterMenu);
		box(Tr("Trade as a deal (offer, then confirm)", "Торговля сделкой (предложение, затем подтверждение)"), &cfg.barterDealMode,
			Tr("Off: every double click buys or sells at once.", "Выкл: каждый двойной клик сразу покупает или продаёт."));
		ImGui::EndDisabled();
		ImGui::Unindent();
		box(Tr("Pickpocketing", "Карманная кража"), &cfg.replacePickpocketMenu);
		ImGui::SeparatorText(Tr("Workbenches", "Верстаки"));
		box(Tr("Crafting (forge, tanning, cooking)", "Крафт (кузня, дубильня, готовка)"), &cfg.replaceCraftingMenu);
		box(Tr("Tempering", "Заточка"), &cfg.replaceTemperingMenu, Tr("Grindstone, armour workbench.", "Точильный круг, верстак для брони."));
		box(Tr("Alchemy", "Алхимия"), &cfg.replaceAlchemyMenu,
			Tr("The game mixes underneath, as with tempering.", "Смешивает сама игра под окном, как при заточке."));
		box(Tr("Enchanting (trial)", "Зачарование (проба)"), &cfg.replaceEnchantingMenu,
			Tr("The game enchants underneath, as with tempering. Off by default until it is tried in play.", "Зачаровывает сама игра под окном, как при заточке. Выключено, пока не проверено в игре."));
		box(Tr("Ask again before crafting", "Переспрашивать перед созданием"), &cfg.confirmCrafting,
			Tr("The game's own box after every craft, improvement and potion. Off: it is answered for you; enchanting and learning are asked in Elerium's window.", "Окно самой игры после каждого создания, улучшения и зелья. Выкл: на него отвечается за вас, а о зачаровании и изучении чар спрашивает окно Elerium."));
		box(Tr("Leave benches to hand-crafting mods", "Уступать станки модам ручного крафта"), &cfg.yieldToHandcraftMods,
			Tr("Hearthcooking (cooking pot, oven), Hearthbrew (alchemy lab), Hearthedging (grindstone): where one of them is installed, its bench keeps the vanilla menu and the mod's own scene.",
				"Hearthcooking (котёл, печь), Hearthbrew (алхимический стол), Hearthedging (точильный круг): если такой мод установлен, его станок остаётся ванильным вместе со сценой мода."));
		ImGui::SeparatorText(Tr("Game menus", "Игровые меню"));
		box(Tr("The Tab menu", "Меню Tab"), &cfg.replaceTweenMenu, Tr("Skills, items, journal, map. Its look: page Look of the windows.", "Навыки, предметы, журнал, карта. Его вид: раздел «Вид окон»."));
		box(Tr("Sleep / wait", "Сон / ожидание"), &cfg.replaceSleepWaitMenu, Tr("Its look: page Look of the windows.", "Его вид: раздел «Вид окон»."));
		ImGui::EndDisabled();
		if (changed) {
			const auto c = cfg;
			Core::ConfigManager::GetSingleton()->Update([c](Core::PluginConfig& p) {
				p.inventoryEnabled = c.inventoryEnabled;
				p.replaceVanillaInventory = c.replaceVanillaInventory;
				p.replaceTweenMenu = c.replaceTweenMenu;
				p.replaceSleepWaitMenu = c.replaceSleepWaitMenu;
				p.replaceMagicMenu = c.replaceMagicMenu;
				p.replaceFavoritesMenu = c.replaceFavoritesMenu;
				p.replaceContainerMenu = c.replaceContainerMenu;
				p.replaceBarterMenu = c.replaceBarterMenu;
				p.barterDealMode = c.barterDealMode;
				p.replaceGiftMenu = c.replaceGiftMenu;
				p.replaceFollowerMenu = c.replaceFollowerMenu;
				p.replacePickpocketMenu = c.replacePickpocketMenu;
				p.replaceCraftingMenu = c.replaceCraftingMenu;
				p.replaceTemperingMenu = c.replaceTemperingMenu;
				p.yieldToHandcraftMods = c.yieldToHandcraftMods;
				p.replaceAlchemyMenu = c.replaceAlchemyMenu;
				p.replaceEnchantingMenu = c.replaceEnchantingMenu;
				p.confirmCrafting = c.confirmCrafting;
			});
		}
	}

	// ------------------------------------------------------------------ loot
	void SettingsCenter::DrawLoot()
	{
		auto cfg = Core::ConfigManager::GetSingleton()->Get();
		bool changed = false;
		const char* modes[] = { Tr("Leave as is", "Не трогать"), Tr("Turn QuickLoot off", "Отключить QuickLoot"),
			Tr("Elerium quick loot", "Быстрый лут Elerium"), Tr("Elerium loot window", "Окно лута Elerium") };
		ImGui::SetNextItemWidth(300.0f * ImGui::GetFontSize() / 17.5f);
		changed |= SI::WheelCombo(Tr("Looting##mode", "Лут##mode"), &cfg.lootMode, modes, 4);
		Help(Tr("Leave as is: the game's menu or another looting mod.\nTurn QuickLoot off: the game's menu, QuickLoot asleep.\nElerium quick loot: a small list beside the crosshair; the window by a key.\nElerium loot window: the inventory window with the container.",
			"Не трогать: меню игры или другой мод лута.\nОтключить QuickLoot: меню игры, QuickLoot не работает.\nБыстрый лут Elerium: небольшой список у прицела; окно по клавише.\nОкно лута Elerium: окно инвентаря с контейнером."));
		changed |= SI::Checkbox(Tr("Loot window: container as a separate left pane", "Окно лута: контейнер отдельной панелью слева"), &cfg.lootSplitWindow);
		Help(Tr("The automatic inventory window. In a hand-made layout the container is a tab (Inventory > Layout).",
			"Для автоматического окна инвентаря. В макете контейнер - это вкладка (Инвентарь > Макет)."));
		if (ImGui::SmallButton(Tr("Quick loot keys...", "Клавиши быстрого лута..."))) {
			SetPage(SettingsPage::Keys);
			SI::Spot::Show(Tr("Take", "Взять"));
		}
		if (changed) {
			const auto c = cfg;
			Core::ConfigManager::GetSingleton()->Update([c](Core::PluginConfig& p) {
				p.lootMode = c.lootMode;
				p.lootSplitWindow = c.lootSplitWindow;
			});
		}
	}

	// ------------------------------------------------------------------ the look of the windows
	void SettingsCenter::DrawLook()
	{
		// the search opens the tab it names
		auto tab = [](const char* a_label) {
			const bool open = ImGui::BeginTabItem(a_label, nullptr, SI::Spot::Seeking() && SI::Spot::Is(a_label) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None);
			SI::Spot::Item(a_label);
			return open;
		};
		if (ImGui::BeginTabBar("##setwin")) {
			if (tab(Tr("Window skin", "Скин окна"))) {
				ImGui::PushStyleColor(ImGuiCol_Text, Theme::kMuted);
				ImGui::TextWrapped("%s", Tr("The look of the inventory, magic, crafting, trade and loot windows.", "Вид окон инвентаря, магии, крафта, торговли и лута."));
				ImGui::PopStyleColor();
				{
					const auto   cfg = Core::ConfigManager::GetSingleton()->Get();
					const ImVec2 p = ImGui::GetCursorScreenPos();
					const float  sw = std::min(ImGui::GetContentRegionAvail().x, 360.0f * ImGui::GetFontSize() / 17.5f), sh = std::floor(sw * 0.62f);
					Themes::DrawSample(ImGui::GetWindowDrawList(), p, ImVec2(p.x + sw, p.y + sh), Themes::InUse(), cfg.inventoryPanelOpacity, cfg.inventoryFontScale);
					ImGui::Dummy(ImVec2(sw, sh));
				}
				ImGui::BeginChild("##menuskin", ImVec2(0, 0));
				MenuSkinManager::GetSingleton()->DrawEditor();
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			if (tab(Tr("Look of the Tab menu", "Вид меню Tab"))) {
				ImGui::BeginChild("##tweenmenu", ImVec2(0, 0));
				TweenWindow::GetSingleton()->DrawStudioTab();
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			if (tab(Tr("Look of sleep / wait", "Вид сна / ожидания"))) {
				ImGui::BeginChild("##sleepwait", ImVec2(0, 0));
				SleepWaitWindow::GetSingleton()->DrawStudioTab();
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
	}

	// ------------------------------------------------------------------ performance
	void SettingsCenter::DrawPerf()
	{
		const auto ps = Core::PerfMonitor::GetSingleton()->GetSnapshot();
		ImGui::TextColored(Theme::kGood, "FPS: %.1f (%.2f ms) | Active 3D Bars: %d | Damage Popups: %d", ps.fps, ps.frameTimeMs, ps.activeWorldBars, ps.activeDamagePopups);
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
		ImGui::TextColored(Theme::kMuted, "ImGui Geometry: %d vertices, %d draw commands", ps.lastVtxCount, ps.lastDrawCmdCount);
	}

	// ------------------------------------------------------------------ advanced
	void SettingsCenter::DrawAdvanced()
	{
		if (SI::Header(Tr("Item icons", "Значки предметов"), true)) InventoryWindow::GetSingleton()->DrawSettingsIcons();
		if (SI::Header(Tr("Files", "Файлы"), true)) {
			if (SI::Button(Tr("Reload Custom Textures", "Перезагрузить текстуры (.png/.dds)"))) {
				Core::QueueMainTask([]() { HUD::TextureManager::GetSingleton()->ClearCache(); });  // after this frame is drawn
				Core::SessionManager::GetSingleton()->SetStatusToast(Tr("Texture cache cleared", "Кэш текстур очищен"));
			}
			Help(Tr("Pictures changed on disk while the game runs (Textures, Icons) show without a restart.",
				"Картинки, изменённые на диске во время игры (Textures, Icons), появятся без перезапуска."));
			if (SI::Button(Tr("Save EleriumUI.ini", "Сохранить EleriumUI.ini"))) {
				Core::ConfigManager::GetSingleton()->Save();
				Core::SessionManager::GetSingleton()->SetStatusToast(Tr("Saved EleriumUI.ini", "EleriumUI.ini сохранён"));
			}
			Help(Tr("Settings are saved by themselves; this writes them at once.", "Настройки сохраняются сами; кнопка записывает их сразу."));
		}
		if (SI::Header(Tr("Your files", "Ваши файлы"), true)) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Your presets, skins, layouts and a copy of the settings. An update of the mod, or its removal, does not touch them.",
				"Ваши пресеты, скины, макеты и копия настроек. Обновление или удаление мода их не затрагивает."));
			ImGui::TextUnformatted(FormUtils::PathToUtf8(UserFiles::Root()).c_str());
			ImGui::PopTextWrapPos();
			if (ImGui::Button(Tr("Open this folder", "Открыть эту папку"))) UserFiles::OpenFolder(UserFiles::Root());
		}
		if (SI::Header(Tr("Everything in one file: keep, move, share", "Всё одним файлом: сохранить, перенести, поделиться"))) ShareSet::GetSingleton()->DrawPanel();
		if (SI::Header(Tr("Performance", "Производительность"))) DrawPerf();
		if (SI::Header(Tr("For developers", "Для разработчиков"))) EditorPanels::RenderExternalApiPanel();
	}

	// ------------------------------------------------------------------ reset
	void SettingsCenter::ResetPage(SettingsPage a_p)
	{
		CancelKeyCapture();
		const Core::PluginConfig d{};
		auto*                    cm = Core::ConfigManager::GetSingleton();
		switch (a_p) {
		case SettingsPage::General:
			cm->Update([&d](Core::PluginConfig& c) {
				c.uiTheme = d.uiTheme;
				c.timeFormat = d.timeFormat;
				c.hudTextOutline = d.hudTextOutline;
				c.uiScale = d.uiScale;
				c.hudScale = d.hudScale;
				c.pauseInEditor = d.pauseInEditor;
				c.showGuides = d.showGuides;
				c.gridSize = d.gridSize;
			});
			OverlayRenderer::GetSingleton()->RequestThemeApply();  // may be asked from outside our frame (SKSE Menu Framework)
			break;
		case SettingsPage::Keys:
			cm->Update([&d](Core::PluginConfig& c) {
				c.toggleEditorKey = d.toggleEditorKey;
				c.toggleHudKey = d.toggleHudKey;
				c.toggleInventoryKey = d.toggleInventoryKey;
				c.vanillaMenusKey = d.vanillaMenusKey;
				for (int i = 0; i < Core::PluginConfig::kLoadoutKeyCount; ++i) c.LoadoutKey(i) = d.LoadoutKey(i);
				c.quickKeys = d.quickKeys;
				c.lootKeyTake = d.lootKeyTake;
				c.lootKeyTakeAll = d.lootKeyTakeAll;
				c.lootKeyOpen = d.lootKeyOpen;
			});
			HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
			break;
		case SettingsPage::Menus:
			cm->Update([&d](Core::PluginConfig& c) {
				c.inventoryEnabled = d.inventoryEnabled;
				c.lootMode = d.lootMode;
				c.lootSplitWindow = d.lootSplitWindow;
				c.replaceVanillaInventory = d.replaceVanillaInventory;
				c.replaceTweenMenu = d.replaceTweenMenu;
				c.replaceSleepWaitMenu = d.replaceSleepWaitMenu;
				c.replaceMagicMenu = d.replaceMagicMenu;
				c.replaceFavoritesMenu = d.replaceFavoritesMenu;
				c.replaceContainerMenu = d.replaceContainerMenu;
				c.replaceBarterMenu = d.replaceBarterMenu;
				c.barterDealMode = d.barterDealMode;
				c.replaceGiftMenu = d.replaceGiftMenu;
				c.replaceFollowerMenu = d.replaceFollowerMenu;
				c.replacePickpocketMenu = d.replacePickpocketMenu;
				c.replaceCraftingMenu = d.replaceCraftingMenu;
				c.replaceTemperingMenu = d.replaceTemperingMenu;
				c.yieldToHandcraftMods = d.yieldToHandcraftMods;
				c.replaceAlchemyMenu = d.replaceAlchemyMenu;
				c.replaceEnchantingMenu = d.replaceEnchantingMenu;
				c.confirmCrafting = d.confirmCrafting;
			});
			break;
		case SettingsPage::Inventory:
			InventoryWindow::GetSingleton()->ResetInventorySettings();
			break;
		default:
			break;
		}
		cm->FlushIfDirty();
	}
}
