// Elerium UI's pages in SKSE Menu Framework. Built WITHOUT the precompiled header: the framework's
// header brings an ImGui of its own (its functions are the framework's exports), which clashes with
// the Dear ImGui the rest of the plugin uses. Only plain std types cross to the plugin (SmfBridge.h).

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <cassert>
#include <codecvt>
#include <locale>

#include "UI/SmfBridge.h"

// The framework's ImGui functions carry Dear ImGui's own names (ImGui::Button...): at global scope they
// would be the same symbols as the plugin's ImGui to the linker. Inside a namespace of ours they are
// not. (Its standard headers are already in above, so they are not pulled into the namespace.)
namespace EleriumSmf
{
#define GetModuleHandle GetModuleHandleW  // the framework header passes a wide string
#pragma warning(push, 0)
#include "SKSEMenuFramework.h"
#pragma warning(pop)
#undef GetModuleHandle
}

namespace Elerium::UI::Smf
{
	using namespace EleriumSmf;
	namespace
	{
		using Cfg = Core::PluginConfig;

		bool g_ru = false;  // this frame's language of the pages
		Cfg  g_cfg;         // this frame's settings

		// the pages' own two languages; English unless chosen (the framework's font may lack Cyrillic)
		const char* T(const char* a_en, const char* a_ru) { return g_ru ? a_ru : a_en; }

		const ImVec4 kMuted{ 0.62f, 0.60f, 0.56f, 1.0f };
		const ImVec4 kAccent{ 0.93f, 0.76f, 0.42f, 1.0f };

		void Hint(const char* a_text)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
			ImGui::TextWrapped("%s", a_text);
			ImGui::PopStyleColor();
		}

		void Tip(const char* a_text)
		{
			if (a_text && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", a_text);
		}

		void Begin(const char* a_title)
		{
			g_cfg = Config();
			g_ru = g_cfg.smfRussian;
			ImGui::TextColored(kAccent, "%s", a_title ? a_title : "Elerium UI");
		}

		// a_id keeps the ImGui id the same in both languages
		std::string Id(const char* a_text, const char* a_id) { return std::format("{}###{}", a_text, a_id); }

		// --- one setting each: only that field is written, so nothing another window changed is lost
		void Check(const char* a_id, const char* a_label, bool Cfg::*a_f, const char* a_tip = nullptr, After a_after = After::Nothing)
		{
			bool v = g_cfg.*a_f;
			if (ImGui::Checkbox(Id(a_label, a_id).c_str(), &v)) {
				g_cfg.*a_f = v;
				Change([=](Cfg& c) { c.*a_f = v; }, a_after);
			}
			Tip(a_tip);
		}

		void Slide(const char* a_id, const char* a_label, float Cfg::*a_f, float a_lo, float a_hi, const char* a_fmt, const char* a_tip = nullptr, After a_after = After::Nothing)
		{
			float v = g_cfg.*a_f;
			ImGui::SetNextItemWidth(220.0f);
			if (ImGui::SliderFloat(Id(a_label, a_id).c_str(), &v, a_lo, a_hi, a_fmt)) {
				v = std::clamp(v, a_lo, a_hi);  // a value typed with Ctrl + click may be out of range
				g_cfg.*a_f = v;
				Change([=](Cfg& c) { c.*a_f = v; }, a_after);
			}
			Tip(a_tip);
		}

		bool Combo(const char* a_id, const char* a_label, int& a_v, const std::vector<const char*>& a_items)
		{
			bool        changed = false;
			const char* cur = a_v >= 0 && a_v < static_cast<int>(a_items.size()) ? a_items[static_cast<std::size_t>(a_v)] : "";
			ImGui::SetNextItemWidth(260.0f);
			if (ImGui::BeginCombo(Id(a_label, a_id).c_str(), cur)) {
				for (int i = 0; i < static_cast<int>(a_items.size()); ++i) {
					if (ImGui::Selectable(std::format("{}###{}", a_items[static_cast<std::size_t>(i)], i).c_str(), i == a_v) && i != a_v) {
						a_v = i;
						changed = true;
					}
				}
				ImGui::EndCombo();
			}
			return changed;
		}

		void ComboCfg(const char* a_id, const char* a_label, int Cfg::*a_f, const std::vector<const char*>& a_items)
		{
			int v = g_cfg.*a_f;
			if (Combo(a_id, a_label, v, a_items)) Change([=](Cfg& c) { c.*a_f = v; });
		}

		// a name out of a list; a_first: the entry for "none" (nullptr: there is none). True: a_v is the new one
		bool ComboName(const char* a_id, const char* a_label, std::string& a_v, const std::vector<std::string>& a_items, const char* a_first)
		{
			bool changed = false;
			ImGui::SetNextItemWidth(260.0f);
			if (ImGui::BeginCombo(Id(a_label, a_id).c_str(), a_v.empty() && a_first ? a_first : a_v.c_str())) {
				if (a_first && ImGui::Selectable(Id(a_first, "none").c_str(), a_v.empty()) && !a_v.empty()) {
					a_v.clear();
					changed = true;
				}
				for (const auto& n : a_items) {
					if (ImGui::Selectable(n.c_str(), n == a_v) && n != a_v) {
						a_v = n;
						changed = true;
					}
				}
				ImGui::EndCombo();
			}
			return changed;
		}

		// "Reset this page", asked once more in its place
		void ResetButton(ResetWhat a_what)
		{
			static int s_asked = -1;
			const int  me = static_cast<int>(a_what);
			ImGui::Spacing();
			ImGui::Separator();
			if (s_asked != me) {
				if (ImGui::Button(Id(T("Reset this page", "Сбросить раздел"), "reset").c_str())) s_asked = me;
				return;
			}
			ImGui::TextWrapped("%s", T("Put every setting of this page back to its default?", "Вернуть все настройки раздела к значениям по умолчанию?"));
			if (ImGui::Button(Id(T("Reset", "Сбросить"), "resetyes").c_str())) {
				ResetPage(a_what);
				s_asked = -1;
			}
			ImGui::SameLine();
			if (ImGui::Button(Id(T("Cancel", "Отмена"), "resetno").c_str())) s_asked = -1;
		}

		// ------------------------------------------------------------------ main
		void __stdcall PageMain()
		{
			Begin(nullptr);
			const Info i = GetInfo();
			ImGui::SameLine();
			ImGui::TextDisabled("v%s", i.version.c_str());
			Hint(T("A native HUD, inventory and menus. The pages on the left hold Elerium's settings; what is laid out by mouse (the HUD, layouts, skins) is in Elerium Studio and the inventory.",
				"Нативный HUD, инвентарь и меню. На страницах слева - настройки Elerium; то, что раскладывается мышью (HUD, макеты, скины), - в Elerium Studio и в инвентаре."));

			ImGui::SeparatorText(T("Open", "Открыть"));
			ImGui::BeginDisabled(!i.inGame);
			if (ImGui::Button(std::format("Elerium Studio  ({})###studio", KeyName(g_cfg.toggleEditorKey)).c_str())) OpenStudio();
			ImGui::SameLine();
			if (ImGui::Button(std::format("{}  ({})###inv", T("Inventory", "Инвентарь"), g_cfg.toggleInventoryKey ? KeyName(g_cfg.toggleInventoryKey) : "-").c_str())) OpenInventory();
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::Button(Id(T("Setup wizard", "Мастер настройки"), "wizard").c_str())) OpenSetupWizard();
			Hint(T("Close this menu to use the window that opens.", "Закройте это меню, чтобы работать с открывшимся окном."));

			ImGui::SeparatorText("HUD");
			Check("hud", T("Elerium HUD on", "HUD Elerium включён"), &Cfg::hudEnabled);

			ImGui::SeparatorText("Language / Язык");
			if (ImGui::RadioButton("English###lang_en", !g_ru) && g_ru) Change([](Cfg& c) { c.smfRussian = false; });
			ImGui::SameLine();
			if (ImGui::RadioButton("Русский###lang_ru", g_ru) && !g_ru) Change([](Cfg& c) { c.smfRussian = true; });
			Hint(T("Only these pages. The language of Elerium's own windows: page General.", "Только для этих страниц. Язык окон самого Elerium - на странице General."));
		}

