#pragma once

// The look of the Elerium windows (inventory, magic, crafting, tempering, trade, loot), as the HUD
// has its skins: one JSON file per skin in Data/SKSE/Plugins/EleriumUI/MenuSkins. Every field is
// listed once (ELUI_MENU_SKIN_FIELDS) - the struct, the JSON and the editor are made from that list,
// so a new field is a single line. The defaults are the "Hearth" look the windows always had.

namespace Elerium::UI
{
	// X(group, name, type, default..., ru label, en label)
	// type C = colour (r, g, b, a in 0..1), F = float (value, min, max), B = bool (value)
#define ELUI_MENU_SKIN_FIELDS(C, F, B)                                                                                                          \
	/* panel */                                                                                                                                  \
	C(panel, panelBg, 0.051f, 0.047f, 0.043f, 1.00f, "Фон панели", "Panel background")                                                           \
	C(panel, paneBg, 0.030f, 0.028f, 0.026f, 0.90f, "Фон списков", "List background")                                                            \
	C(panel, frame, 0.470f, 0.400f, 0.300f, 1.00f, "Рамка панели", "Panel frame")                                                                \
	C(panel, popupTop, 0.094f, 0.086f, 0.078f, 0.99f, "Окно-подсказка: верх", "Popup: top")                                                       \
	C(panel, popupBottom, 0.039f, 0.035f, 0.035f, 0.99f, "Окно-подсказка: низ", "Popup: bottom")                                                  \
	C(panel, stageTop, 0.118f, 0.106f, 0.094f, 1.00f, "Сцена персонажа: верх", "Character stage: top")                                           \
	C(panel, stageBottom, 0.039f, 0.035f, 0.035f, 1.00f, "Сцена персонажа: низ", "Character stage: bottom")                                      \
	C(panel, worldDim, 0.031f, 0.027f, 0.027f, 1.00f, "Затемнение мира: у панели", "World dim: near the panel")                                  \
	C(panel, worldDimFar, 0.078f, 0.067f, 0.059f, 1.00f, "Затемнение мира: вдали", "World dim: far")                                             \
	/* text */                                                                                                                                   \
	C(text, gold, 0.930f, 0.760f, 0.420f, 1.00f, "Акцент (золото)", "Accent (gold)")                                                             \
	C(text, title, 0.960f, 0.930f, 0.860f, 1.00f, "Заголовки", "Titles")                                                                          \
	C(text, label, 0.843f, 0.824f, 0.784f, 1.00f, "Подписи", "Labels")                                                                            \
	C(text, effect, 0.850f, 0.880f, 0.920f, 1.00f, "Текст эффекта", "Effect text")                                                                \
	C(text, desc, 0.780f, 0.750f, 0.680f, 1.00f, "Описание", "Description")                                                                       \
	C(text, good, 0.450f, 0.850f, 0.500f, 1.00f, "Хорошо / хватает", "Good / enough")                                                             \
	C(text, bad, 0.950f, 0.360f, 0.320f, 1.00f, "Плохо / не хватает", "Bad / short")                                                              \
	C(text, magicka, 0.350f, 0.580f, 1.000f, 1.00f, "Магия", "Magicka")                                                                           \
	/* item marks */                                                                                                                             \
	C(marks, enchanted, 0.360f, 0.620f, 1.000f, 1.00f, "Зачарованное", "Enchanted")                                                              \
	C(marks, quest, 1.000f, 0.780f, 0.300f, 1.00f, "Квестовое", "Quest item")                                                                     \
	C(marks, stolen, 0.950f, 0.320f, 0.300f, 1.00f, "Краденое", "Stolen")                                                                         \
	C(marks, worn, 0.360f, 0.880f, 0.520f, 1.00f, "Надето", "Worn")                                                                               \
	C(marks, canDrop, 0.950f, 0.780f, 0.360f, 1.00f, "Подсветка «можно положить»", "Highlight: can go here")                                    \
	/* bag cells */                                                                                                                              \
	C(cells, cellTop, 0.118f, 0.110f, 0.102f, 1.00f, "Ячейка: верх", "Cell: top")                                                                \
	C(cells, cellTopHover, 0.173f, 0.157f, 0.141f, 1.00f, "Ячейка: верх при наведении", "Cell: top, hovered")                                   \
	C(cells, cellBottom, 0.051f, 0.047f, 0.043f, 1.00f, "Ячейка: низ", "Cell: bottom")                                                           \
	C(cells, cellEdge, 0.227f, 0.204f, 0.176f, 1.00f, "Ячейка: рамка", "Cell: edge")                                                             \
	C(cells, cellEdgeHover, 0.588f, 0.502f, 0.361f, 1.00f, "Ячейка: рамка при наведении", "Cell: edge, hovered")                                \
	C(cells, questTop, 0.549f, 0.424f, 0.165f, 1.00f, "Квестовая: верх", "Quest item: top")                                                          \
	C(cells, questBottom, 0.243f, 0.180f, 0.063f, 1.00f, "Квестовая: низ", "Quest item: bottom")                                                     \
	C(cells, questEdge, 0.902f, 0.745f, 0.353f, 1.00f, "Квестовая: рамка", "Quest item: edge")                                                       \
	C(cells, magicTop, 0.149f, 0.243f, 0.451f, 1.00f, "Зачарованная: верх", "Enchanted: top")                                                    \
	C(cells, magicBottom, 0.047f, 0.071f, 0.149f, 1.00f, "Зачарованная: низ", "Enchanted: bottom")                                               \
	C(cells, magicEdge, 0.431f, 0.627f, 1.000f, 1.00f, "Зачарованная: рамка", "Enchanted: edge")                                                 \
	/* equipment slots */                                                                                                                        \
	C(slots, slotTop, 0.345f, 0.141f, 0.094f, 1.00f, "Занятый слот: верх", "Filled slot: top")                                                   \
	C(slots, slotTopHover, 0.431f, 0.180f, 0.118f, 1.00f, "Занятый слот: верх при наведении", "Filled slot: top, hovered")                      \
	C(slots, slotBottom, 0.141f, 0.055f, 0.039f, 1.00f, "Занятый слот: низ", "Filled slot: bottom")                                              \
	C(slots, slotEdge, 0.667f, 0.549f, 0.373f, 1.00f, "Занятый слот: рамка", "Filled slot: edge")                                                \
	C(slots, emptyTop, 0.102f, 0.094f, 0.086f, 1.00f, "Пустой слот: верх", "Empty slot: top")                                                    \
	C(slots, emptyTopHover, 0.157f, 0.141f, 0.125f, 1.00f, "Пустой слот: верх при наведении", "Empty slot: top, hovered")                       \
	C(slots, emptyBottom, 0.047f, 0.043f, 0.039f, 1.00f, "Пустой слот: низ", "Empty slot: bottom")                                               \
	C(slots, emptyEdge, 0.314f, 0.275f, 0.227f, 1.00f, "Пустой слот: рамка", "Empty slot: edge")                                                 \
	C(slots, spellTop, 0.133f, 0.157f, 0.306f, 1.00f, "Слот с заклинанием: верх", "Spell slot: top")                                             \
	C(slots, spellBottom, 0.039f, 0.047f, 0.118f, 1.00f, "Слот с заклинанием: низ", "Spell slot: bottom")                                        \
	C(slots, spellEdge, 0.471f, 0.588f, 0.902f, 1.00f, "Слот с заклинанием: рамка", "Spell slot: edge")                                          \
	C(slots, quickBg, 0.055f, 0.051f, 0.047f, 0.88f, "Быстрый слот: фон", "Quick slot: background")                                              \
	C(slots, quickEdge, 0.471f, 0.447f, 0.408f, 0.78f, "Быстрый слот: рамка", "Quick slot: edge")                                                \
	C(slots, spellCellTop, 0.110f, 0.118f, 0.157f, 1.00f, "Ячейка заклинания: верх", "Spell cell: top")                                          \
	C(slots, spellCellBottom, 0.039f, 0.039f, 0.055f, 1.00f, "Ячейка заклинания: низ", "Spell cell: bottom")                                     \
	/* tabs */                                                                                                                                   \
	C(tabs, tabTop, 0.500f, 0.100f, 0.080f, 1.00f, "Активная вкладка: верх", "Active tab: top")                                                  \
	C(tabs, tabBottom, 0.280f, 0.050f, 0.040f, 1.00f, "Активная вкладка: низ", "Active tab: bottom")                                             \
	C(tabs, tabEdge, 0.850f, 0.300f, 0.220f, 1.00f, "Активная вкладка: рамка", "Active tab: edge")                                               \
	C(tabs, tabIdleTop, 0.160f, 0.150f, 0.140f, 1.00f, "Вкладка: верх", "Tab: top")                                                              \
	C(tabs, tabIdleBottom, 0.080f, 0.075f, 0.070f, 1.00f, "Вкладка: низ", "Tab: bottom")                                                         \
	C(tabs, tabText, 1.000f, 0.920f, 0.850f, 1.00f, "Текст активной вкладки", "Active tab text")                                                 \
	C(tabs, tabIdleText, 0.700f, 0.660f, 0.600f, 1.00f, "Текст вкладки", "Tab text")                                                             \
	C(tabs, select, 0.500f, 0.100f, 0.080f, 1.00f, "Выделение строки", "Row selection")                                                          \
	/* shape */                                                                                                                                  \
	F(shape, cellRounding, 2.0f, 0.0f, 14.0f, "Скругление ячеек", "Cell rounding")                                                                \
	F(shape, slotRounding, 3.0f, 0.0f, 14.0f, "Скругление слотов", "Slot rounding")                                                               \
	F(shape, panelRounding, 4.0f, 0.0f, 16.0f, "Скругление панели", "Panel rounding")                                                             \
	F(shape, borderWidth, 1.0f, 0.0f, 3.0f, "Толщина рамок", "Border width")                                                                      \
	F(shape, glow, 1.0f, 0.0f, 2.5f, "Сила свечения", "Glow strength")                                                                            \
	F(shape, gradient, 1.0f, 0.0f, 1.0f, "Градиент ячеек (0 = плоские)", "Cell gradient (0 = flat)")                                             \
	F(shape, innerShadow, 1.0f, 0.0f, 2.0f, "Внутренняя тень ячеек", "Cell inner shadow")                                                         \
	/* sizes */                                                                                                                                  \
	F(sizes, craftCell, 58.0f, 36.0f, 96.0f, "Ячейки материалов в крафте", "Crafting material cells")                                           \
	F(sizes, craftPicture, 150.0f, 80.0f, 260.0f, "Картинка рецепта", "Recipe picture")                                                           \
	F(sizes, magicCell, 1.0f, 0.6f, 1.6f, "Ячейки магии (множитель)", "Magic cells (scale)")                                                     \
	F(sizes, quickCell, 1.0f, 0.6f, 1.6f, "Быстрые слоты (множитель)", "Quick slots (scale)")                                                    \
	F(sizes, listRow, 1.0f, 0.7f, 1.6f, "Высота строк списков", "List row height")                                                               \
	/* parts */                                                                                                                                  \
	B(parts, showStats, true, "Показывать характеристики", "Show the stats")                                                                      \
	B(parts, showFooter, true, "Показывать золото и вес", "Show gold and weight")                                                                 \
	B(parts, showQuickBar, true, "Показывать быстрые слоты", "Show the quick slots")                                                              \
	B(parts, showHints, true, "Подсказки клавиш", "Key hints")                                                                                    \
	B(parts, showCellCounts, true, "Числа на ячейках", "Counts on cells")                                                                         \
	B(parts, showCompareArrows, true, "Стрелки «лучше / хуже надетого»", "Arrows: better / worse than worn")                                    \
	/* the Tab menu (tween menu) */                                                                                                              \
	C(tween, tweenDim, 0.000f, 0.000f, 0.000f, 0.50f, "Затемнение мира", "World dim")                                                            \
	C(tween, tweenHeaderBg, 0.020f, 0.019f, 0.018f, 0.88f, "Шапка: фон", "Header: background")                                                 \
	C(tween, tweenHeaderEdge, 0.470f, 0.400f, 0.300f, 0.90f, "Шапка: рамка", "Header: edge")                                                    \
	C(tween, tweenPlateTop, 0.090f, 0.085f, 0.080f, 0.92f, "Табличка: верх", "Plate: top")                                                     \
	C(tween, tweenPlateBottom, 0.030f, 0.028f, 0.026f, 0.92f, "Табличка: низ", "Plate: bottom")                                                \
	C(tween, tweenPlateEdge, 0.550f, 0.480f, 0.370f, 0.85f, "Табличка: рамка", "Plate: edge")                                                  \
	C(tween, tweenPlateEdgeActive, 0.930f, 0.760f, 0.420f, 1.00f, "Табличка: рамка выбранной", "Plate: edge, chosen")                         \
	C(tween, tweenText, 0.843f, 0.824f, 0.784f, 1.00f, "Табличка: текст", "Plate: text")                                                       \
	C(tween, tweenTextActive, 0.980f, 0.950f, 0.880f, 1.00f, "Табличка: текст выбранной", "Plate: text, chosen")                              \
	C(tween, tweenOption, 0.780f, 0.750f, 0.680f, 0.55f, "Пункт", "Entry")                                                                      \
	C(tween, tweenOptionActive, 0.960f, 0.930f, 0.860f, 1.00f, "Пункт выбранный", "Entry, chosen")                                             \
	C(tween, tweenSelectBg, 0.930f, 0.760f, 0.420f, 0.16f, "Подложка выбранного пункта", "Chosen entry: backing")                              \
	C(tween, tweenEmblem, 0.700f, 0.640f, 0.540f, 0.55f, "Стрелки в центре", "Centre arrows")                                                  \
	C(tween, tweenEmblemActive, 0.950f, 0.800f, 0.480f, 1.00f, "Стрелка выбранной стороны", "Centre arrow, chosen side")                       \
	C(tween, tweenXpFill, 0.620f, 0.800f, 0.960f, 1.00f, "Опыт: заливка", "XP: fill")                                                         \
	C(tween, tweenXpFillEnd, 0.300f, 0.460f, 0.820f, 1.00f, "Опыт: заливка, конец", "XP: fill, end")                                          \
	C(tween, tweenXpBg, 0.030f, 0.030f, 0.035f, 0.90f, "Опыт: фон", "XP: background")                                                         \
	F(tween, tweenFont, 1.0f, 0.6f, 1.8f, "Размер шрифта", "Font size")                                                                         \
	F(tween, tweenPlateWidth, 270.0f, 150.0f, 440.0f, "Ширина табличек", "Plate width")                                                        \
	F(tween, tweenPlateHeight, 52.0f, 30.0f, 90.0f, "Высота табличек", "Plate height")                                                         \
	F(tween, tweenPlateTip, 18.0f, 0.0f, 40.0f, "Острота концов табличек", "Plate end sharpness")                                             \
	F(tween, tweenGlow, 1.0f, 0.0f, 2.5f, "Свечение выбранного", "Glow of the chosen one")                                                    \
	F(tween, tweenOpenTime, 0.15f, 0.0f, 0.6f, "Появление, сек", "Fade in, s")                                                                 \
	B(tween, tweenUppercase, true, "ЗАГЛАВНЫЕ БУКВЫ", "UPPERCASE")                                                                              \
	B(tween, tweenShowHeader, true, "Шапка: уровень, опыт, дата", "Header: level, XP, date")                                                   \
	B(tween, tweenShowGold, false, "Золото и вес в шапке", "Gold and weight in the header")                                                    \
	B(tween, tweenShowEmblem, true, "Стрелки в центре", "Centre arrows")                                                                       \
	B(tween, tweenShowOrnaments, true, "Узоры на концах табличек", "Knots at the plate ends")                                                 \
	B(tween, tweenShowOptions, true, "Пункты возле табличек", "Entries beside the plates")

