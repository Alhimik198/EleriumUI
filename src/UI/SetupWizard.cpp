#include "UI/SetupWizard.h"
#include "Core/MainTask.h"
#include "Core/SessionManager.h"
#include "HUD/HudCanvasRenderer.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/SkinManager.h"
#include "HUD/TextureManager.h"
#include "UI/Localization.h"
#include "UI/MenuSkin.h"
#include "UI/OverlayRenderer.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "Utils/KeyCodes.h"

namespace Elerium::UI
{
	namespace
	{
		constexpr TrPair kSteps[] = {
			TrP("Language", "Язык"), TrP("HUD", "HUD"), TrP("Vanilla HUD", "Ванильный HUD"), TrP("Inventory", "Инвентарь"), TrP("Menus", "Меню"),
			TrP("Looting", "Лут"), TrP("Look", "Вид"), TrP("Done", "Готово"),
		};
		constexpr int kStepCount = static_cast<int>(std::size(kSteps));
		constexpr int kStepHud = 1;

		constexpr TrPair kLootModes[] = {
			TrP("Leave as is", "Не трогать"), TrP("Turn QuickLoot off", "Отключить QuickLoot"),
			TrP("Elerium quick loot", "Быстрый лут Elerium"), TrP("Elerium loot window", "Окно лута Elerium"),
		};

		// one formatted line from a translated format with one %s
		std::string Fmt(const char* a_fmt, const std::string& a_arg)
		{
			char buf[512];
			std::snprintf(buf, sizeof(buf), a_fmt, a_arg.c_str());
			return buf;
		}