		// ------------------------------------------------------------------ general
		void __stdcall PageGeneral()
		{
			Begin(T("General", "Общее"));
			const Lists lists = GetLists();

			ImGui::SeparatorText(T("Elerium's windows", "Окна Elerium"));
			{
				std::string cur = g_cfg.language.empty() ? "en" : g_cfg.language;
				for (const auto& [code, name] : lists.languages) {
					if (code == cur) cur = name;
				}
				ImGui::SetNextItemWidth(260.0f);
				if (ImGui::BeginCombo(Id(T("Language", "Язык"), "lang").c_str(), cur.c_str())) {
					for (const auto& [code, name] : lists.languages) {
						if (ImGui::Selectable(Id(name.c_str(), code.c_str()).c_str(), code == g_cfg.language)) SetLanguage(code);
					}
					ImGui::EndCombo();
				}
			}
			int theme = g_cfg.uiTheme;
			if (Combo("theme", T("Window style", "Стиль окон"), theme, { T("Hearth (inventory)", "Очаг (как инвентарь)"), T("Slate (classic)", "Сланец (классика)") })) {
				Change([theme](Cfg& c) { c.uiTheme = theme; }, After::Theme);
			}
			Tip(T("The frames and buttons of Studio, the settings and the wizard.", "Рамки и кнопки Студии, настроек и мастера."));

			{
				// applied when the slider is let go
				static float s_edit = 0.0f;
				float        pct = (s_edit > 0.0f ? s_edit : g_cfg.uiScale) * 100.0f;
				ImGui::SetNextItemWidth(260.0f);
				if (ImGui::SliderFloat(Id(T("Interface scale", "Масштаб интерфейса"), "uiscale").c_str(), &pct, 60.0f, 250.0f, "%.0f %%")) s_edit = std::clamp(std::round(pct / 5.0f) * 0.05f, 0.6f, 2.5f);
				if (s_edit > 0.0f && !ImGui::IsItemActive()) {
					const float v = s_edit;
					s_edit = 0.0f;
					Change([v](Cfg& c) { c.uiScale = v; }, After::Theme);
				}
				Tip(T("The text and controls of every Elerium window. For a 4K screen: 150 - 200 %.", "Текст и элементы всех окон Elerium. Для экрана 4K: 150 - 200 %."));
				float hud = g_cfg.hudScale * 100.0f;
				ImGui::SetNextItemWidth(260.0f);
				if (ImGui::SliderFloat(Id(T("HUD size", "Размер HUD"), "hudscale").c_str(), &hud, 60.0f, 200.0f, "%.0f %%")) {
					const float v = std::clamp(std::round(hud / 5.0f) * 0.05f, 0.6f, 2.0f);
					Change([v](Cfg& c) { c.hudScale = v; });
				}
				Tip(T("Bars, gaps, pictures and words of the HUD together. Where there is no room a part of it grows less.", "Полоски, отступы, картинки и текст HUD вместе. Где места нет, часть HUD растёт меньше."));
			}

			Check("simple", T("Simple mode", "Простой режим"), &Cfg::simpleMode);
			Tip(T("Elerium's settings window and Studio show only the main choices. Nothing you have set is lost.", "Окно настроек Elerium и Студия показывают только главное. Ваши настройки не теряются."));

			ImGui::SeparatorText(T("The HUD editor (Studio)", "Редактор HUD (Студия)"));
			Check("pause", T("Pause game while editor is open", "Пауза мира при открытом редакторе"), &Cfg::pauseInEditor);
			Check("guides", T("Show magnetic alignment guides", "Показывать линии выравнивания"), &Cfg::showGuides);
			Slide("grid", T("Snap grid step", "Шаг сетки"), &Cfg::gridSize, 2.0f, 32.0f, "%.0f px");

			ResetButton(ResetWhat::General);
		}