	struct MenuSkin
	{
#define ELUI_MS_C(g, n, r, gg, b, a, ru, en) ImVec4 n{ r, gg, b, a };
#define ELUI_MS_F(g, n, v, lo, hi, ru, en) float n{ v };
#define ELUI_MS_B(g, n, v, ru, en) bool n{ v };
		ELUI_MENU_SKIN_FIELDS(ELUI_MS_C, ELUI_MS_F, ELUI_MS_B)
#undef ELUI_MS_C
#undef ELUI_MS_F
#undef ELUI_MS_B
		std::string name{ "Hearth" };
		std::string author{ "Elerium UI" };
	};

	// the skin the windows draw with (render thread reads, the editor writes - both on the render thread)
	MenuSkin& MS();
	// the skin the Tab menu draws with: its own ([Inventory] tween_skin) or, when none is set, the windows' one
	MenuSkin& TS();

	class MenuSkinManager
	{
	public:
		static MenuSkinManager* GetSingleton();

		void                     Init();  // writes the built-in skins if missing, loads the configured one
		std::vector<std::string> List() const;
		bool                     Load(std::string_view a_name);         // makes it the active skin
		bool                     Save(std::string_view a_name, std::string& a_msg);  // the active skin under a name
		void                     ResetToBuiltIn();                       // the active skin's built-in values (or Hearth)
		void                     TakeFromHudSkin();                      // accent / frame / text from the HUD's skin
		void                     DrawEditor(std::string_view a_onlyGroup = {});  // every field, grouped (live); or one group, open
		bool                     LoadTween(std::string_view a_name);    // the Tab menu's own skin; empty: the windows' one
		const std::string&       TweenSkinName() const noexcept { return tweenName_; }  // empty: the windows' one
		void                     DrawTweenEditor();                      // Studio -> The Tab menu: which skin, its "tween" group
		static void              DeriveTween(MenuSkin& a_s);            // the Tab menu's look from the skin's own colours
		static bool              Parse(const nlohmann::json& a_j, MenuSkin& a_out);  // a skin's file, from elsewhere
		static nlohmann::json    AsJson(const MenuSkin& a_s);
		nlohmann::json           InUse() const;                          // the windows' skin as it is now, saved or not
		// a skin by its name, looking as a_file says: when that file says otherwise by now, to a copy
		bool                     Put(std::string_view a_name, const nlohmann::json& a_file);
		// all of a skin's colours from two: the main one and the background, light or dark; words stay readable
		static void              Recolour(MenuSkin& a_s, const ImVec4& a_accent, const ImVec4& a_back);
		void                     RecolourInUse(const ImVec4& a_accent, const ImVec4& a_back);  // to a copy ("Name (theme)")
		static MenuSkin          BuiltIn(std::string_view a_name);     // Hearth, Stone, Minimal, Slate
		static bool              IsBuiltIn(std::string_view a_name);
		void                     InvalidateList() { cacheValid_ = false; }  // files were added
		static bool              Peek(std::string_view a_name, MenuSkin& a_out);  // a skin's values, without making it active