		void Muted(const char* a_text)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::kMuted);
			ImGui::TextWrapped("%s", a_text);
			ImGui::PopStyleColor();
		}

		void HintTooltip(const char* a_hint)
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
			ImGui::TextUnformatted(a_hint);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}

		// the fuller explanation: on the item just drawn, and on a (?) after it
		void Hint(const char* a_hint)
		{
			if (!a_hint || !*a_hint) return;
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) HintTooltip(a_hint);
			ImGui::SameLine();
			ImGui::TextColored(Theme::kMuted, "(?)");
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) HintTooltip(a_hint);
		}

		void Heading(const char* a_text, const char* a_hint = nullptr)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::kAccent);
			ImGui::TextUnformatted(a_text);
			ImGui::PopStyleColor();
			Hint(a_hint);
			ImGui::Spacing();
		}

		// a checkbox, its (?) and the short explanation under it
		bool Option(const char* a_label, bool* a_value, const char* a_desc, const char* a_hint)
		{
			const bool changed = ImGui::Checkbox(a_label, a_value);
			Hint(a_hint);
			if (a_desc && *a_desc) {
				const float indent = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
				ImGui::Indent(indent);
				Muted(a_desc);
				ImGui::Unindent(indent);
			}
			ImGui::Spacing();
			return changed;
		}

		std::string KeyName(std::uint32_t a_key)
		{
			return a_key ? Utils::KeyCodes::FormatKeyBadge(static_cast<int>(a_key)) : std::string(Tr("not set", "не назначена"));
		}

		bool IsCjk(std::string_view a_code)
		{
			return a_code.starts_with("ja") || a_code.starts_with("ko") || a_code.starts_with("zh");
		}

		// the vanilla menus Elerium can replace: label, the flag in the config, what it is
		struct MenuFlag
		{
			TrPair                    label;
			bool Core::PluginConfig::*flag;
			TrPair                    hint;
		};
		constexpr MenuFlag kMenus[] = {
			{ TrP("Replace the Tab menu (skills / items / journal / map)", "Заменить меню Tab (навыки / предметы / журнал / карта)"), &Core::PluginConfig::replaceTweenMenu,
				TrP("Four plates round the centre (Character / Inventory / Journal / World), laid out by the HUD preset and coloured by the window skin. The skills, the map and the journal themselves stay vanilla.",
					"Четыре таблички вокруг центра (Персонаж / Инвентарь / Журнал / Мир): раскладка из пресета HUD, цвета из скина окон. Сами навыки, карта и журнал остаются ванильными.") },
			{ TrP("Replace the magic menu (P)", "Заменить меню магии (P)"), &Core::PluginConfig::replaceMagicMenu,
				TrP("Spells, powers and shouts as cells by school, with the cost, the effect and the hand to cast with.",
					"Заклинания, силы и крики ячейками по школам, со стоимостью, эффектом и рукой для применения.") },
			{ TrP("Replace the favourites menu (Q)", "Заменить меню избранного (Q)"), &Core::PluginConfig::replaceFavoritesMenu,
				TrP("A compact panel: the quick slots, outfit and weapon profiles, favourite items and spells, a search. 1-9 over an entry puts it on that quick slot.",
					"Компактная панель: быстрые слоты, профили одежды и оружия, избранные предметы и заклинания, поиск. 1-9 над пунктом ставит его на этот быстрый слот.") },
			{ TrP("Replace the barter menu (vanilla prices and rules)", "Заменить меню торговли (ванильные цены и правила)"), &Core::PluginConfig::replaceBarterMenu,
				TrP("The merchant's goods on the left, yours on the right. Prices are the game's, with its perks and rules.",
					"Товары торговца слева, ваши справа. Цены считает игра, со своими перками и правилами.") },
			{ TrP("Replace the container / corpse menu", "Заменить меню контейнеров и трупов"), &Core::PluginConfig::replaceContainerMenu,
				TrP("Chests, barrels and corpses open the Elerium transfer window: what is inside on the left, your bag on the right.",
					"Сундуки, бочки и трупы открывают окно переноса Elerium: содержимое слева, ваша сумка справа.") },
			{ TrP("Replace a follower's inventory", "Заменить инвентарь спутника"), &Core::PluginConfig::replaceFollowerMenu,
				TrP("A follower's inventory in the transfer window: what they carry against what they can. Items go to them only as far as they can carry them.",
					"Инвентарь спутника в окне переноса: сколько несёт и сколько может. Вещи переходят к нему, только пока он может их унести.") },
			{ TrP("Replace the gift menu (spouse, children, quests)", "Заменить меню подарков (супруг, дети, квесты)"), &Core::PluginConfig::replaceGiftMenu,
				TrP("The gifts scripts ask for (a spouse, children, quests, mods) in the transfer window. The script gets the value of the gifts, as from the vanilla menu.",
					"Подарки, которые просят скрипты (супруг, дети, квесты, моды), в окне переноса. Скрипт получает стоимость подарков, как от ванильного меню.") },
			{ TrP("Replace the pickpocket menu", "Заменить меню карманной кражи"), &Core::PluginConfig::replacePickpocketMenu,
				TrP("The mark's pockets with the game's chance on every item. Each attempt is the game's own: the roll, detection, the crime, skill experience.",
					"Карманы цели с шансом игры на каждой вещи. Каждая попытка - игровая: бросок, обнаружение, преступление, опыт навыка.") },
			{ TrP("Replace the sleep / wait menu", "Заменить меню сна / ожидания"), &Core::PluginConfig::replaceSleepWaitMenu,
				TrP("A panel with a dial: how many hours, the hour it ends, quick choices (till morning, till evening). The game still sleeps and waits its own way.",
					"Панель с циферблатом: сколько часов, когда закончится, быстрый выбор (до утра, до вечера). Спит и ждёт по-прежнему сама игра.") },
			{ TrP("Replace the crafting menu (forge, tanning rack, cooking...)", "Заменить меню крафта (кузня, дубильня, готовка...)"), &Core::PluginConfig::replaceCraftingMenu,
				TrP("Forge, tanning rack, smelter, cooking pot and mod benches: recipes as cells, the materials and what is missing. Tempering, alchemy and enchanting are separate.",
					"Кузня, дубильня, плавильня, котёл и верстаки модов: рецепты ячейками, материалы и чего не хватает. Заточка, алхимия и зачарование - отдельно.") },
			{ TrP("Replace tempering (grindstone, armour workbench)", "Заменить заточку (точильный круг, верстак)"), &Core::PluginConfig::replaceTemperingMenu,
				TrP("Grindstone and armour workbench in the Elerium window. The vanilla menu stays open underneath and does the improving.",
					"Точильный круг и верстак в окне Elerium. Ванильное меню остаётся открытым под ним и само улучшает.") },
			{ TrP("Replace alchemy (trial)", "Заменить алхимию (проба)"), &Core::PluginConfig::replaceAlchemyMenu,
				TrP("Ingredients as cells with their known effects; the game mixes underneath, as with tempering. A trial: off until it is tried in play.",
					"Ингредиенты ячейками с известными эффектами; смешивает игра под окном, как при заточке. Проба: выключено, пока не проверено в игре.") },
		};
		constexpr int kMenuCount = static_cast<int>(std::size(kMenus));

		// the vanilla HUD elements a preset can hide: group, label, the flag, what it is, the Elerium widgets that replace it
		struct VanillaFlag
		{
			int                         group;
			TrPair                      label;
			bool HUD::VanillaHudFlags::*flag;
			TrPair                      hint;
			HUD::WidgetKind             kinds[2];
			int                         kindCount;
		};
		using HK = HUD::WidgetKind;
		using VF = HUD::VanillaHudFlags;
		constexpr TrPair kVanillaGroups[] = {
			TrP("Bars", "Полоски"), TrP("Compass and the centre of the screen", "Компас и центр экрана"), TrP("Messages", "Сообщения"),
		};
		constexpr VanillaFlag kVanilla[] = {
			{ 0, TrP("Hide Vanilla Health Bar", "Скрыть ванильное Здоровье"), &VF::hideHealth,
				TrP("The red bar at the bottom centre.", "Красная полоска внизу по центру."), { HK::HealthBar }, 1 },
			{ 0, TrP("Hide Vanilla Magicka Bar", "Скрыть ванильную Магию"), &VF::hideMagicka,
				TrP("The blue bar at the bottom left.", "Синяя полоска внизу слева."), { HK::MagickaBar }, 1 },
			{ 0, TrP("Hide Vanilla Stamina Bar", "Скрыть ванильную Выносливость"), &VF::hideStamina,
				TrP("The green bar at the bottom right.", "Зелёная полоска внизу справа."), { HK::StaminaBar }, 1 },
			{ 0, TrP("Hide Vanilla Enemy Health", "Скрыть полосу врага"), &VF::hideEnemyHealth,
				TrP("The bar with the name of the one you fight, at the top centre (bosses too).", "Полоска с именем противника вверху по центру (и у боссов)."), { HK::TargetBar, HK::BossBar }, 2 },
			{ 0, TrP("Hide Enchantment Charge Meters", "Скрыть индикаторы заряда оружия"), &VF::hideChargeMeters,
				TrP("The small charge bars of enchanted weapons beside magicka and stamina.", "Маленькие полоски заряда зачарованного оружия возле магии и запаса сил."), { HK::WeaponChargeBar }, 1 },
			{ 0, TrP("Hide Vanilla Shout Meter", "Скрыть индикатор Крика"), &VF::hideShout,
				TrP("The shout's cooldown arc under the compass.", "Дуга перезарядки крика под компасом."), { HK::ShoutCooldown }, 1 },
			{ 1, TrP("Hide Vanilla Compass", "Скрыть ванильный Компас"), &VF::hideCompass,
				TrP("The compass at the top, with its quest and location markers.", "Компас вверху с маркерами заданий и локаций."), { HK::CompassStrip }, 1 },
			{ 1, TrP("Hide Vanilla Crosshair", "Скрыть прицел"), &VF::hideCrosshair,
				TrP("The crosshair in the middle. Elerium's hit markers do not replace it: hide it only if you play without one or another mod draws it.",
					"Прицел в центре. Маркеры попаданий Elerium его не заменяют: скрывайте, только если играете без прицела или его рисует другой мод."), {}, 0 },
			{ 1, TrP("Hide Vanilla Stealth Eye", "Скрыть глаз Скрытности"), &VF::hideStealth,
				TrP("The eye over the crosshair while sneaking.", "Глаз над прицелом в режиме скрытности."), { HK::StealthIndicator }, 1 },
			{ 1, TrP("Hide the activate prompt (\"E  Take ...\")", "Скрыть подсказку у прицела («E  Взять ...»)"), &VF::hideActivatePrompt,
				TrP("The name of what you look at and its key (Take, Open, Talk...). Without it you see only what the Elerium quick loot shows.",
					"Название того, на что вы смотрите, и клавиша (Взять, Открыть, Говорить...). Без неё видно только то, что показывает быстрый лут Elerium."), {}, 0 },
			{ 1, TrP("Hide the floating quest marker", "Скрыть маркер задания над целью"), &VF::hideQuestMarker,
				TrP("The arrow floating over a quest target in the world.", "Стрелка над целью задания в мире."), {}, 0 },
			{ 1, TrP("Hide the arrow count", "Скрыть счётчик стрел"), &VF::hideArrowCount,
				TrP("The number of arrows or bolts by the crosshair while a bow is drawn.", "Число стрел или болтов у прицела, когда лук натянут."), {}, 0 },
			{ 2, TrP("Hide notifications (top left)", "Скрыть уведомления (слева вверху)"), &VF::hideNotifications,
				TrP("\"Iron Sword added\", \"You feel...\" and the like. Elerium's notification feed can show them instead.",
					"«Добавлен железный меч», «Вы чувствуете...» и подобное. Вместо них их может показывать лента уведомлений Elerium."), { HK::NotificationFeed }, 1 },
			{ 2, TrP("Hide quest updates", "Скрыть сообщения о заданиях"), &VF::hideQuestUpdates,
				TrP("Quest started, completed, a new objective - the lines at the top centre.", "Задание начато, выполнено, новая цель - строки вверху по центру."), {}, 0 },
			{ 2, TrP("Hide subtitles", "Скрыть субтитры"), &VF::hideSubtitles,
				TrP("What people around say, at the bottom centre (the game's own subtitle setting stays as it is).", "Что говорят вокруг, внизу по центру (настройка субтитров игры не меняется)."), {}, 0 },
			{ 2, TrP("Hide location names", "Скрыть названия локаций"), &VF::hideLocationName,
				TrP("\"Discovered: ...\" and the name of a place you enter.", "«Обнаружено: ...» и название места, куда вы входите."), {}, 0 },
			{ 2, TrP("Hide the skill / level progress bar", "Скрыть шкалу прогресса навыка / уровня"), &VF::hideLevelMeter,
				TrP("The bar that shows when a skill or your level goes up.", "Шкала, появляющаяся при росте навыка или уровня."), { HK::XpProgressBar }, 1 },
			{ 2, TrP("Hide tutorial hints", "Скрыть обучающие подсказки"), &VF::hideTutorials,
				TrP("The game's help boxes (\"Press ... to ...\").", "Окошки подсказок игры («Нажмите ..., чтобы ...»)."), {}, 0 },
		};
		constexpr int kVanillaCount = static_cast<int>(std::size(kVanilla));

		bool ReplacedBy(const HUD::HudPreset& a_p, const VanillaFlag& a_v)
		{
			for (const auto& w : a_p.widgets) {
				if (!w.enabled) continue;
				for (int k = 0; k < a_v.kindCount; ++k) {
					if (w.kind == a_v.kinds[k]) return true;
				}
			}
			return false;
		}

		// ---- a small copy of the inventory window in a skin's colours ----

		void Gradient(ImDrawList* a_dl, ImVec2 a_min, ImVec2 a_max, const MenuSkin& a_s, const ImVec4& a_top, const ImVec4& a_bottom, const ImVec4& a_edge, float a_round)
		{
			const ImU32 top = SkinCol(a_top);
			const float g = std::clamp(a_s.gradient, 0.0f, 1.0f);
			const ImVec4 b(a_top.x + (a_bottom.x - a_top.x) * g, a_top.y + (a_bottom.y - a_top.y) * g, a_top.z + (a_bottom.z - a_top.z) * g, a_top.w + (a_bottom.w - a_top.w) * g);
			const ImU32 bot = SkinCol(b);
			a_dl->AddRectFilled(a_min, a_max, bot, a_round);
			a_dl->AddRectFilledMultiColor(ImVec2(a_min.x + a_round * 0.3f, a_min.y + a_round * 0.3f), ImVec2(a_max.x - a_round * 0.3f, a_max.y - a_round * 0.3f), top, top, bot, bot);
			if (a_s.borderWidth > 0.01f) a_dl->AddRect(a_min, a_max, SkinCol(a_edge), a_round, 0, a_s.borderWidth);
		}

		void Glyph(ImDrawList* a_dl, ImVec2 a_c, float a_r, ImU32 a_col, int a_kind)
		{
			switch (a_kind % 4) {
			case 0: a_dl->AddLine(ImVec2(a_c.x - a_r, a_c.y + a_r), ImVec2(a_c.x + a_r, a_c.y - a_r), a_col, a_r * 0.35f); break;  // a blade
			case 1: a_dl->AddCircle(a_c, a_r * 0.8f, a_col, 16, a_r * 0.25f); break;                                           // a ring
			case 2: a_dl->AddTriangleFilled(ImVec2(a_c.x, a_c.y - a_r), ImVec2(a_c.x + a_r, a_c.y + a_r * 0.7f), ImVec2(a_c.x - a_r, a_c.y + a_r * 0.7f), a_col); break;
			default: a_dl->AddRectFilled(ImVec2(a_c.x - a_r * 0.45f, a_c.y - a_r), ImVec2(a_c.x + a_r * 0.45f, a_c.y + a_r), a_col, a_r * 0.3f); break;  // a bottle
			}
		}

		void DrawSkinMock(const MenuSkin& a_s, float a_height)
		{
			const float  fs = ImGui::GetFontSize();
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const float  w = ImGui::GetContentRegionAvail().x;
			ImGui::Dummy(ImVec2(w, a_height));
			ImDrawList* dl = ImGui::GetWindowDrawList();
			const ImVec2 p1(p0.x + w, p0.y + a_height);

			// the world behind, the panel
			dl->AddRectFilled(p0, p1, SkinCol(a_s.worldDimFar), 3.0f);
			const ImVec2 pm(p0.x + w * 0.30f, p0.y);
			dl->AddRectFilled(pm, p1, SkinCol(a_s.panelBg), a_s.panelRounding);
			if (a_s.borderWidth > 0.01f) dl->AddRect(pm, p1, SkinCol(a_s.frame), a_s.panelRounding, 0, a_s.borderWidth);

			// the character stage on the left
			dl->AddRectFilledMultiColor(ImVec2(p0.x + 6.0f, p0.y + 6.0f), ImVec2(pm.x - 6.0f, p1.y - 6.0f),
				SkinCol(a_s.stageTop), SkinCol(a_s.stageTop), SkinCol(a_s.stageBottom), SkinCol(a_s.stageBottom));
			{
				const float cx = (p0.x + pm.x) * 0.5f;
				const ImU32 sil = SkinCol(a_s.label, 0.35f);
				dl->AddCircleFilled(ImVec2(cx, p0.y + a_height * 0.28f), fs * 0.9f, sil);
				dl->AddRectFilled(ImVec2(cx - fs * 1.1f, p0.y + a_height * 0.28f + fs), ImVec2(cx + fs * 1.1f, p0.y + a_height * 0.80f), sil, fs * 0.5f);
				// equipment slots: filled, spell, empty
				const float sz = fs * 2.0f;
				const float sy = p1.y - sz - 12.0f;
				Gradient(dl, ImVec2(p0.x + 12.0f, sy), ImVec2(p0.x + 12.0f + sz, sy + sz), a_s, a_s.slotTop, a_s.slotBottom, a_s.slotEdge, a_s.slotRounding);
				Glyph(dl, ImVec2(p0.x + 12.0f + sz * 0.5f, sy + sz * 0.5f), sz * 0.28f, SkinCol(a_s.title), 0);
				Gradient(dl, ImVec2(p0.x + 18.0f + sz, sy), ImVec2(p0.x + 18.0f + sz * 2.0f, sy + sz), a_s, a_s.spellTop, a_s.spellBottom, a_s.spellEdge, a_s.slotRounding);
				Glyph(dl, ImVec2(p0.x + 18.0f + sz * 1.5f, sy + sz * 0.5f), sz * 0.28f, SkinCol(a_s.magicka), 1);
				Gradient(dl, ImVec2(p0.x + 24.0f + sz * 2.0f, sy), ImVec2(p0.x + 24.0f + sz * 3.0f, sy + sz), a_s, a_s.emptyTop, a_s.emptyBottom, a_s.emptyEdge, a_s.slotRounding);
			}

			// tabs
			float x = pm.x + 10.0f;
			const float ty = p0.y + 8.0f;
			const char* tabs[] = { Tr("All", "Все"), Tr("Weapons", "Оружие"), Tr("Apparel", "Одежда") };
			for (int i = 0; i < 3; ++i) {
				const float tw = ImGui::CalcTextSize(tabs[i]).x + fs;
				const ImVec2 a(x, ty), b(x + tw, ty + fs * 1.5f);
				if (i == 0) Gradient(dl, a, b, a_s, a_s.tabTop, a_s.tabBottom, a_s.tabEdge, a_s.cellRounding);
				else Gradient(dl, a, b, a_s, a_s.tabIdleTop, a_s.tabIdleBottom, a_s.frame, a_s.cellRounding);
				dl->AddText(ImVec2(x + fs * 0.5f, ty + fs * 0.25f), SkinCol(i == 0 ? a_s.tabText : a_s.tabIdleText), tabs[i]);
				x += tw + 4.0f;
			}

			// bag cells: plain, hovered, quest, enchanted, worn, stolen
			const float cell = std::min(fs * 2.6f, (p1.x - pm.x - 20.0f - 5.0f * 4.0f) / 5.0f);
			const float gy = ty + fs * 1.5f + 8.0f;
			for (int i = 0; i < 10; ++i) {
				const ImVec2 a(pm.x + 10.0f + (i % 5) * (cell + 4.0f), gy + (i / 5) * (cell + 4.0f));
				const ImVec2 b(a.x + cell, a.y + cell);
				if (i == 1) Gradient(dl, a, b, a_s, a_s.cellTopHover, a_s.cellBottom, a_s.cellEdgeHover, a_s.cellRounding);
				else if (i == 3) Gradient(dl, a, b, a_s, a_s.questTop, a_s.questBottom, a_s.questEdge, a_s.cellRounding);
				else if (i == 6) Gradient(dl, a, b, a_s, a_s.magicTop, a_s.magicBottom, a_s.magicEdge, a_s.cellRounding);
				else Gradient(dl, a, b, a_s, a_s.cellTop, a_s.cellBottom, a_s.cellEdge, a_s.cellRounding);
				const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
				const ImU32 gc = i == 3 ? SkinCol(a_s.quest) : i == 6 ? SkinCol(a_s.enchanted) : SkinCol(a_s.label, 0.85f);
				Glyph(dl, c, cell * 0.24f, gc, i);
				if (i == 4) dl->AddCircleFilled(ImVec2(a.x + 5.0f, a.y + 5.0f), 2.5f, SkinCol(a_s.worn));
				if (i == 8) dl->AddCircleFilled(ImVec2(a.x + 5.0f, a.y + 5.0f), 2.5f, SkinCol(a_s.stolen));
				if (a_s.showCellCounts && (i == 2 || i == 7)) dl->AddText(ImVec2(b.x - fs * 0.7f, b.y - fs * 1.05f), SkinCol(a_s.label), i == 2 ? "3" : "12");
			}

			// the item's card: title, description, stats, gold and weight
			const float cy = gy + 2.0f * (cell + 4.0f) + 4.0f;
			const float cx = pm.x + 12.0f;
			dl->AddText(ImVec2(cx, cy), SkinCol(a_s.title), Tr("Steel Sword", "Стальной меч"));
			dl->AddText(ImVec2(cx, cy + fs * 1.15f), SkinCol(a_s.desc), Tr("Damage 12", "Урон 12"));
			const float dw = ImGui::CalcTextSize(Tr("Damage 12", "Урон 12")).x;
			if (a_s.showCompareArrows) dl->AddText(ImVec2(cx + dw + 6.0f, cy + fs * 1.15f), SkinCol(a_s.good), "+4");
			dl->AddText(ImVec2(cx, cy + fs * 2.3f), SkinCol(a_s.effect), Tr("Absorbs 10 points of health", "Поглощает 10 ед. здоровья"));
			if (a_s.showFooter && cy + fs * 3.6f < p1.y) {
				dl->AddLine(ImVec2(pm.x + 8.0f, p1.y - fs * 1.5f), ImVec2(p1.x - 8.0f, p1.y - fs * 1.5f), SkinCol(a_s.frame, 0.5f));
				dl->AddText(ImVec2(cx, p1.y - fs * 1.3f), SkinCol(a_s.gold), "1250");
				const char* wt = "214 / 300";
				dl->AddText(ImVec2(p1.x - ImGui::CalcTextSize(wt).x - 12.0f, p1.y - fs * 1.3f), SkinCol(a_s.label), wt);
			}
		}

		// a plate of the Tab menu in its skin
		void DrawTweenPlateMock(const MenuSkin& a_t, float a_width)
		{
			const float  fs = ImGui::GetFontSize();
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			const float  h = fs * 2.0f;
			ImGui::Dummy(ImVec2(a_width, h));
			ImDrawList* dl = ImGui::GetWindowDrawList();
			const float tip = std::min(a_t.tweenPlateTip, h * 0.5f);
			const ImVec2 pts[6] = {
				{ p0.x, p0.y + h * 0.5f }, { p0.x + tip, p0.y }, { p0.x + a_width - tip, p0.y },
				{ p0.x + a_width, p0.y + h * 0.5f }, { p0.x + a_width - tip, p0.y + h }, { p0.x + tip, p0.y + h },
			};
			dl->AddConvexPolyFilled(pts, 6, SkinCol(a_t.tweenPlateTop));
			dl->AddPolyline(pts, 6, SkinCol(a_t.tweenPlateEdgeActive), ImDrawFlags_Closed, 1.5f);
			std::string text = Tr("Inventory", "Инвентарь");
			if (a_t.tweenUppercase) {
				for (auto& ch : text) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));  // Latin only; others stay as written
			}
			const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
			dl->AddText(ImVec2(p0.x + (a_width - ts.x) * 0.5f, p0.y + (h - ts.y) * 0.5f), SkinCol(a_t.tweenTextActive), text.c_str());
		}
	}

	SetupWizard* SetupWizard::GetSingleton()
	{
		static SetupWizard instance;
		return &instance;
	}

	void SetupWizard::Tick()
	{
		if (autoDone_) return;
		auto* overlay = OverlayRenderer::GetSingleton();
		if (overlay->IsSetupOpen()) return;
		if (Core::ConfigManager::GetSingleton()->Get().setupDone) {
			autoDone_ = true;
			return;
		}
		auto* ui = RE::UI::GetSingleton();
		if (!ui || overlay->IsEditorOpen() || overlay->IsInventoryOpen()) return;
		if (ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) {
			mainMenuSeen_ = {};
			return;
		}
		const auto now = std::chrono::steady_clock::now();
		if (ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) {
			// a moment after the main menu has faded in
			if (mainMenuSeen_ == std::chrono::steady_clock::time_point{}) mainMenuSeen_ = now;
			else if (now - mainMenuSeen_ > std::chrono::milliseconds(1500) && !ui->IsMenuOpen(RE::Console::MENU_NAME)) Open(true);
			return;
		}
		// no main menu seen (a mod that loads a save straight away): in play, once nothing else is up
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (player && player->Is3DLoaded() && !ui->GameIsPaused() && !ui->IsApplicationMenuOpen() && !ui->IsItemMenuOpen()) Open(true);
	}

	void SetupWizard::Open(bool a_firstRun)
	{
		auto* overlay = OverlayRenderer::GetSingleton();
		if (overlay->IsSetupOpen()) return;
		if (overlay->IsEditorOpen()) Core::SessionManager::GetSingleton()->CloseEditor();
		autoDone_ = true;
		firstRun_ = a_firstRun;
		step_ = 0;
		draft_ = Core::ConfigManager::GetSingleton()->Get();
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		activePresetName_ = draft_.activePreset;
		activeHudSkin_.clear();
		if (const auto pub = engine->GetPublished(); pub) {
			if (!pub->preset.name.empty()) activePresetName_ = pub->preset.name;
			activeHudSkin_ = pub->preset.activeSkin;
		}
		draft_.activePreset = activePresetName_;
		hudSkin_.clear();
		bundleId_.clear();
		presetFilter_[0] = skinFilter_[0] = '\0';
		showcasePub_.reset();
		showcaseKey_.clear();
		peekName_.clear();
		originalTheme_ = draft_.uiTheme;

		// every list read again: files added since the game started show too
		engine->InvalidatePresetList();
		presets_ = engine->ListPresets();
		HUD::SkinManager::GetSingleton()->InvalidateSkinList();
		hudSkins_ = HUD::SkinManager::GetSingleton()->ListSkins();
		skins_ = MenuSkinManager::GetSingleton()->List();
		bundles_ = BundleManager::GetSingleton()->List(true);
		RefreshLanguages();
		EnsurePeek();

		// in play the world stops and the controls are ours; at the main menu there is nothing to stop
		auto* ui = RE::UI::GetSingleton();
		auto* player = RE::PlayerCharacter::GetSingleton();
		pausedByUs_ = ui && !ui->IsMenuOpen(RE::MainMenu::MENU_NAME) && player && player->Is3DLoaded();
		if (pausedByUs_) {
			Core::SessionManager::GetSingleton()->SetGamePaused(true);
			overlay->LockGameControls(true);
		}
		overlay->SetSetupOpen(true);
		logger::info("[SetupWizard] opened ({}): {} HUD presets, {} HUD skins, {} window skins, {} bundles.",
			a_firstRun ? "first start" : "from Studio", presets_.size(), hudSkins_.size(), skins_.size(), bundles_.size());
	}

	void SetupWizard::ApplyTheme(int a_theme)
	{
		Theme::SetPalette(a_theme == 1 ? Theme::Palette::Slate : Theme::Palette::Hearth);
		auto& style = ImGui::GetStyle();
		Theme::ApplyEleriumStyle(style);
		const float sc = std::clamp(Core::ConfigManager::GetSingleton()->Get().uiScale, 0.6f, 2.5f);
		if (std::abs(sc - 1.0f) > 0.01f) style.ScaleAllSizes(sc);
	}

	const BundleInfo* SetupWizard::FindBundle(const std::string& a_id) const
	{
		for (const auto& b : bundles_) {
			if (b.id == a_id) return &b;
		}
		return nullptr;
	}

	void SetupWizard::PickBundle(const BundleInfo& a_b)
	{
		if (!a_b.hudPreset.empty()) draft_.activePreset = a_b.hudPreset;
		hudSkin_ = a_b.hudSkin;
		if (!a_b.menuSkin.empty()) draft_.menuSkin = a_b.menuSkin;
		bundleId_ = a_b.id;
	}

	void SetupWizard::EnsurePeek()
	{
		if (peekName_ == draft_.activePreset) return;
		peekName_ = draft_.activePreset;
		std::string msg;
		peek_ = {};
		peekOk_ = HUD::HudLayoutEngine::GetSingleton()->PeekPreset(draft_.activePreset, peek_, msg);
		if (!peekOk_) logger::warn("[SetupWizard] preview: {}", msg);
		presetSkin_ = peekOk_ ? peek_.activeSkin : std::string();
		vanilla_ = peekOk_ ? peek_.vanillaHud : HUD::VanillaHudFlags{};  // another preset: its own choice to start with
	}

	void SetupWizard::UpdateShowcase()
	{
		EnsurePeek();
		const BundleInfo* b = bundleId_.empty() ? nullptr : FindBundle(bundleId_);
		const std::string key = draft_.activePreset + "|" + hudSkin_ + "|" + (b ? b->compassSet : std::string());
		if (key == showcaseKey_ && showcasePub_) return;
		showcaseKey_ = key;
		if (!peekOk_) {
			showcasePub_.reset();
			return;
		}
		HUD::HudPreset p = peek_;
		if (!hudSkin_.empty() && !FormUtils::IEquals(hudSkin_, p.activeSkin)) {
			HUD::SkinPack skin;
			if (HUD::SkinManager::GetSingleton()->LoadSkin(hudSkin_, skin)) HUD::SkinManager::GetSingleton()->ApplySkinToPreset(p, skin);
		}
		if (b && !b->compassSet.empty()) {
			for (auto& w : p.widgets) {
				if (w.kind == HUD::WidgetKind::CompassStrip) w.compassOpts.markerSet = b->compassSet;
			}
		}
		showcasePub_ = HUD::HudLayoutEngine::BuildPublished(p);
	}

	// on the render thread (inside our frame): the live style is put back first
	void SetupWizard::Close(bool a_markDone, bool a_revert)
	{
		HUD::HudCanvasRenderer::GetSingleton()->SetShowcase(nullptr);
		showcasePub_.reset();
		showcaseKey_.clear();
		if (a_revert && draft_.uiTheme != originalTheme_) ApplyTheme(originalTheme_);
		Core::QueueMainTask([this, a_markDone]() {
			if (a_markDone) {
				Core::ConfigManager::GetSingleton()->Update([](Core::PluginConfig& c) { c.setupDone = true; });
			}
			Core::ConfigManager::GetSingleton()->FlushIfDirty();
			auto* overlay = OverlayRenderer::GetSingleton();
			if (pausedByUs_) {
				Core::SessionManager::GetSingleton()->SetGamePaused(false);
				overlay->LockGameControls(false);
				pausedByUs_ = false;
			}
			overlay->SetSetupOpen(false);
			logger::info("[SetupWizard] closed.");
		});
	}

	void SetupWizard::Finish()
	{
		const auto before = Core::ConfigManager::GetSingleton()->Get();
		const auto d = draft_;
		Core::ConfigManager::GetSingleton()->Update([&d](Core::PluginConfig& c) {
			c.hudEnabled = d.hudEnabled;
			c.trueHudBridge = d.trueHudBridge;
			c.inventoryEnabled = d.inventoryEnabled;
			c.replaceVanillaInventory = d.replaceVanillaInventory;
			c.inventory3DIcons = d.inventory3DIcons;
			c.inventoryShowCharacter = d.inventoryShowCharacter;
			c.inventoryBagLayout = d.inventoryBagLayout;
			c.quickSlotsHoldItems = d.quickSlotsHoldItems;
			for (const auto& m : kMenus) c.*(m.flag) = d.*(m.flag);
			c.barterDealMode = d.barterDealMode;
			c.lootMode = d.lootMode;
			c.uiTheme = d.uiTheme;
			c.setupDone = true;
		});

		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		std::string msg;
		if (const BundleInfo* b = bundleId_.empty() ? nullptr : FindBundle(bundleId_)) {
			// the bundle as it is: preset, its skin, compass markers, window skin, icons
			BundleManager::GetSingleton()->Apply(*b, msg);
			if (!d.menuSkin.empty() && d.menuSkin != b->menuSkin) MenuSkinManager::GetSingleton()->Load(d.menuSkin);
		} else {
			if (!FormUtils::IEquals(d.activePreset, activePresetName_)) engine->LoadPreset(d.activePreset, msg);
			if (!hudSkin_.empty()) {
				const auto pub = engine->GetPublished();
				if (!pub || !FormUtils::IEquals(pub->preset.activeSkin, hudSkin_)) engine->ApplySkinPack(hudSkin_, msg);
			}
			if (!d.menuSkin.empty() && d.menuSkin != before.menuSkin) MenuSkinManager::GetSingleton()->Load(d.menuSkin);
		}
		// the vanilla HUD elements to hide, into the preset now in use (other mods' elements stay as the preset has them)
		if (const auto pub = engine->GetPublished(); pub && (FormUtils::IEquals(pub->preset.name, d.activePreset) || FormUtils::IEquals(pub->preset.basedOn, d.activePreset))) {
			bool differs = false;
			for (const auto& v : kVanilla) differs |= pub->preset.vanillaHud.*(v.flag) != vanilla_.*(v.flag);
			if (differs) {
				const auto chosen = vanilla_;
				engine->WithPresetWrite([&chosen](HUD::HudPreset& p) {
					for (const auto& v : kVanilla) p.vanillaHud.*(v.flag) = chosen.*(v.flag);
				}, true);
			}
		}
		logger::info("[SetupWizard] finished: hud={}, inventory={}, loot={}, bundle={}, preset={}, hud skin={}, window skin={}, theme={}.",
			d.hudEnabled, d.inventoryEnabled, d.lootMode, bundleId_, d.activePreset, hudSkin_.empty() ? "(own)" : hudSkin_, d.menuSkin, d.uiTheme);
		Close(true, false);
	}

	void SetupWizard::Render()
	{
		const bool showcase = step_ == kStepHud && draft_.hudEnabled;
		if (showcase) UpdateShowcase();
		HUD::HudCanvasRenderer::GetSingleton()->SetShowcase(showcase ? showcasePub_ : nullptr);

		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		// lighter on the HUD step: the HUD around the window is the preview
		ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), disp, IM_COL32(0, 0, 0, showcase ? 90 : 150));

		const float  fs = ImGui::GetFontSize();
		const ImVec2 size(std::min(disp.x - 32.0f, fs * 50.0f), std::min(disp.y - 32.0f, fs * 38.0f));
		ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(size, ImGuiCond_Always);
		const std::string title = std::string(Tr("Elerium UI setup", "Настройка Elerium UI")) + "###EleriumSetup";
		constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar;
		if (!ImGui::Begin(title.c_str(), nullptr, kFlags)) {
			ImGui::End();
			return;
		}

		// the steps: done, this one, still ahead
		for (int i = 0; i < kStepCount; ++i) {
			if (i) {
				ImGui::SameLine();
				ImGui::TextColored(Theme::kMuted, ">");
				ImGui::SameLine();
			}
			const ImVec4 col = i == step_ ? Theme::kAccent : i < step_ ? Theme::kText : Theme::kMuted;
			ImGui::TextColored(col, "%d. %s", i + 1, kSteps[i]());
		}
		ImGui::Separator();
		ImGui::Spacing();

		const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f + 2.0f;
		if (ImGui::BeginChild("##setupStep", ImVec2(0.0f, -footer), false)) {
			switch (step_) {
			case 0: StepLanguage(); break;
			case 1: StepHud(); break;
			case 2: StepVanilla(); break;
			case 3: StepInventory(); break;
			case 4: StepMenus(); break;
			case 5: StepLoot(); break;
			case 6: StepLook(); break;
			default: StepSummary(); break;
			}
		}
		ImGui::EndChild();
		ImGui::Separator();

		const float bw = fs * 7.0f;
		if (ImGui::Button(firstRun_ ? Tr("Skip setup", "Пропустить") : Tr("Cancel", "Отмена"), ImVec2(bw, 0.0f))) {
			Close(firstRun_, true);
		}
		if (ImGui::IsItemHovered()) {
			HintTooltip(firstRun_ ? Tr("Keep the defaults. Settings > General opens this wizard again.",
			                           "Оставить настройки по умолчанию. Мастер снова открывается в настройках: Общее.")
			                      : Tr("Close without changing anything.", "Закрыть, ничего не меняя."));
		}
		const auto& st = ImGui::GetStyle();
		ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - bw * 2.0f - st.ItemSpacing.x);
		ImGui::BeginDisabled(step_ == 0);
		if (ImGui::Button(Tr("Back", "Назад"), ImVec2(bw, 0.0f))) --step_;
		ImGui::EndDisabled();
		ImGui::SameLine();
		const bool last = step_ == kStepCount - 1;
		Theme::PushActiveButtonStyle();
		if (ImGui::Button(last ? Tr("Finish", "Готово") : Tr("Next", "Далее"), ImVec2(bw, 0.0f))) {
			if (last) Finish();
			else ++step_;
		}
		Theme::PopActiveButtonStyle();
		ImGui::End();
	}

	void SetupWizard::StepLanguage()
	{
		Heading(Tr("Choose the language of the interface", "Выберите язык интерфейса"),
			Tr("The texts of every Elerium window: Studio, the inventory, the menus. The names of items, spells and places come from the game, in its own language. Translations are in Data/SKSE/Plugins/EleriumUI/Lang.",
			"Тексты всех окон Elerium: Студии, инвентаря, меню. Названия предметов, заклинаний и мест даёт игра, на своём языке. Переводы лежат в Data/SKSE/Plugins/EleriumUI/Lang."));
		Muted(Tr("It applies at once. What a translation lacks stays English.",
			"Применяется сразу. Чего нет в переводе, останется на английском."));
		ImGui::Spacing();

		const std::string cur = Core::ConfigManager::GetSingleton()->Get().language;
		const auto        langs = AvailableLanguages();
		const float       fs = ImGui::GetFontSize();
		const float       bw = fs * 12.5f;
		const int         cols = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / (bw + ImGui::GetStyle().ItemSpacing.x)));
		for (int i = 0; i < static_cast<int>(langs.size()); ++i) {
			const auto& l = langs[static_cast<std::size_t>(i)];
			if (i % cols) ImGui::SameLine();
			const bool on = l.code == cur || (cur.empty() && l.code == "en");
			if (on) Theme::PushActiveButtonStyle();
			if (ImGui::Button((l.name + "##lang" + l.code).c_str(), ImVec2(bw, fs * 1.9f)) && !on) {
				SetUiLanguageCode(l.code);
				Core::ConfigManager::GetSingleton()->FlushIfDirty();
			}
			if (on) Theme::PopActiveButtonStyle();
		}
		if (IsCjk(cur)) {
			ImGui::Spacing();
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::kWarn);
			ImGui::TextWrapped("%s", Tr("Chinese, Japanese and Korean look their best after the game is restarted (the order of the fonts).",
				"Китайский, японский и корейский лучше всего выглядят после перезапуска игры (порядок шрифтов)."));
			ImGui::PopStyleColor();
		}
	}

	void SetupWizard::StepHud()
	{
		Heading(Tr("The HUD", "HUD"));
		Option(Tr("Elerium HUD", "HUD Elerium"), &draft_.hudEnabled,
			Tr("Health, magicka, stamina, the compass, enemy bars and the rest, drawn by Elerium. The vanilla elements it replaces are hidden; the game's files are not touched. Off: the vanilla HUD stays as it is.",
				"Здоровье, магия, запас сил, компас, полоски врагов и остальное рисует Elerium. Заменённые ванильные элементы скрываются, файлы игры не меняются. Выкл: ванильный HUD остаётся как есть."),
			Tr("Elerium draws its HUD over the game itself, without replacing hudmenu.swf, so it works beside any HUD or UI mod. The vanilla parts it replaces (bars, compass, crosshair...) are hidden while you play; which ones, is chosen one by one in Studio > Who draws what. Off brings the vanilla HUD back; the inventory and the menus do not depend on it.",
				"Elerium рисует свой HUD поверх игры сам, не заменяя hudmenu.swf, поэтому работает рядом с любым модом HUD или интерфейса. Заменённые ванильные части (полоски, компас, прицел...) скрываются во время игры; какие именно - выбирается по одной в Студии > «Кто что рисует». Выкл возвращает ванильный HUD; инвентарь и меню от этого не зависят."));

		const float fs = ImGui::GetFontSize();
		ImGui::BeginDisabled(!draft_.hudEnabled);
		if (draft_.hudEnabled) {
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::kGood);
			ImGui::TextWrapped("%s", Tr("Look around this window: the HUD shows your choice with sample values. Nothing is applied before Finish.",
				"Посмотрите вокруг этого окна: HUD показывает ваш выбор с примерными значениями. До кнопки «Готово» ничего не применяется."));
			ImGui::PopStyleColor();
			ImGui::Spacing();
		}

		// ready-made looks: preset + HUD skin + window skin + icons
		if (!bundles_.empty()) {
			ImGui::TextUnformatted(Tr("Ready-made looks", "Готовые наборы"));
			Hint(Tr("A bundle sets the HUD preset, its skin, the window skin and the icons at once. Pick one, then change any part below if you like - it then stops being the bundle as it is.",
				"Набор сразу ставит пресет HUD, его скин, скин окон и значки. Выберите набор и при желании поменяйте любую часть ниже - тогда применится уже ваш вариант."));
			const float cardW = fs * 8.5f;
			const float cardH = cardW * 9.0f / 16.0f;
			if (ImGui::BeginChild("##setupBundles", ImVec2(0.0f, cardH + fs * 2.4f + ImGui::GetStyle().ScrollbarSize), false, ImGuiWindowFlags_HorizontalScrollbar)) {
				const bool ru = GetUiLanguage() == UiLang::Russian;
				for (std::size_t i = 0; i < bundles_.size(); ++i) {
					const auto& b = bundles_[i];
					if (i) ImGui::SameLine();
					ImGui::PushID(b.id.c_str());
					ImGui::BeginGroup();
					const ImVec2 p0 = ImGui::GetCursorScreenPos();
					const auto   tex = b.preview.empty() ? HUD::CachedTexture{} : HUD::TextureManager::GetSingleton()->GetOrLoad(b.preview);
					if (tex.srv) ImGui::Image(tex.texId, ImVec2(cardW, cardH));
					else ImGui::Dummy(ImVec2(cardW, cardH));
					const bool hovered = ImGui::IsItemHovered();
					if (ImGui::IsItemClicked()) PickBundle(b);
					const bool sel = b.id == bundleId_;
					ImGui::GetWindowDrawList()->AddRect(p0, ImVec2(p0.x + cardW, p0.y + cardH),
						ImGui::GetColorU32(sel ? Theme::kAccent : hovered ? Theme::kText : Theme::kBorder), 2.0f, 0, sel ? 3.0f : 1.0f);
					const std::string& name = ru && !b.nameRu.empty() ? b.nameRu : b.nameEn.empty() ? b.id : b.nameEn;
					ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardW);
					ImGui::TextColored(sel ? Theme::kAccent : Theme::kText, "%s", name.c_str());
					ImGui::PopTextWrapPos();
					ImGui::EndGroup();
					if (hovered) {
						const std::string& desc = ru && !b.descRu.empty() ? b.descRu : b.descEn;
						std::string tip = name + "\n" + desc;
						for (const auto& m : b.missing) tip += std::string("\n") + Tr("missing:", "нет файла:") + " " + m;
						HintTooltip(tip.c_str());
					}
					ImGui::PopID();
				}
			}
			ImGui::EndChild();
			ImGui::Spacing();
		}

		// every preset and every HUD skin, with a search
		auto matches = [](const std::string& a_name, const char* a_filter) {
			if (!a_filter[0]) return true;
			return FormUtils::ToLower(a_name).find(FormUtils::ToLower(a_filter)) != std::string::npos;
		};
		const float listH = fs * 9.5f;
		if (ImGui::BeginTable("##setupHudPick", 2, ImGuiTableFlags_SizingStretchSame)) {
			ImGui::TableNextColumn();
			ImGui::Text("%s (%d)", Tr("Layout preset", "Пресет раскладки"), static_cast<int>(presets_.size()));
			Hint(Tr("A preset is the whole layout: which elements, where, of what shape and colour. All the files of Presets/ are listed, your own saved in Studio too.",
				"Пресет - вся раскладка: какие элементы, где, какой формы и цвета. Здесь все файлы из Presets/, и ваши, сохранённые в Студии, тоже."));
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputTextWithHint("##presetFilter", Tr("Search", "Поиск"), presetFilter_, sizeof(presetFilter_));
			if (ImGui::BeginChild("##presetList", ImVec2(0.0f, listH), true)) {
				for (const auto& p : presets_) {
					if (!matches(p, presetFilter_)) continue;
					const bool sel = FormUtils::IEquals(p, draft_.activePreset);
					const bool cur = FormUtils::IEquals(p, activePresetName_);
					const std::string label = cur ? p + Tr("  (current)", "  (текущий)") : p;
					if (ImGui::Selectable((label + "##p").c_str(), sel) && !sel) {
						draft_.activePreset = p;
						hudSkin_.clear();
						bundleId_.clear();
					}
					if (sel && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY(0.4f);
				}
			}
			ImGui::EndChild();

			ImGui::TableNextColumn();
			ImGui::Text("%s (%d)", Tr("HUD skin", "Скин HUD"), static_cast<int>(hudSkins_.size()));
			Hint(Tr("A skin is the colours, textures and bar shapes, put on the preset's elements without moving them. \"The preset's own\" keeps the look the preset came with.",
				"Скин - цвета, текстуры и формы полосок, которые накладываются на элементы пресета, не двигая их. «Свой у пресета» оставляет вид, с которым пресет пришёл."));
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputTextWithHint("##skinFilter", Tr("Search", "Поиск"), skinFilter_, sizeof(skinFilter_));
			if (ImGui::BeginChild("##hudSkinList", ImVec2(0.0f, listH), true)) {
				const std::string own = Fmt(Tr("The preset's own (%s)", "Свой у пресета (%s)"), presetSkin_.empty() ? std::string("-") : presetSkin_);
				if (ImGui::Selectable((own + "##own").c_str(), hudSkin_.empty()) && !hudSkin_.empty()) {
					hudSkin_.clear();
					bundleId_.clear();
				}
				for (const auto& sk : hudSkins_) {
					if (!matches(sk, skinFilter_)) continue;
					const bool sel = !hudSkin_.empty() && FormUtils::IEquals(sk, hudSkin_);
					if (ImGui::Selectable((sk + "##s").c_str(), sel) && !sel) {
						hudSkin_ = sk;
						bundleId_.clear();
					}
					if (sel && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY(0.4f);
				}
			}
			ImGui::EndChild();
			ImGui::EndTable();
		}
		Muted(Fmt(Tr("Every element can be moved, resized and restyled later in Studio (%s).",
			"Любой элемент можно потом передвинуть, изменить и перекрасить в Студии (%s)."), KeyName(draft_.toggleEditorKey)).c_str());
		ImGui::EndDisabled();
		ImGui::Spacing();
		ImGui::Spacing();

		Option(Tr("TrueHUD bridge (trial)", "Мост TrueHUD (проба)"), &draft_.trueHudBridge,
			Tr("With TrueHUD installed: the lock-on target, bosses and the special bars of other mods show in Elerium's HUD too. Takes effect after the game is restarted.",
				"Если установлен TrueHUD: цель захвата, боссы и особые полоски других модов показываются и в HUD Elerium. Применится после перезапуска игры."),
			Tr("Lock-on mods (TDM, Precision...) and some boss and special-bar mods hand their data to TrueHUD. With the bridge on, Elerium gets it too, so its target and boss bars follow the lock-on. It hooks into TrueHUD's own interface, so it is a trial and off by default. Without TrueHUD it does nothing.",
				"Моды захвата цели (TDM, Precision...) и некоторые моды боссов и особых полосок передают данные в TrueHUD. С мостом их получает и Elerium, и его полоски цели и босса следуют за захватом. Мост встраивается в интерфейс самого TrueHUD, поэтому это проба и по умолчанию он выключен. Без TrueHUD ничего не делает."));
	}

	void SetupWizard::StepVanilla()
	{
		EnsurePeek();
		Heading(Tr("The vanilla HUD", "Ванильный HUD"),
			Tr("The game's own HUD elements are hidden while you play, in memory: hudmenu.swf is not replaced, so HUD mods that edit it keep working. The choice is kept in the HUD preset (each preset has its own); other mods' HUD elements are hidden in Studio > Who draws what, where they show once the game runs.",
				"Элементы родного HUD игры скрываются во время игры, в памяти: hudmenu.swf не заменяется, поэтому моды, которые его меняют, работают дальше. Выбор хранится в пресете HUD (у каждого пресета свой); элементы HUD других модов скрываются в Студии > «Кто что рисует» - там они видны, когда игра запущена."));
		if (!draft_.hudEnabled) {
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::kWarn);
			ImGui::TextWrapped("%s", Tr("The Elerium HUD is off (the previous step): the vanilla HUD is shown whole, nothing is hidden.",
				"HUD Elerium выключен (предыдущий шаг): ванильный HUD показывается целиком, ничего не скрывается."));
			ImGui::PopStyleColor();
			ImGui::Spacing();
		}
		ImGui::BeginDisabled(!draft_.hudEnabled);
		Muted(Fmt(Tr("To start with, as the preset \"%s\" has it. A green mark: Elerium draws its own in this preset.",
			"Для начала - как в пресете «%s». Зелёная метка: в этом пресете Elerium рисует своё."), draft_.activePreset).c_str());
		ImGui::Spacing();
		if (ImGui::SmallButton(Tr("As the preset has it", "Как в пресете"))) vanilla_ = peekOk_ ? peek_.vanillaHud : HUD::VanillaHudFlags{};
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Hide what Elerium replaces", "Скрыть то, что заменяет Elerium"))) {
			for (const auto& v : kVanilla) vanilla_.*(v.flag) = peekOk_ && ReplacedBy(peek_, v);
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("Show all vanilla", "Показать весь ванильный"))) {
			for (const auto& v : kVanilla) vanilla_.*(v.flag) = false;
		}

		const char* replacedTag = Tr("Elerium draws its own", "Elerium рисует своё");
		for (int g = 0; g < 3; ++g) {
			ImGui::Spacing();
			ImGui::SeparatorText(kVanillaGroups[g]());
			for (const auto& v : kVanilla) {
				if (v.group != g) continue;
				ImGui::Checkbox(v.label(), &(vanilla_.*(v.flag)));
				Hint(v.hint());
				if (peekOk_ && ReplacedBy(peek_, v)) {
					ImGui::SameLine();
					ImGui::TextColored(Theme::kGood, "- %s", replacedTag);
				}
			}
		}
		ImGui::EndDisabled();
	}

	void SetupWizard::StepInventory()
	{
		Heading(Tr("The inventory", "Инвентарь"));
		Option(Tr("Elerium inventory", "Инвентарь Elerium"), &draft_.inventoryEnabled,
			Fmt(Tr("A grid inventory with real 3D item icons, your character in the middle and drag and drop. Opens with %s.",
				"Инвентарь-сетка с настоящими 3D-значками, персонажем в центре и перетаскиванием. Открывается клавишей %s."), KeyName(draft_.toggleInventoryKey)).c_str(),
			Tr("Elerium's own inventory window: a grid of cells, the equipment doll, sorting and search, comparison with what is worn. Off: its key does nothing, and none of the replaced menus (next step) can open - they are pages of this window.",
				"Собственное окно инвентаря Elerium: сетка ячеек, кукла снаряжения, сортировка и поиск, сравнение с надетым. Выкл: его клавиша не работает, и заменённые меню (следующий шаг) тоже не откроются - это страницы этого окна."));

		ImGui::BeginDisabled(!draft_.inventoryEnabled);
		ImGui::Indent(ImGui::GetFontSize());
		Option(Tr("Open it instead of the vanilla inventory (I, Tab > Items)", "Открывать вместо ванильного инвентаря (I, Tab > Предметы)"), &draft_.replaceVanillaInventory,
			Tr("Off: the vanilla inventory stays, ours opens with its own key.", "Выкл: ванильный инвентарь остаётся, наш открывается своей клавишей."),
			Tr("On: I and Tab > Items open the Elerium inventory instead of the vanilla one (SkyUI's too). Off: you have both - the vanilla one on I, ours on its own key.",
				"Вкл: I и Tab > Предметы открывают инвентарь Elerium вместо ванильного (и вместо SkyUI). Выкл: есть оба - ванильный на I, наш на своей клавише."));
		Option(Tr("Real 3D item icons", "Настоящие 3D-значки предметов"), &draft_.inventory3DIcons,
			Tr("Taken from each item's own model once and kept on disk. Off: drawn icons.",
				"Снимаются с модели самого предмета один раз и хранятся на диске. Выкл: рисованные значки."),
			Tr("The first time an item is shown, its model is rendered once into a picture with a transparent background and saved in ItemIcons/. Works for every modded item. Off, or where a capture fails: drawn icons by category.",
				"Когда предмет показывается впервые, его модель один раз рендерится в картинку с прозрачным фоном и сохраняется в ItemIcons/. Работает с любыми предметами из модов. Выкл или если снимок не удался: рисованные значки по категории."));
		Option(Tr("Show my character in the middle", "Показывать персонажа в центре"), &draft_.inventoryShowCharacter,
			Tr("The camera turns to your character while the inventory is open.", "Пока открыт инвентарь, камера смотрит на персонажа."),
			Tr("Your character stands between the bag and the equipment, and a change of clothes is seen at once. Off: a flat window without the 3D character (a little faster).",
				"Персонаж стоит между сумкой и снаряжением, и смену одежды видно сразу. Выкл: плоское окно без 3D-персонажа (чуть быстрее)."));
		StepBagLayout();
		Option(Tr("Quick slots hold the whole stack", "Быстрые слоты забирают всю пачку"), &draft_.quickSlotsHoldItems,
			Tr("On: potions, food, poisons, scrolls put on a quick slot leave the bag and live in the slot (as arrows in the quiver).\nOff: the slot only points at what stays in the bag.",
				"Вкл: зелья, еда, яды, свитки на быстром слоте уходят из сумки и лежат в слоте (как стрелы в колчане).\nВыкл: слот только указывает на то, что лежит в сумке."),
			Tr("The quick slots are the bar between the hands in the inventory. Each one can get a key: Settings > Keys.",
				"Быстрые слоты - полоса между руками в инвентаре. На каждый можно назначить клавишу: Настройки > Клавиши."));
		ImGui::Unindent(ImGui::GetFontSize());
		ImGui::EndDisabled();
	}

	// Where the bag stands in the inventory window: three little schemes to click.
	void SetupWizard::StepBagLayout()
	{
		ImGui::Spacing();
		ImGui::TextUnformatted(Tr("Where the bag stands", "Где стоит сумка"));
		Hint(Tr("Below: the stats and the character on top, the bag across the bottom (the narrow window).\nA column: stats, the character the whole height and the bag side by side, as in many RPGs; the window is wider and the character larger. With a loot or magic pane the columns squeeze in beside it.\nOn a screen too narrow for four cells across the bag goes below. Settings > Inventory > The window and its layout > The bag changes it later.",
			"Снизу: характеристики и персонаж сверху, сумка внизу во всю ширину (узкое окно).\nКолонкой: характеристики, персонаж во всю высоту и сумка рядом, как во многих RPG; окно шире, персонаж крупнее. С панелью лута или магии колонки ужимаются рядом с ней.\nЕсли на экране не помещаются четыре ячейки в ряд, сумка уходит вниз. Потом меняется: Настройки > Инвентарь > Окно и макет > Сумка."));
		const char* names[] = { Tr("Below", "Снизу"), Tr("Column on the right", "Колонкой справа"), Tr("Column on the left", "Колонкой слева") };
		const float fs = ImGui::GetFontSize();
		const float ch = fs * 5.2f;
		auto*       dl = ImGui::GetWindowDrawList();
		const ImU32 frame = ImGui::GetColorU32(ImGuiCol_Border);
		const ImU32 accent = ImGui::GetColorU32(ImGuiCol_CheckMark);
		const ImU32 stats = ImGui::GetColorU32(ImGuiCol_FrameBg);
		const ImU32 doll = ImGui::GetColorU32(ImGuiCol_Header, 0.55f);
		const ImU32 cellC = ImGui::GetColorU32(ImGuiCol_Text, 0.22f);
		for (int m = 0; m < 3; ++m) {
			if (m > 0) ImGui::SameLine(0, fs);
			const float  cw = m == 0 ? ch * 0.88f : ch * 1.5f;
			const ImVec2 p0 = ImGui::GetCursorScreenPos();
			ImGui::PushID(m);
			if (ImGui::InvisibleButton("##baglayout", ImVec2(cw, ch + fs * 1.4f))) draft_.inventoryBagLayout = m;
			const bool   sel = draft_.inventoryBagLayout == m;
			const bool   hov = ImGui::IsItemHovered();
			ImGui::PopID();
			const ImVec2 p1(p0.x + cw, p0.y + ch);
			dl->AddRectFilled(p0, p1, ImGui::GetColorU32(ImGuiCol_WindowBg), 3.0f);
			dl->AddRect(p0, p1, sel ? accent : frame, 3.0f, 0, sel ? 2.0f : (hov ? 1.5f : 1.0f));
			const float pad = 4.0f;
			auto bagGrid = [&](ImVec2 a, ImVec2 b) {
				dl->AddRect(a, b, frame, 2.0f);
				const float c = std::max(4.0f, fs * 0.42f);
				for (float y = a.y + 2; y + c <= b.y - 2; y += c + 2)
					for (float x = a.x + 2; x + c <= b.x - 2; x += c + 2) dl->AddRectFilled(ImVec2(x, y), ImVec2(x + c, y + c), cellC, 1.0f);
			};
			const float x0 = p0.x + pad, x1 = p1.x - pad, y0 = p0.y + pad, y1 = p1.y - pad;
			if (m == 0) {
				const float mid = std::floor(y0 + (y1 - y0) * 0.54f);
				const float sx = std::floor(x0 + (x1 - x0) * 0.31f);
				dl->AddRectFilled(ImVec2(x0, y0), ImVec2(sx - 2, mid - 2), stats, 2.0f);
				dl->AddRectFilled(ImVec2(sx + 2, y0), ImVec2(x1, mid - 2), doll, 2.0f);
				bagGrid(ImVec2(x0, mid + 2), ImVec2(x1, y1));
			} else {
				const float w = x1 - x0;
				const float sideW = std::floor(w * 0.24f), bagW = std::floor(w * 0.40f);
				const bool  left = m == 2;
				const float bx0 = left ? x0 : x1 - bagW;
				const float sx0 = left ? x1 - sideW : x0;
				const float dx0 = left ? x0 + bagW + 3 : x0 + sideW + 3;
				const float dx1 = left ? x1 - sideW - 3 : x1 - bagW - 3;
				dl->AddRectFilled(ImVec2(sx0, y0), ImVec2(sx0 + sideW, y1), stats, 2.0f);
				dl->AddRectFilled(ImVec2(dx0, y0), ImVec2(dx1, y1), doll, 2.0f);
				bagGrid(ImVec2(bx0, y0), ImVec2(bx0 + bagW, y1));
			}
			const ImVec2 ts = ImGui::CalcTextSize(names[m]);
			dl->AddText(ImVec2(p0.x + (cw - ts.x) * 0.5f, p1.y + fs * 0.2f), sel ? accent : ImGui::GetColorU32(ImGuiCol_Text), names[m]);
		}
		ImGui::Spacing();
	}

	void SetupWizard::StepMenus()
	{
		Heading(Tr("Which vanilla menus Elerium replaces", "Какие ванильные меню заменяет Elerium"));
		Muted(Tr("The game still does the work underneath: prices, perks, skills and scripts stay its own. Each one can be changed later: Settings > Menus and looting.",
			"Работу по-прежнему делает игра: цены, перки, навыки и скрипты остаются её. Любое можно поменять потом: Настройки > Меню и лут."));
		ImGui::Spacing();
		if (!draft_.inventoryEnabled) {
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::kWarn);
			ImGui::TextWrapped("%s", Tr("These menus are windows of the Elerium inventory: turn the inventory on (the previous step).",
				"Эти меню - окна инвентаря Elerium: включите инвентарь (предыдущий шаг)."));
			ImGui::PopStyleColor();
			ImGui::Spacing();
		}
		ImGui::BeginDisabled(!draft_.inventoryEnabled);
		if (ImGui::SmallButton(Tr("All##menus", "Все##menus"))) {
			for (const auto& m : kMenus) draft_.*(m.flag) = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(Tr("None##menus", "Ни одного##menus"))) {
			for (const auto& m : kMenus) draft_.*(m.flag) = false;
		}
		ImGui::Spacing();
		for (const auto& m : kMenus) {
			ImGui::Checkbox(m.label(), &(draft_.*(m.flag)));
			Hint(m.hint());
			if (m.flag == &Core::PluginConfig::replaceBarterMenu) {
				ImGui::Indent(ImGui::GetFrameHeight());
				ImGui::BeginDisabled(!draft_.replaceBarterMenu);
				ImGui::Checkbox(Tr("Trade as a deal (offer, then confirm)", "Торговля сделкой (предложение, затем подтверждение)"), &draft_.barterDealMode);
				Hint(Tr("On: you pick what you give and what you get, the gold balances itself, then you confirm. Off: every double click buys or sells at once.",
					"Вкл: выбираете, что отдать и что взять, золото уравнивается само, затем подтверждаете. Выкл: каждый двойной клик сразу покупает или продаёт."));
				ImGui::EndDisabled();
				ImGui::Unindent(ImGui::GetFrameHeight());
			}
		}
		ImGui::EndDisabled();
	}

	void SetupWizard::StepLoot()
	{
		Heading(Tr("Looting", "Лут"));
		static constexpr TrPair kDesc[] = {
			TrP("Elerium does not touch looting: the vanilla menu, or QuickLoot if you have it.",
				"Elerium не трогает лут: ванильное меню или QuickLoot, если он установлен."),
			TrP("Containers open the vanilla menu even with a QuickLoot mod installed.",
				"Контейнеры открывают ванильное меню, даже если установлен мод QuickLoot."),
			TrP("A list at the crosshair: take one item or everything without opening a menu.",
				"Список у прицела: взять предмет или всё, не открывая меню."),
			TrP("The container on the left, your inventory on the right. Needs the Elerium inventory.",
				"Контейнер слева, ваш инвентарь справа. Нужен инвентарь Elerium."),
		};
		static constexpr TrPair kHint[] = {
			TrPair{},
			TrP("For a QuickLoot mod you keep installed but want switched off for now.",
				"Для мода QuickLoot, который установлен, но пока не нужен."),
			TrP("Take: Activate; take all: Ready Weapon; open the container: Shift+Activate. The keys can be changed in Settings > Keys.",
				"Взять: Активация; взять всё: Достать оружие; открыть контейнер: Shift+Активация. Клавиши меняются: Настройки > Клавиши."),
			TrP("The full transfer window for every container: search, sorting, drag and drop, take all.",
				"Полное окно переноса для любого контейнера: поиск, сортировка, перетаскивание, взять всё."),
		};
		for (int i = 0; i < 4; ++i) {
			ImGui::RadioButton((std::string(kLootModes[i]()) + "##loot" + std::to_string(i)).c_str(), &draft_.lootMode, i);
			if (*kHint[i].en) Hint(kHint[i]());
			const float indent = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
			ImGui::Indent(indent);
			Muted(kDesc[i]());
			ImGui::Unindent(indent);
			ImGui::Spacing();
		}
		if (draft_.lootMode == 3 && !draft_.inventoryEnabled) {
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::kWarn);
			ImGui::TextWrapped("%s", Tr("The loot window needs the Elerium inventory, which is off (step 4).",
				"Окну лута нужен инвентарь Elerium, а он выключен (шаг 4)."));
			ImGui::PopStyleColor();
		}
	}

	void SetupWizard::StepLook()
	{
		Heading(Tr("The look", "Внешний вид"));
		const float fs = ImGui::GetFontSize();

		// the window style: applied to this window at once (put back by Cancel)
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(Tr("Window style", "Стиль окон"));
		Hint(Tr("Hearth is the inventory's look: warm dark wood and gold. Slate is Studio's original cool cyan look. This window shows the choice at once.",
			"Очаг - вид инвентаря: тёплое тёмное дерево и золото. Сланец - исходный холодный бирюзовый вид Студии. Это окно сразу показывает выбор."));
		const int themeBefore = draft_.uiTheme;
		ImGui::RadioButton(Tr("Hearth (warm, dark)", "Очаг (тёплый, тёмный)"), &draft_.uiTheme, 0);
		ImGui::SameLine();
		ImGui::RadioButton(Tr("Slate (cool, cyan)", "Сланец (холодный, бирюзовый)"), &draft_.uiTheme, 1);
		if (draft_.uiTheme != themeBefore) ApplyTheme(draft_.uiTheme);
		Muted(Tr("The colours of Studio and of the settings windows - like this one.", "Цвета Студии и окон настроек - как у этого окна."));
		{
			// a few sample controls in the chosen style
			static bool  s_check = true;
			static float s_slider = 0.6f;
			static int   s_tab = 0;
			Theme::PushActiveButtonStyle();
			ImGui::SmallButton(Tr("Active##smp", "Активная##smp"));
			Theme::PopActiveButtonStyle();
			ImGui::SameLine();
			ImGui::SmallButton(Tr("Button##smp", "Кнопка##smp"));
			ImGui::SameLine();
			ImGui::Checkbox(Tr("Option##smp", "Параметр##smp"), &s_check);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(fs * 7.0f);
			ImGui::SliderFloat("##smpSlider", &s_slider, 0.0f, 1.0f, "%.2f");
			ImGui::SameLine();
			ImGui::RadioButton("A##smp", &s_tab, 0);
			ImGui::SameLine();
			ImGui::RadioButton("B##smp", &s_tab, 1);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();

		// the inventory windows' skin: every file of MenuSkins/, a small copy of the window in its colours
		ImGui::BeginDisabled(!draft_.inventoryEnabled);
		ImGui::Text("%s (%d)", Tr("Inventory window skin", "Скин окон инвентаря"), static_cast<int>(skins_.size()));
		Hint(Tr("A window skin is a file in MenuSkins/: the colours of panels, cells, slots and tabs, the rounding, the sizes, which parts to show. Your own can be saved from the skin editor: Settings > Look of the windows.",
			"Скин окон - файл в MenuSkins/: цвета панелей, ячеек, слотов и вкладок, скругления, размеры, какие части показывать. Свой можно сохранить из редактора скина: Настройки > Вид окон."));
		Muted(Tr("The inventory, magic, trade, crafting and the Tab menu. Every colour can be edited later: Settings > Look of the windows.",
			"Инвентарь, магия, торговля, крафт и меню Tab. Любой цвет можно изменить потом: Настройки > Вид окон."));
		ImGui::EndDisabled();

		static std::string s_peekName;
		static MenuSkin    s_peek;
		static bool        s_peekOk = false;
		if (s_peekName != draft_.menuSkin) {
			s_peekName = draft_.menuSkin;
			s_peekOk = MenuSkinManager::Peek(draft_.menuSkin, s_peek);
		}
		const float h = std::clamp(ImGui::GetContentRegionAvail().y - fs * 0.5f, fs * 9.0f, fs * 15.0f);
		if (ImGui::BeginTable("##setupLook", 2, ImGuiTableFlags_SizingStretchProp)) {
			ImGui::TableSetupColumn("##list", ImGuiTableColumnFlags_WidthFixed, fs * 11.0f);
			ImGui::TableSetupColumn("##mock", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableNextColumn();
			ImGui::BeginDisabled(!draft_.inventoryEnabled);
			if (ImGui::BeginChild("##menuSkinList", ImVec2(0.0f, h), true)) {
				for (const auto& sk : skins_) {
					const bool sel = sk == draft_.menuSkin;
					if (ImGui::Selectable((sk + "##ms").c_str(), sel) && !sel) draft_.menuSkin = sk;
				}
			}
			ImGui::EndChild();
			ImGui::EndDisabled();
			ImGui::TableNextColumn();
			if (s_peekOk) {
				DrawSkinMock(s_peek, h - fs * 2.6f);
				ImGui::Spacing();
				DrawTweenPlateMock(s_peek, std::min(ImGui::GetContentRegionAvail().x, fs * 14.0f));
			}
			ImGui::EndTable();
		}
	}

		void SetupWizard::StepSummary()
	{
		Heading(Tr("All set", "Всё готово"));
		const char* on = Tr("on", "вкл");
		const char* off = Tr("off", "выкл");
		int         menus = 0;
		if (draft_.inventoryEnabled) {
			for (const auto& m : kMenus) menus += (draft_.*(m.flag)) ? 1 : 0;
		}
		std::string lang = Core::ConfigManager::GetSingleton()->Get().language;
		for (const auto& l : AvailableLanguages()) {
			if (l.code == lang) lang = l.name;
		}

		if (ImGui::BeginTable("##setupSum", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
			ImGui::TableSetupColumn("##k", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 12.0f);
			ImGui::TableSetupColumn("##v", ImGuiTableColumnFlags_WidthStretch);
			auto row = [](const char* a_k, const std::string& a_v) {
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				ImGui::TextColored(Theme::kMuted, "%s", a_k);
				ImGui::TableSetColumnIndex(1);
				ImGui::TextUnformatted(a_v.c_str());
			};
			row(Tr("Language", "Язык"), lang);
			if (const BundleInfo* b = bundleId_.empty() ? nullptr : FindBundle(bundleId_)) {
				row(Tr("Ready-made look", "Готовый набор"), GetUiLanguage() == UiLang::Russian && !b->nameRu.empty() ? b->nameRu : b->nameEn.empty() ? b->id : b->nameEn);
			}
			row(Tr("HUD", "HUD"), draft_.hudEnabled ? std::string(on) + "  (" + draft_.activePreset + ")" : std::string(off));
			if (draft_.hudEnabled) row(Tr("HUD skin", "Скин HUD"), hudSkin_.empty() ? Fmt(Tr("The preset's own (%s)", "Свой у пресета (%s)"), presetSkin_.empty() ? std::string("-") : presetSkin_) : hudSkin_);
			if (draft_.hudEnabled) {
				int hidden = 0;
				for (const auto& v : kVanilla) hidden += (vanilla_.*(v.flag)) ? 1 : 0;
				char buf[128];
				std::snprintf(buf, sizeof(buf), Tr("%d of %d", "%d из %d"), hidden, kVanillaCount);
				row(Tr("Vanilla HUD hidden", "Скрыто ванильного HUD"), buf);
			}
			row(Tr("Inventory", "Инвентарь"), draft_.inventoryEnabled ? on : off);
			if (draft_.inventoryEnabled) {
				const char* bags[] = { Tr("below", "снизу"), Tr("a column on the right", "колонкой справа"), Tr("a column on the left", "колонкой слева") };
				row(Tr("The bag", "Сумка"), bags[std::clamp(draft_.inventoryBagLayout, 0, 2)]);
			}
			{
				char buf[128];
				std::snprintf(buf, sizeof(buf), Tr("%d of %d", "%d из %d"), menus, kMenuCount);
				row(Tr("Replaced menus", "Заменённые меню"), buf);
			}
			row(Tr("Looting", "Лут"), kLootModes[std::clamp(draft_.lootMode, 0, 3)]());
			row(Tr("Window style", "Стиль окон"), draft_.uiTheme == 1 ? Tr("Slate (cool, cyan)", "Сланец (холодный, бирюзовый)") : Tr("Hearth (warm, dark)", "Очаг (тёплый, тёмный)"));
			if (draft_.inventoryEnabled) row(Tr("Inventory window skin", "Скин окон инвентаря"), draft_.menuSkin);
			ImGui::EndTable();
		}
		ImGui::Spacing();
		ImGui::Spacing();
		ImGui::TextWrapped("%s", Fmt(Tr("Studio: %s - the HUD's layout and look, and every setting.",
			"Студия: %s - раскладка и вид HUD, все настройки."), KeyName(draft_.toggleEditorKey)).c_str());
		if (draft_.inventoryEnabled) {
			ImGui::TextWrapped("%s", Fmt(Tr("Elerium inventory: %s", "Инвентарь Elerium: %s"), KeyName(draft_.toggleInventoryKey)).c_str());
		}
		ImGui::Spacing();
		Muted(Tr("This wizard opens again from Settings > General > Setup wizard.",
			"Этот мастер снова открывается: Настройки > Общее > Мастер настройки."));
	}
}