		// ------------------------------------------------------------------ keys
		void KeyRow(int a_id, const std::string& a_label, std::uint32_t a_cur, bool a_canClear, const char* a_unset, const std::function<void(Cfg&, std::uint32_t)>& a_set)
		{
			ImGui::PushID(a_id);
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(a_label.c_str());
			ImGui::SameLine(260.0f);
			const bool        waiting = CapturingKey() == a_id;
			const std::string text = waiting ? std::string(T("Press a key or a combo...", "Нажмите клавишу или сочетание...")) : a_cur ? KeyName(a_cur) : std::string(a_unset);
			if (ImGui::Button((text + "###key").c_str(), ImVec2(250.0f, 0.0f))) {
				if (waiting) CancelKeyCapture();
				else BeginKeyCapture(a_id);
			} else if (waiting) {
				if (std::uint32_t v = 0; PollKeyCapture(v)) Change([&](Cfg& c) { a_set(c, v); }, After::Keys);
			}
			if (a_canClear && a_cur) {
				ImGui::SameLine();
				if (ImGui::Button(Id(T("Clear", "Убрать"), "clear").c_str())) {
					CancelKeyCapture();
					Change([&](Cfg& c) { a_set(c, 0); }, After::Keys);
				}
			}
			ImGui::PopID();
		}

		void __stdcall PageKeys()
		{
			Begin(T("Keys", "Клавиши"));
			Hint(T("Click a key, then press the new one, with Ctrl / Shift / Alt if you like. Click again to leave it as it was. Gamepad buttons: in Elerium's own settings.",
				"Щёлкните клавишу и нажмите новую, можно с Ctrl / Shift / Alt. Ещё щелчок - оставить как было. Кнопки геймпада - в настройках самого Elerium."));
			const char* none = T("not set", "не назначена");

			ImGui::SeparatorText(T("Windows", "Окна"));
			KeyRow(1, T("Elerium Studio (HUD editor)", "Elerium Studio (редактор HUD)"), g_cfg.toggleEditorKey, false, none, [](Cfg& c, std::uint32_t v) { c.toggleEditorKey = v; });
			KeyRow(2, T("Show / hide the HUD", "Показать / скрыть HUD"), g_cfg.toggleHudKey, true, none, [](Cfg& c, std::uint32_t v) { c.toggleHudKey = v; });
			KeyRow(3, T("Elerium inventory", "Инвентарь Elerium"), g_cfg.toggleInventoryKey, true, none, [](Cfg& c, std::uint32_t v) { c.toggleInventoryKey = v; });
			KeyRow(4, T("Vanilla menus for a while", "Ванильные меню на время"), g_cfg.vanillaMenusKey, true, none, [](Cfg& c, std::uint32_t v) { c.vanillaMenusKey = v; });

			ImGui::SeparatorText(T("Quick loot", "Быстрый лут"));
			const char* game = T("the game's key", "клавиша игры");
			KeyRow(300, T("Take", "Взять"), g_cfg.lootKeyTake, true, game, [](Cfg& c, std::uint32_t v) { c.lootKeyTake = v; });
			KeyRow(301, T("Take all", "Взять всё"), g_cfg.lootKeyTakeAll, true, game, [](Cfg& c, std::uint32_t v) { c.lootKeyTakeAll = v; });
			KeyRow(302, T("Open the window", "Открыть окно"), g_cfg.lootKeyOpen, true, game, [](Cfg& c, std::uint32_t v) { c.lootKeyOpen = v; });
			if (g_cfg.lootMode != 2) Hint(T("They work with the looting mode \"Elerium quick loot\" (page Menus and looting).", "Работают в режиме «Быстрый лут Elerium» (страница Menus and looting)."));

			if (ImGui::CollapsingHeader(Id(T("Outfit and weapon sets", "Комплекты одежды и оружия"), "sets").c_str())) {
				for (int i = 0; i < Cfg::kLoadoutKeyCount; ++i) {
					const std::string name = i == 0 ? T("Next outfit", "След. комплект одежды")
					                         : i == 1 ? T("Previous outfit", "Пред. комплект одежды")
					                         : i == 2 ? T("Next weapons", "След. комплект оружия")
					                         : i == 3 ? T("Previous weapons", "Пред. комплект оружия")
					                         : i < 9 ? std::format("{} {}", T("Outfit", "Одежда"), i - 3)
					                                 : std::format("{} {}", T("Weapons", "Оружие"), i - 8);
					KeyRow(100 + i, name, g_cfg.LoadoutKey(i), true, none, [i](Cfg& c, std::uint32_t v) { c.LoadoutKey(i) = v; });
				}
			}
			if (ImGui::CollapsingHeader(Id(T("Quick slots", "Быстрые слоты"), "quick").c_str())) {
				for (int i = 0; i < Cfg::kQuickSlots; ++i) {
					KeyRow(200 + i, std::format("{} {}", T("Quick slot", "Быстрый слот"), i + 1), g_cfg.quickKeys[static_cast<std::size_t>(i)], true, none, [i](Cfg& c, std::uint32_t v) {
						if (v) {
							for (auto& q : c.quickKeys) {  // a key works one slot only
								if (q == v) q = 0;
							}
						}
						c.quickKeys[static_cast<std::size_t>(i)] = v;
					});
				}
			}
			ResetButton(ResetWhat::Keys);
		}