	private:
		MenuSkinManager() = default;
		static std::filesystem::path Dir();
		static bool                  Read(const std::string& a_name, MenuSkin& a_out);  // built-in base + the file
		void                         DrawFields(MenuSkin& a_s, std::string_view a_onlyGroup);
		void                         ResetToBuiltIn(MenuSkin& a_s);
		void                         TakeFromHudSkin(MenuSkin& a_s);
		std::string                      tweenName_;
		mutable std::vector<std::string> cache_;
		mutable bool                     cacheValid_{ false };
	};

	// Is the window skin a light one (dark words on paper)? What the windows draw in colours of their own is dark:
	// SkinDark() gives those fills, or the skin's own light one; SkinScope makes the general colours (text, muted,
	// fields, buttons) the skin's while a window is drawn; on a dark skin only what is chosen takes the skin's colour.
	bool  SkinIsLight();
	ImU32 SkinDark(int a_r, int a_g, int a_b, int a_a);
	ImVec4 SkinInk(const ImVec4& a_c);  // a word's or a mark's own bright colour, darkened until it reads on a light skin
	class SkinScope
	{
	public:
		explicit SkinScope(bool a_light = true);  // false: Studio and the settings, dark on every skin: a dark one's selection only
		~SkinScope();
		SkinScope(const SkinScope&) = delete;
		SkinScope& operator=(const SkinScope&) = delete;

	private:
		bool                on_{ false };
		std::vector<ImVec4> theme_;
		std::vector<ImVec4> style_;
	};

	// colour helpers for the windows
	inline ImU32 SkinCol(const ImVec4& a_c, float a_alpha = 1.0f)
	{
		return ImGui::ColorConvertFloat4ToU32(ImVec4(a_c.x, a_c.y, a_c.z, a_c.w * a_alpha));
	}
	// the bottom of a gradient, flattened towards the top by MS().gradient
	inline ImU32 SkinBottom(const ImVec4& a_top, const ImVec4& a_bottom, float a_alpha = 1.0f)
	{
		const float g = std::clamp(MS().gradient, 0.0f, 1.0f);
		const ImVec4 c(a_top.x + (a_bottom.x - a_top.x) * g, a_top.y + (a_bottom.y - a_top.y) * g, a_top.z + (a_bottom.z - a_top.z) * g, a_top.w + (a_bottom.w - a_top.w) * g);
		return SkinCol(c, a_alpha);
	}
}