		// ------------------------------------------------------------------ the menus replaced
		void __stdcall PageMenus()
		{
			Begin(T("Menus and looting", "Меню и лут"));
			Hint(T("A menu turned off here opens as the game's own (or another mod's) from the next time it opens.",
				"Выключенное здесь меню со следующего открытия будет игровым (или другого мода)."));
			Check("invon", T("Elerium's inventory and menus", "Инвентарь и меню Elerium"), &Cfg::inventoryEnabled,
				T("Off: Elerium leaves every menu of the game alone; its HUD works on its own.", "Выкл: Elerium не трогает ни одно меню игры; HUD работает сам по себе."));
			ImGui::BeginDisabled(!g_cfg.inventoryEnabled);
			ImGui::SeparatorText(T("Items and magic", "Предметы и магия"));
			Check("inv", T("Inventory (I, Tab - Items)", "Инвентарь (I, Tab - Предметы)"), &Cfg::replaceVanillaInventory);
			ImGui::Indent();
			ImGui::BeginDisabled(!g_cfg.replaceVanillaInventory);
			Check("follower", T("A follower's inventory", "Инвентарь спутника"), &Cfg::replaceFollowerMenu);
			Check("gift", T("Gifts", "Подарки"), &Cfg::replaceGiftMenu);
			ImGui::EndDisabled();
			ImGui::Unindent();
			Check("magic", T("Magic", "Магия"), &Cfg::replaceMagicMenu);
			Check("fav", T("Favourites (Q)", "Избранное (Q)"), &Cfg::replaceFavoritesMenu);

			ImGui::EndDisabled();
			ImGui::SeparatorText(T("Looting", "Лут"));
			const char* modes[4] = { T("Leave as is (the game's menu or another looting mod)", "Не трогать (меню игры или другой мод лута)"),
				T("Turn QuickLoot off (the game's menu)", "Отключить QuickLoot (меню игры)"),
				T("Elerium quick loot (a list beside the crosshair)", "Быстрый лут Elerium (список у прицела)"),
				T("Elerium loot window (the inventory window with the container)", "Окно лута Elerium (окно инвентаря с контейнером)") };
			for (int i = 0; i < 4; ++i) {
				if (ImGui::RadioButton(std::format("{}###loot{}", modes[i], i).c_str(), g_cfg.lootMode == i) && g_cfg.lootMode != i) {
					Change([i](Cfg& c) { c.lootMode = i; }, After::Loot);
				}
			}
			ImGui::Spacing();
			Check("split", T("Loot window: container as a separate left pane", "Окно лута: контейнер отдельной панелью слева"), &Cfg::lootSplitWindow,
				T("For the automatic inventory window; in a hand-made layout the container is a tab.", "Для автоматического окна инвентаря; в макете контейнер - это вкладка."));
			ImGui::BeginDisabled(!g_cfg.inventoryEnabled);
			ImGui::SeparatorText(T("Other people's things", "Чужие вещи"));
			Check("cont", T("Containers and bodies", "Контейнеры и тела"), &Cfg::replaceContainerMenu);
			Check("barter", T("Trade", "Торговля"), &Cfg::replaceBarterMenu);
			ImGui::Indent();
			ImGui::BeginDisabled(!g_cfg.replaceBarterMenu);
			Check("deal", T("Trade as a deal (offer, then confirm)", "Торговля сделкой (предложение, затем подтверждение)"), &Cfg::barterDealMode,
				T("Off: every double click buys or sells at once.", "Выкл: каждый двойной клик сразу покупает или продаёт."));
			ImGui::EndDisabled();
			ImGui::Unindent();
			Check("pick", T("Pickpocketing", "Карманная кража"), &Cfg::replacePickpocketMenu);

			ImGui::SeparatorText(T("Workbenches", "Верстаки"));
			Check("craft", T("Crafting (forge, tanning, cooking)", "Крафт (кузня, дубильня, готовка)"), &Cfg::replaceCraftingMenu);
			Check("temper", T("Tempering", "Заточка"), &Cfg::replaceTemperingMenu);
			Check("alch", T("Alchemy", "Алхимия"), &Cfg::replaceAlchemyMenu);
			Check("ench", T("Enchanting (trial)", "Зачарование (проба)"), &Cfg::replaceEnchantingMenu);
			Check("yield", T("Leave benches to hand-crafting mods", "Уступать станки модам ручного крафта"), &Cfg::yieldToHandcraftMods,
				T("Hearthcooking, Hearthbrew, Hearthedging: where one is installed, its bench stays vanilla.", "Hearthcooking, Hearthbrew, Hearthedging: если мод установлен, его станок остаётся ванильным."));

			ImGui::SeparatorText(T("Game menus", "Игровые меню"));
			Check("tween", T("The Tab menu", "Меню Tab"), &Cfg::replaceTweenMenu);
			Check("sleep", T("Sleep / wait", "Сон / ожидание"), &Cfg::replaceSleepWaitMenu);
			ImGui::EndDisabled();
			ResetButton(ResetWhat::Menus);
		}

		// ------------------------------------------------------------------ inventory
		void __stdcall PageInventory()
		{
			Begin(T("Inventory", "Инвентарь"));
			const Lists lists = GetLists();

			ImGui::SeparatorText(T("The window", "Окно"));
			std::string layout = g_cfg.inventoryLayout;
			if (ComboName("layout", T("Layout", "Макет"), layout, lists.layouts, T("Automatic", "Автоматический"))) {
				g_cfg.inventoryLayout = layout;
				Change([layout](Cfg& c) { c.inventoryLayout = layout; }, After::Layout);
			}
			Tip(T("Layouts are edited by mouse over the open inventory (its gear button).", "Макеты редактируются мышью прямо в открытом инвентаре (кнопка-шестерёнка)."));
			if (g_cfg.inventoryLayout.empty()) {  // a hand-made layout has these inside itself
				ComboCfg("side", T("Position", "Положение"), &Cfg::inventoryPanelSide, { T("Right", "Справа"), T("Centre", "По центру"), T("Left", "Слева") });
				ComboCfg("bag", T("The bag", "Сумка"), &Cfg::inventoryBagLayout,
					{ T("Below the character", "Под персонажем"), T("A column on the right", "Колонкой справа"), T("A column on the left", "Колонкой слева") });
				Slide("height", T("Height", "Высота"), &Cfg::inventoryPanelHeight, 0.6f, 1.0f, "%.2f");
				Slide("width", T("Width", "Ширина"), &Cfg::inventoryPanelWidth, 0.7f, 1.4f, "x%.2f");
				Slide("pane", T("Loot / magic pane", "Панель лута / магии"), &Cfg::inventorySidePane, 0.18f, 0.40f, "%.2f");
			}
			Slide("opacity", T("Background opacity", "Непрозрачность фона"), &Cfg::inventoryPanelOpacity, 0.3f, 1.0f, "%.2f");
			Slide("font", T("Text size", "Размер текста"), &Cfg::inventoryFontScale, 0.8f, 1.3f, "x%.2f");
			Slide("dim", T("Darken the world beside the window", "Затемнение мира рядом с окном"), &Cfg::inventoryWorldDimAround, 0.0f, 1.0f, "%.2f");
			if (ImGui::Button(Id(T("Default cell sizes", "Размеры ячеек по умолчанию"), "cells").c_str())) ResetCellSizes();
			Tip(T("Cells are resized in the inventory: Ctrl + the wheel over a grid.", "Размер ячеек меняется в инвентаре: Ctrl + колесо над сеткой."));

			ImGui::SeparatorText(T("The character in the middle", "Персонаж в центре"));
			Check("char", T("Show my character in the middle", "Показывать персонажа в центре"), &Cfg::inventoryShowCharacter,
				T("Applies the next time the inventory opens", "Применится при следующем открытии"));
			Check("anim", T("Animate the character while paused", "Анимировать персонажа на паузе"), &Cfg::inventoryAnimateCharacter);
			Check("rebuild", T("Rebuild the character after changing clothes", "Перестраивать модель после переодевания"), &Cfg::inventoryRefreshModel);
			Slide("chardim", T("Darken the world behind the character", "Затемнение мира за персонажем"), &Cfg::inventoryWorldDim, 0.0f, 1.0f, "%.2f");
			Slide("light", T("Light on the character", "Подсветка персонажа"), &Cfg::inventoryCharLight, 0.0f, 3.0f, "%.2f", T("0 = off", "0 = выключено"));
			Check("lightauto", T("Light only when it's dark", "Подсветка только в темноте"), &Cfg::inventoryCharLightAuto);
			Check("preview", T("Live rotating 3D preview", "Живой вращающийся 3D-просмотр"), &Cfg::inventoryLivePreview);

			ImGui::SeparatorText(T("Bag and quick slots", "Сумка и быстрые слоты"));
			Check("worn", T("Keep equipped items in the bag", "Оставлять надетое в сумке"), &Cfg::inventoryShowWornInBag);
			Check("new", T("Mark new items", "Отмечать новые предметы"), &Cfg::inventoryShowNew);
			Check("hold", T("Quick slots hold the whole stack", "Быстрые слоты забирают всю пачку"), &Cfg::quickSlotsHoldItems,
				T("On: a stack put on a quick slot leaves the bag. Off: the slot only points at it.", "Вкл: пачка на быстром слоте уходит из сумки. Выкл: слот только указывает на неё."), After::Bag);

			ImGui::SeparatorText(T("Icons", "Значки"));
			Check("icons3d", T("Real 3D item icons", "Настоящие 3D-значки предметов"), &Cfg::inventory3DIcons);
			{
				int v = g_cfg.inventoryIconSize;
				ImGui::SetNextItemWidth(220.0f);
				if (ImGui::SliderInt(Id(T("Icon resolution", "Разрешение значков"), "iconsize").c_str(), &v, 64, 256)) {
					v = std::clamp(v, 64, 256);
					Change([v](Cfg& c) { c.inventoryIconSize = v; }, After::Icons);
				}
			}
			Check("even", T("Even out icon brightness", "Выравнивать яркость значков"), &Cfg::inventoryIconNormalize,
				T("Re-capture the icons to apply it to the ones already made.", "Чтобы применить к готовым значкам - перерисуйте их."), After::Icons);
			ImGui::BeginDisabled(!g_cfg.inventoryIconNormalize);
			Slide("bright", T("Icon brightness", "Яркость значков"), &Cfg::inventoryIconBrightness, 0.05f, 0.8f, "%.2f", nullptr, After::Icons);
			ImGui::EndDisabled();
			ResetButton(ResetWhat::Inventory);
		}

		// ------------------------------------------------------------------ the game's HUD, other mods' HUD
		void __stdcall PageHud()
		{
			Begin(T("HUD on the screen", "HUD на экране"));
			Hint(T("Each thing on the screen is drawn by Elerium, by the game, or not at all. No file of the game is changed; the choice is kept in the HUD preset.",
				"Каждую вещь на экране рисует Elerium, игра или никто. Файлы игры не меняются; выбор хранится в пресете HUD."));
			{
				// the page just opened: look at what is on the HUD now
				static double s_last = -10.0;
				const double  now = ImGui::GetTime();
				if (now - s_last > 1.0) FindOtherHuds();
				s_last = now;
			}
			const HudState hud = GetHud();
			if (!g_cfg.hudEnabled) {
				ImGui::TextColored(kAccent, "%s", T("Elerium's HUD is off (page Elerium UI): nothing is hidden or moved while it is.", "HUD Elerium выключен (страница Elerium UI): пока это так, ничего не скрывается и не сдвигается."));
			}

			if (ImGui::Button(Id(T("All from Elerium", "Всё от Elerium"), "allours").c_str())) SetAllElements(0);
			ImGui::SameLine();
			if (ImGui::Button(Id(T("All from the game", "Всё от игры"), "allgame").c_str())) SetAllElements(1);
			// the order of ScreenElements() (ScreenElements.cpp)
			const char* names[kElementCount] = { T("Health", "Здоровье"), T("Magicka", "Магия"), T("Stamina", "Запас сил"), T("Compass", "Компас"), T("Shout cooldown", "Откат крика"),
				T("Stealth eye", "Глаз скрытности"), T("The enemy's health", "Здоровье врага"), T("Weapon charge", "Заряд оружия"), T("Notifications", "Уведомления"),
				T("Skill and level progress", "Прогресс навыка и уровня"), T("Crosshair", "Прицел"), T("The activate prompt (\"E  Take ...\")", "Подсказка у прицела («E  Взять ...»)"),
				T("Subtitles", "Субтитры"), T("Quest updates", "Сообщения о заданиях"), T("Location names", "Названия локаций"), T("Arrow count", "Счётчик стрел"),
				T("The floating quest marker", "Маркер задания над целью"), T("Tutorial hints", "Обучающие подсказки") };
			bool both = false;
			for (int i = 0; i < kElementCount; ++i) {
				const auto& e = hud.elements[static_cast<std::size_t>(i)];
				ImGui::PushID(i);
				both |= e.state == 3;
				ImGui::AlignTextToFramePadding();
				if (e.state == 3) ImGui::TextColored(kAccent, "%s", names[i]);
				else ImGui::TextUnformatted(names[i]);
				ImGui::SameLine(300.0f);
				if (e.canElerium) {
					if (ImGui::RadioButton("Elerium###0", e.state == 0 || e.state == 3) && e.state != 0) SetElement(i, 0);
				}
				ImGui::SameLine(410.0f);
				if (ImGui::RadioButton(Id(e.canElerium ? T("Game", "Игра") : T("Shown", "Виден"), "1").c_str(), e.state == 1 || e.state == 3) && e.state != 1) SetElement(i, 1);
				ImGui::SameLine(510.0f);
				if (ImGui::RadioButton(Id(T("Hidden", "Скрыт"), "2").c_str(), e.state == 2) && e.state != 2) SetElement(i, 2);
				ImGui::PopID();
			}
			if (both) ImGui::TextColored(kAccent, "%s", T("Highlighted: drawn twice, by Elerium and by the game. Choose one of them.", "Выделенные рисуются дважды: и Elerium, и игрой. Выберите что-то одно."));

			ImGui::SeparatorText(T("Other mods' HUD elements", "Элементы HUD других модов"));
			if (ImGui::Button(Id(T("Find", "Найти"), "find").c_str())) FindOtherHuds();
			Tip(T("SkyUI widgets and HUD menus of other mods. Load a game first.", "Виджеты SkyUI и HUD-меню других модов. Сначала загрузите игру."));
			if (hud.others.empty()) {
				ImGui::SameLine();
				ImGui::TextDisabled("%s", T("(nothing found yet)", "(пока ничего не найдено)"));
			} else {
				const auto hidden = std::ranges::count_if(hud.others, [](const OtherHud& o) { return o.hidden; });
				bool       all = hidden > 0 && std::ranges::all_of(hud.others, [](const OtherHud& o) { return o.hidden || o.working; });
				ImGui::SameLine();
				if (ImGui::Checkbox(Id(T("Hide all of them", "Скрыть все сразу"), "all").c_str(), &all)) SetAllOthersHidden(all);
				ImGui::SameLine();
				ImGui::TextDisabled("%d / %d", static_cast<int>(hidden), static_cast<int>(hud.others.size()));
				static std::unordered_set<std::string> s_open;
				for (std::size_t i = 0; i < hud.others.size(); ++i) {
					const auto& o = hud.others[i];
					ImGui::PushID(static_cast<int>(i));
					bool open = s_open.contains(o.key);
					if (ImGui::ArrowButton("place", open ? ImGuiDir_Down : ImGuiDir_Right)) {
						open = !open;
						if (open) s_open.insert(o.key);
						else s_open.erase(o.key);
					}
					Tip(T("Place and size (easier by mouse in Elerium Studio)", "Место и размер (удобнее мышью в Elerium Studio)"));
					ImGui::SameLine();
					bool hide = o.hidden;
					if (ImGui::Checkbox(std::format("{} {}###hide", T("Hide", "Скрыть"), o.label).c_str(), &hide)) SetOtherHidden(o.key, hide);
					if (o.working) {
						ImGui::SameLine();
						ImGui::TextDisabled("(!)");
						Tip(T("A menu or a prompt one works with: hidden, it can't be used. \"Hide all of them\" leaves it alone.", "Рабочее меню или подсказка: скрытым пользоваться нельзя. «Скрыть все сразу» его не трогает."));
					}
					if (open) {
						float x = o.x, y = o.y, s = o.scale;
						bool  c = false;
						ImGui::Indent();
						ImGui::SetNextItemWidth(130.0f);
						c |= ImGui::SliderFloat("X###x", &x, -0.5f, 0.5f, "%.3f");
						ImGui::SameLine();
						ImGui::SetNextItemWidth(130.0f);
						c |= ImGui::SliderFloat("Y###y", &y, -0.5f, 0.5f, "%.3f");
						ImGui::SameLine();
						ImGui::SetNextItemWidth(130.0f);
						c |= ImGui::SliderFloat(Id(T("Scale", "Масштаб"), "s").c_str(), &s, 0.3f, 2.5f, "x%.2f");
						if (c) SetOtherPlace(o.key, std::clamp(x, -0.5f, 0.5f), std::clamp(y, -0.5f, 0.5f), std::clamp(s, 0.3f, 2.5f));
						if (o.moved) {
							ImGui::SameLine();
							if (ImGui::Button(Id(T("Reset", "Сброс"), "r").c_str())) ResetOtherPlace(o.key);
						}
						ImGui::Unindent();
					}
					ImGui::PopID();
				}
			}
		}

		// ------------------------------------------------------------------ the look of the windows
		void __stdcall PageLook()
		{
			Begin(T("Look of the windows", "Вид окон"));
			Hint(T("Which skin is used, and where the Tab menu and the sleep / wait panel stand. The skins' colours and the Tab menu's entries are edited in Elerium Studio, with a preview.",
				"Какой скин используется и где стоят меню Tab и панель сна / ожидания. Цвета скинов и пункты меню Tab правятся в Elerium Studio, с предпросмотром."));
			const Lists lists = GetLists();
			ImGui::SeparatorText(T("Skins", "Скины"));
			std::string skin = g_cfg.menuSkin;
			if (ComboName("skin", T("Inventory, magic, crafting, trade", "Инвентарь, магия, крафт, торговля"), skin, lists.skins, nullptr)) SetWindowSkin(skin);
			std::string tweenSkin = g_cfg.tweenSkin;
			if (ComboName("tskin", T("The Tab menu, sleep / wait", "Меню Tab, сон / ожидание"), tweenSkin, lists.skins, T("As the windows", "Как у окон"))) SetTweenSkin(tweenSkin);

			auto slider = [](const char* a_id, const char* a_label, float& a_v, float a_lo, float a_hi, const char* a_fmt) {
				ImGui::SetNextItemWidth(220.0f);
				if (!ImGui::SliderFloat(Id(a_label, a_id).c_str(), &a_v, a_lo, a_hi, a_fmt)) return false;
				a_v = std::clamp(a_v, a_lo, a_hi);
				return true;
			};
			{
				ImGui::SeparatorText(T("The Tab menu", "Меню Tab"));
				ImGui::PushID("tween");
				TweenPlace p = GetTween();
				bool       c = Combo("style", T("Style", "Стиль"), p.style, { T("Cross", "Крест"), T("Column", "Колонка") });
				c |= slider("scale", T("Scale", "Масштаб"), p.scale, 0.5f, 2.0f, "%.2f");
				c |= slider("spread", T("Spread", "Разнос табличек"), p.spread, 0.5f, 1.8f, "%.2f");
				c |= slider("x", T("Shift X", "Сдвиг X"), p.x, -0.45f, 0.45f, "%.3f");
				c |= slider("y", T("Shift Y", "Сдвиг Y"), p.y, -0.45f, 0.45f, "%.3f");
				if (ImGui::Button(Id(T("Default place", "Место по умолчанию"), "def").c_str())) {
					p = TweenPlace{};
					c = true;
				}
				if (c) SetTween(p);
				ImGui::PopID();
			}
			{
				ImGui::SeparatorText(T("Sleep / wait", "Сон / ожидание"));
				ImGui::PushID("sleep");
				SleepPlace p = GetSleep();
				bool       c = Combo("style", T("Style", "Стиль"), p.style,
						  { T("Band", "Полоса"), T("Dial, 24 hours", "Циферблат 24 ч"), T("Dial, 12 hours", "Циферблат 12 ч"), T("Compact box", "Компактное окно") });
				c |= slider("scale", T("Scale", "Масштаб"), p.scale, 0.5f, 2.0f, "%.2f");
				c |= slider("x", T("Shift X", "Сдвиг X"), p.x, -0.45f, 0.45f, "%.3f");
				c |= slider("y", T("Shift Y", "Сдвиг Y"), p.y, -0.45f, 0.45f, "%.3f");
				c |= ImGui::Checkbox(Id(T("Date and time on top", "Дата и время сверху"), "date").c_str(), &p.showDate);
				c |= ImGui::Checkbox(Id(T("The hour it ends", "Во сколько закончится"), "end").c_str(), &p.showEnd);
				c |= ImGui::Checkbox(Id(T("Quick choices (1, 4, 8, 24, till morning, till evening)", "Быстрый выбор (1, 4, 8, 24, до утра, до вечера)"), "quick").c_str(), &p.showQuick);
				ImGui::BeginDisabled(p.style != 1 && p.style != 2);
				c |= ImGui::Checkbox(Id(T("Dial: day and night on the face (24 hours)", "Циферблат: день и ночь на нём (24 ч)"), "day").c_str(), &p.dayNight);
				c |= ImGui::Checkbox(Id(T("Dial: every hour numbered", "Циферблат: цифры у каждого часа"), "nums").c_str(), &p.allNumbers);
				ImGui::EndDisabled();
				c |= Combo("time", T("Time", "Время"), p.timeFormat, { T("By the UI language", "По языку интерфейса"), T("24 hours (14:00)", "24 часа (14:00)"), T("12 hours (2:00 PM)", "12 часов (2:00 PM)") });
				if (ImGui::Button(Id(T("Default layout", "Раскладка по умолчанию"), "def").c_str())) {
					p = SleepPlace{};
					c = true;
				}
				if (c) SetSleep(p);
				ImGui::PopID();
			}
		}

		// ------------------------------------------------------------------ advanced
		void __stdcall PageAdvanced()
		{
			Begin(T("Advanced", "Дополнительно"));
			ImGui::SeparatorText(T("Item icons", "Значки предметов"));
			Check("prewarm", T("Icons for nearby items in the background", "Фоновые значки для предметов вокруг"), &Cfg::inventoryIconPrewarm);
			ImGui::BeginDisabled(!GetInfo().inGame);
			if (ImGui::Button(Id(T("Render icons for the whole inventory", "Отрендерить значки всего инвентаря"), "renderbag").c_str())) RenderBagIcons();
			ImGui::EndDisabled();
			if (ImGui::Button(Id(T("Re-capture all icons (after retexture mods)", "Перерисовать все значки (после смены текстур)"), "recapture").c_str())) RecaptureIcons();
			Tip(T("The icons made so far are deleted and made again as they are needed.", "Готовые значки удаляются и создаются заново по мере надобности."));
			ImGui::SeparatorText(T("Files", "Файлы"));
			if (ImGui::Button(Id(T("Your files: open the folder", "Ваши файлы: открыть папку"), "myfiles").c_str())) OpenMyFiles();
			Tip(T("Your presets, skins, layouts and a copy of the settings. An update of the mod, or its removal, does not touch them.",
				"Ваши пресеты, скины, макеты и копия настроек. Обновление или удаление мода их не затрагивает."));
			if (ImGui::Button(Id(T("Reload custom textures", "Перезагрузить текстуры"), "tex").c_str())) ReloadTextures();
			Tip(T("Pictures changed on disk while the game runs (Textures, Icons) show without a restart.",
				"Картинки, изменённые на диске во время игры (Textures, Icons), появятся без перезапуска."));
			ImGui::SameLine();
			if (ImGui::Button(Id(T("Save EleriumUI.ini", "Сохранить EleriumUI.ini"), "save").c_str())) SaveNow();
			Tip(T("Settings are saved by themselves; this writes them at once.", "Настройки сохраняются сами; кнопка записывает их сразу."));
			ImGui::SeparatorText(T("Performance", "Производительность"));
			const Perf p = GetPerf();
			ImGui::Text("FPS: %.1f (%.2f ms)", p.fps, p.frameMs);
			ImGui::Separator();
			auto row = [](const char* a_name, std::uint64_t a_us) {
				ImGui::TextUnformatted(a_name);
				ImGui::SameLine(330.0f);
				ImGui::Text("%.3f ms", static_cast<double>(a_us) / 1000.0);
			};
			row(T("Elerium in a frame, all", "Elerium за кадр, всего"), p.totalUs);
			row(T("Reading the game (telemetry, combat)", "Чтение игры (телеметрия, бой)"), p.telemetryUs);
			row(T("In the world (bars, damage)", "В мире (шкалы, урон)"), p.worldUs);
			row(T("HUD widgets", "Виджеты HUD"), p.hudUs);
			row(T("Studio / inventory (while open)", "Студия / инвентарь (пока открыты)"), p.editorUs);
			row(T("Drawing (DX11)", "Отрисовка (DX11)"), p.drawUs);
			row(T("Queued tasks, per second", "Задачи в очереди, за секунду"), p.tasksUsPerSec);
		}
	}

	bool Register()
	{
		if (!::GetModuleHandleW(L"SKSEMenuFramework.dll") || !menuFramework) return false;
		SKSEMenuFramework::SetSection("Elerium UI");
		SKSEMenuFramework::AddSectionItem("Elerium UI", PageMain);
		SKSEMenuFramework::AddSectionItem("General", PageGeneral);
		SKSEMenuFramework::AddSectionItem("Inventory", PageInventory);
		SKSEMenuFramework::AddSectionItem("Menus and looting", PageMenus);
		SKSEMenuFramework::AddSectionItem("Look of the windows", PageLook);
		SKSEMenuFramework::AddSectionItem("Keys", PageKeys);
		SKSEMenuFramework::AddSectionItem("HUD on the screen", PageHud);
		SKSEMenuFramework::AddSectionItem("Advanced", PageAdvanced);
		return true;
	}
}
