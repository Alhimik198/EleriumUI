#include "UI/EditorWindow.h"
#include "Core/Config.h"
#include "Core/SessionManager.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/HudTypes.h"
#include "UI/EditorPanels.h"
#include "UI/Localization.h"
#include "UI/Theme.h"
#include "UI/WheelCombo.h"

// Studio's right panel for the selected widget: what is changed often on top, everything else folded under
// "In detail". And the menu of a right click on a widget, on the canvas or in the list.

namespace Elerium::UI
{
	namespace
	{
		bool ColorEditRow(const char* a_label, ImVec4& a_col)
		{
			return ImGui::ColorEdit4(a_label, &a_col.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoInputs);
		}

		template <class E, class Name>
		bool EnumCombo(const char* a_label, E& a_v, E a_last, Name&& a_name)
		{
			bool changed = false;
			if (UI::BeginComboW(a_label, a_name(a_v))) {
				for (int i = 0; i <= static_cast<int>(a_last); ++i) {
					const auto e = static_cast<E>(i);
					if (UI::ComboItem(a_name(e), e == a_v)) {
						a_v = e;
						changed = true;
					}
				}
				UI::EndComboW();
			}
			return changed;
		}

		// Style clipboard: copy a widget's look, paste it on another or on many at once.
		struct StyleClip
		{
			bool                have{ false };
			std::string         from;
			HUD::WidgetStyle    style;
			HUD::BarShape       shape{ HUD::BarShape::Rounded };
			HUD::FillDirection  dir{ HUD::FillDirection::LeftToRight };
			HUD::TextLayout     text{};
			float               width{ 0.0f };
			float               height{ 0.0f };
		};
		StyleClip g_clip;
		bool      g_pasteColours = false;  // also the fill colours (red health onto mana is rarely wanted)
		bool      g_pasteSize = false;

		// Drawn as one progress bar (BarPrimitives::DrawProgressBar): the shape, fill and text settings
		// mean something. The stealth meter and an SDK widget are bars too.
		bool DrawsAsBar(HUD::WidgetKind a_k)
		{
			using K = HUD::WidgetKind;
			switch (a_k) {
			case K::HealthBar:
			case K::MagickaBar:
			case K::StaminaBar:
			case K::ShoutCooldown:
			case K::TargetBar:
			case K::CustomGlobalBar:
			case K::ActorValueBar:
			case K::SurvivalBar:
			case K::WeaponChargeBar:
			case K::OxygenBar:
			case K::XpProgressBar:
			case K::BossBar:
			case K::StealthIndicator:
			case K::ExternalPluginWidget:
				return true;
			default:
				return false;
			}
		}

		// bars and the companions' rows of bars ("All bars" in Apply style to...)
		bool IsBarKind(HUD::WidgetKind a_k)
		{
			return DrawsAsBar(a_k) || a_k == HUD::WidgetKind::CompanionBars;
		}

		// the fill is a value that can be "damaged" / below a threshold (the stealth meter keeps no such value)
		bool HasFillValue(HUD::WidgetKind a_k)
		{
			return DrawsAsBar(a_k) && a_k != HUD::WidgetKind::StealthIndicator;
		}

		bool IsEquipKind(HUD::WidgetKind a_k)
		{
			return a_k == HUD::WidgetKind::EquipmentSummary || a_k == HUD::WidgetKind::EquipSlotWidget;
		}

		// equipment drawn as the four diamonds: in the Tab menu's skin, not the widget's colours
		bool IsEquipCross(const HUD::HudWidgetConfig& a_w)
		{
			return IsEquipKind(a_w.kind) && a_w.itemOpts.displayMode != HUD::DisplayMode::SlotSquares &&
			       (a_w.itemOpts.displayMode == HUD::DisplayMode::DiamondCross || a_w.itemOpts.slotTarget == HUD::EquipSlotTarget::LoadoutCross);
		}

		bool IsPctVisibility(HUD::VisibilityMode a_m)
		{
			using V = HUD::VisibilityMode;
			return a_m == V::WhenDamaged || a_m == V::InCombatOrDamaged || a_m == V::BelowThreshold || a_m == V::AboveThreshold;
		}

		bool IsVitalKind(HUD::WidgetKind a_k)
		{
			return a_k == HUD::WidgetKind::HealthBar || a_k == HUD::WidgetKind::MagickaBar || a_k == HUD::WidgetKind::StaminaBar;
		}

		// The look of a_src onto a_dst. Its own fill colours stay unless asked, and a bar never
		// becomes a ring (or the other way round) by accident.
		void ApplyLook(HUD::HudWidgetConfig& a_dst, const HUD::WidgetStyle& a_style, HUD::BarShape a_shape, HUD::FillDirection a_dir,
			HUD::TextLayout a_text, float a_w, float a_h, bool a_colours, bool a_size)
		{
			const auto keepStart = a_dst.style.fillColorStart;
			const auto keepMid = a_dst.style.fillColorMid;
			const auto keepEnd = a_dst.style.fillColorEnd;
			const HUD::WidgetStyle own = a_dst.style;
			a_dst.style = a_style;
			if (HUD::IsRadialShape(a_shape) != HUD::IsRadialShape(a_dst.barShape)) {
				// a bar's look onto a round gauge (or the other way): the shape's own details stay
				a_dst.style.rounding = own.rounding;
				a_dst.style.skewDeg = own.skewDeg;
				a_dst.style.segments = own.segments;
				a_dst.style.sliceMargin = own.sliceMargin;
				a_dst.style.bgTexturePath = own.bgTexturePath;
				a_dst.style.frameTexturePath = own.frameTexturePath;
				a_dst.style.radialThickness = own.radialThickness;
				a_dst.style.radialStartAngleDeg = own.radialStartAngleDeg;
			}
			if (!a_colours) {
				a_dst.style.fillColorStart = keepStart;
				a_dst.style.fillColorMid = keepMid;
				a_dst.style.fillColorEnd = keepEnd;
			}
			if (!IsBarKind(a_dst.kind)) {
				// a panel (compass, lists, slots): no bar shape, fill direction or text layout of its own;
				// it takes only the corners - those it showed with the source's shape
				const float ownRound = a_dst.barShape == HUD::BarShape::Rounded ? own.rounding : 0.0f;
				a_dst.style.rounding = a_shape == HUD::BarShape::Rounded ? a_style.rounding : HUD::IsRadialShape(a_shape) ? ownRound : 0.0f;
				a_dst.barShape = HUD::BarShape::Rounded;
				if (a_size && a_w > 0.0f && a_h > 0.0f && !HUD::IsSlotSquares(a_dst)) {
					a_dst.width = a_w;
					a_dst.height = a_h;
				}
				return;
			}
			if (HUD::IsRadialShape(a_shape) == HUD::IsRadialShape(a_dst.barShape)) {
				a_dst.barShape = a_shape;
				a_dst.fillDir = a_dir;
			}
			a_dst.textLayout = a_text;
			if (a_size && a_w > 0.0f && a_h > 0.0f) {
				a_dst.width = a_w;
				a_dst.height = a_h;
			}
		}

		void CopyLook(const HUD::HudWidgetConfig& a_w)
		{
			g_clip.have = true;
			g_clip.from = HUD::WidgetLabel(a_w.label);
			g_clip.style = a_w.style;
			g_clip.shape = a_w.barShape;
			g_clip.dir = a_w.fillDir;
			g_clip.text = a_w.textLayout;
			g_clip.width = a_w.width;
			g_clip.height = a_w.height;
		}

		void PasteLook(HUD::HudWidgetConfig& a_w)
		{
			ApplyLook(a_w, g_clip.style, g_clip.shape, g_clip.dir, g_clip.text, g_clip.width, g_clip.height, g_pasteColours, g_pasteSize);
		}
	}

	void EditorWindow::RenderWidgetMenu(const HUD::HudWidgetConfig& a_w)
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto  edit = [&](auto a_fn) {
			engine->WithPresetWrite([id = a_w.id, a_fn](HUD::HudPreset& p) {
				for (auto& w : p.widgets) {
					if (w.id == id) a_fn(w);
				}
			});
		};
		ImGui::TextColored(Theme::kAccent, "%s", HUD::WidgetLabel(a_w.label));
		ImGui::Separator();
		if (ImGui::MenuItem(a_w.enabled ? Tr("Hide", "Скрыть") : Tr("Show", "Показать"))) edit([on = !a_w.enabled](HUD::HudWidgetConfig& w) { w.enabled = on; });
		if (ImGui::MenuItem(Tr("Lock in place", "Закрепить на месте"), nullptr, a_w.locked)) edit([on = !a_w.locked](HUD::HudWidgetConfig& w) { w.locked = on; });
		if (ImGui::MenuItem(Tr("Duplicate", "Дублировать"))) engine->DuplicateSelectedWidget();
		ImGui::Separator();
		if (ImGui::MenuItem(Tr("Copy style", "Копировать стиль"))) CopyLook(a_w);
		if (ImGui::MenuItem(Tr("Paste style", "Вставить стиль"), nullptr, false, g_clip.have)) edit([](HUD::HudWidgetConfig& w) { PasteLook(w); });
		if (ImGui::MenuItem(Tr("Bring to the front", "На передний план"))) engine->MoveSelectedZOrder(1);
		if (ImGui::MenuItem(Tr("Send to the back", "На задний план"))) engine->MoveSelectedZOrder(-1);
		ImGui::Separator();
		if (ImGui::MenuItem(Tr("As it was in the ready-made preset", "Как было в готовом пресете"), nullptr, false, engine->CanResetWidget())) engine->ResetSelectedWidget();
		if (ImGui::MenuItem(Tr("Delete", "Удалить"), "Delete")) engine->DeleteSelectedWidget();
	}

	void EditorWindow::RenderInspector()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto* session = Core::SessionManager::GetSingleton();
		const auto preset = engine->GetPresetCopy();
		const auto it = std::ranges::find(preset.widgets, engine->GetSelectedWidgetId(), &HUD::HudWidgetConfig::id);
		if (it == preset.widgets.end()) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Click a widget on the screen or in the list on the left. Drag it to move, its handles to resize; right click for more.",
				"Щёлкните виджет на экране или в списке слева. Тащите, чтобы сдвинуть, за ручки - чтобы изменить размер; правая кнопка - ещё действия."));
			ImGui::PopTextWrapPos();
			return;
		}

		HUD::HudWidgetConfig edited = *it;
		bool dirtyEdit = false;
		std::optional<HUD::AnchorPoint> reanchor;
		bool flip = false;
		// one undo step per edit: the first change of a drag / slider / colour pick pushes it, the rest
		// of the same drag does not
		const bool pushUndo = undoArmed_;

		using K = HUD::WidgetKind;
		const auto k = edited.kind;
		// Each kind shows only what its drawing reads:
		//  bar     - one progress bar (vitals, target, boss, own bars, stealth, SDK): shape, fill, text;
		//  rows    - companions: a row of bars each (text inside, no damage trail, own icons);
		//  panel   - compass, lists, info, feed, equipment tiles: background, corners, border, text;
		//  squares - quick slots / equipment as squares; cross - equipment in the Tab menu's skin.
		const bool bar = DrawsAsBar(k);
		const bool companions = k == K::CompanionBars;
		const bool barLike = bar || companions;
		const bool stealth = k == K::StealthIndicator;
		const bool squares = HUD::IsSlotSquares(edited);
		const bool cross = IsEquipCross(edited);
		const bool trail = bar && !stealth;  // a value that drops: not the stealth meter, not companions' rows
		const bool item = k == K::EquipmentSummary || k == K::EquipSlotWidget || k == K::ActiveEffectsList || k == K::QuickSlotBar;
		const bool compass = k == K::CompassStrip;
		const bool external = k == K::ExternalPluginWidget;
		const bool data = k == K::CustomGlobalBar || k == K::ActorValueBar || k == K::SurvivalBar || k == K::WeaponChargeBar;

		// --- what it is
		ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.15f);
		ImGui::TextColored(Theme::kAccent, "%s", HUD::WidgetLabel(edited.label));
		ImGui::PopFont();
		if (std::string_view(HUD::WidgetLabel(edited.label)) != HUD::WidgetKindTitle(k)) ImGui::TextColored(Theme::kMuted, "%s", HUD::WidgetKindTitle(k));
		dirtyEdit |= ImGui::Checkbox(Tr("Shown", "Показывать"), &edited.enabled);
		ImGui::SameLine();
		if (ImGui::Button(Tr("Actions...", "Действия..."))) ImGui::OpenPopup("##wactions");
		if (ImGui::BeginPopup("##wactions")) {
			RenderWidgetMenu(*it);
			ImGui::EndPopup();
		}
		// the simple mode: how large and how see-through; the rest when asked for
		const bool simple = Core::ConfigManager::GetSingleton()->Get().simpleMode;
		if (simple) {
			ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.48f);
			dirtyEdit |= ImGui::SliderFloat(Tr("Scale##brief", "Масштаб##brief"), &edited.scale, 0.4f, 3.0f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
			dirtyEdit |= ImGui::SliderFloat(Tr("Font Scale##brief", "Размер шрифта##brief"), &edited.style.fontScale, 0.5f, 2.5f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
			ImGui::PopItemWidth();
			ImGui::Checkbox(Tr("Every setting of this widget", "Все настройки этого виджета"), &allOfWidget_);
		}
		if (!simple || allOfWidget_) {
		ImGui::BeginChild("##inspector", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
		ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.48f);

		// ------------------------------------------------------------------ the look
		ImGui::SeparatorText(Tr("Look", "Вид"));
		if (barLike) dirtyEdit |= EnumCombo(Tr("Shape", "Форма"), edited.barShape, static_cast<HUD::BarShape>(static_cast<int>(HUD::BarShape::COUNT) - 1), HUD::BarShapeName);
		// the two "fill" colours: what each kind paints with them (none for the feed and quick slots)
		const char* colA = nullptr;
		const char* colB = nullptr;
		if (stealth) {
			colA = Tr("Colour when hidden", "Цвет: скрыт");
			colB = Tr("Colour when detected", "Цвет: обнаружен");
		} else if (barLike) {
			colA = Tr("Fill colour", "Цвет заливки");
			colB = Tr("Fill, the far end", "Заливка, дальний край");
		} else if (compass) {
			colA = Tr("Main directions (N, E, S, W)", "Стороны света (С, В, Ю, З)");
			colB = Tr("Pointer", "Указатель");
		} else if (k == K::ActiveEffectsList) {
			colA = Tr("Buffs", "Положительные");
			colB = Tr("Debuffs", "Отрицательные");
		} else if (k == K::PlayerInfoClock || k == K::PerfStats) {
			colA = Tr("First line", "Первая строка");
		} else if (IsEquipKind(k) && !squares) {
			colA = Tr("Enchantment charge", "Заряд зачарования");
		}
		if (colA) dirtyEdit |= ColorEditRow(colA, edited.style.fillColorStart);
		if (colB) dirtyEdit |= ColorEditRow(colB, edited.style.fillColorEnd);
		if (!cross) {
			dirtyEdit |= ColorEditRow(Tr("Background", "Фон"), edited.style.bgColor);
			dirtyEdit |= ColorEditRow(Tr("Border Color", "Рамка"), edited.style.borderColor);
			dirtyEdit |= ColorEditRow(Tr("Text Color", "Текст"), edited.style.textColor);
		} else {
			ImGui::TextDisabled("%s", Tr("The cross takes its colours from the Tab menu's skin.", "Цвета креста берутся из скина Tab-меню."));
		}
		// the look of this widget onto others in one click
		if (ImGui::Button(Tr("Copy style", "Копировать стиль"))) CopyLook(edited);
		ImGui::SameLine();
		ImGui::BeginDisabled(!g_clip.have);
		if (ImGui::Button(Tr("Paste style", "Вставить стиль"))) {
			PasteLook(edited);
			dirtyEdit = true;
		}
		ImGui::EndDisabled();
		if (g_clip.have && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s: %s", Tr("Copied from", "Скопировано из"), g_clip.from.c_str());
		if (ImGui::Button(Tr("Apply this style to...", "Применить этот стиль к..."))) ImGui::OpenPopup("##applyto");
		if (ImGui::BeginPopup("##applyto")) {
			ImGui::Checkbox(Tr("with fill colours", "вместе с цветами заливки"), &g_pasteColours);
			ImGui::Checkbox(Tr("with size", "вместе с размером"), &g_pasteSize);
			ImGui::Separator();
			auto applyWhere = [&](auto a_pred) {
				const HUD::HudWidgetConfig src = edited;
				const bool col = g_pasteColours, sz = g_pasteSize;
				engine->WithPresetWrite([src, col, sz, a_pred](HUD::HudPreset& p) {
					for (auto& w : p.widgets) {
						if (w.id != src.id && a_pred(w)) ApplyLook(w, src.style, src.barShape, src.fillDir, src.textLayout, src.width, src.height, col, sz);
					}
				});
			};
			if (ImGui::Selectable(Tr("Health, magicka and stamina", "Здоровье, магия и запас сил"))) applyWhere([](const HUD::HudWidgetConfig& w) { return IsVitalKind(w.kind); });
			if (ImGui::Selectable(Tr("All bars", "Все полосы"))) applyWhere([](const HUD::HudWidgetConfig& w) { return IsBarKind(w.kind); });
			if (ImGui::Selectable(Tr("Every widget", "Все виджеты"))) applyWhere([](const HUD::HudWidgetConfig&) { return true; });
			ImGui::Separator();
			for (const auto& w : preset.widgets) {
				if (w.id == edited.id) continue;
				if (ImGui::Selectable(std::format("{}##apply_{}", HUD::WidgetLabel(w.label), w.id).c_str())) {
					const std::string id = w.id;
					applyWhere([id](const HUD::HudWidgetConfig& x) { return x.id == id; });
				}
			}
			ImGui::EndPopup();
		}

		// ------------------------------------------------------------------ size and text
		ImGui::SeparatorText(Tr("Size and text", "Размер и текст"));
		if (squares) {
			// the box follows the slots (their size below, or the frame's handles)
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextDisabled("%s", Tr("The size follows the slots: the slot size below, or drag the frame's handles.", "Размер идёт от слотов: размер слота ниже или ручки рамки."));
			ImGui::PopTextWrapPos();
		} else {
			dirtyEdit |= ImGui::DragFloat(Tr("Width", "Ширина"), &edited.width, 1.0f, 6.0f, 2400.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			dirtyEdit |= ImGui::DragFloat(Tr("Height", "Высота"), &edited.height, 0.5f, 6.0f, 900.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
		}
		dirtyEdit |= ImGui::SliderFloat(Tr("Scale", "Масштаб"), &edited.scale, 0.4f, 3.0f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
		dirtyEdit |= ImGui::SliderFloat(Tr("Font Scale", "Размер шрифта"), &edited.style.fontScale, 0.5f, 2.5f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
		if (bar) dirtyEdit |= EnumCombo(Tr("Text Layout", "Размещение текста"), edited.textLayout, HUD::TextLayout::Right, HUD::TextLayoutName);
		if (barLike) {
			dirtyEdit |= ImGui::Checkbox(Tr("Show Numbers", "Числа"), &edited.style.showValueNumbers);
			ImGui::SameLine();
			dirtyEdit |= ImGui::Checkbox(Tr("Show %", "Проценты"), &edited.style.showPercent);
		}

		// ------------------------------------------------------------------ what it shows
		{
			// what a widget of this kind shows (each kind has its own few)
			auto& ko = edited.kindOpts;
			auto rows = [&](const char* a_what) {
				ImGui::SetNextItemWidth(160);
				dirtyEdit |= ImGui::SliderInt(a_what, &ko.maxRows, 0, 12, ko.maxRows == 0 ? Tr("as fit", "сколько влезет") : "%d");
			};
			auto spacing = [&]() {
				ImGui::SetNextItemWidth(160);
				dirtyEdit |= ImGui::SliderFloat(Tr("Row spacing", "Между строками"), &ko.rowSpacing, -1.0f, 24.0f, ko.rowSpacing < 0.0f ? Tr("auto", "авто") : "%.0f px");
				if (ko.rowSpacing > -1.0f && ko.rowSpacing < 0.0f) ko.rowSpacing = 0.0f;
			};
			const bool any = k == K::TargetBar || k == K::BossBar || k == K::ShoutCooldown || k == K::XpProgressBar || k == K::StealthIndicator ||
			                 k == K::PlayerInfoClock || k == K::NotificationFeed || k == K::EventBanner || k == K::CompanionBars || k == K::PerfStats;
			if (any || item || compass || external || data) ImGui::SeparatorText(Tr("What it shows", "Что показывает"));
			if (k == K::TargetBar) {
				dirtyEdit |= ImGui::Checkbox(Tr("Name", "Имя"), &ko.showName);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Level", "Уровень"), &ko.showLevel);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Green when not hostile", "Зелёная, если не враг"), &ko.recolorFriendly);
			} else if (k == K::BossBar) {
				dirtyEdit |= ImGui::Checkbox(Tr("Name", "Имя"), &ko.showName);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Level", "Уровень"), &ko.showLevel);
			} else if (k == K::ShoutCooldown) {
				dirtyEdit |= ImGui::Checkbox(Tr("Shout's name", "Название крика"), &ko.showName);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Cooldown / ready", "Откат / готов"), &ko.showCooldown);
			} else if (k == K::XpProgressBar) {
				dirtyEdit |= ImGui::Checkbox(Tr("Level", "Уровень"), &ko.showLevel);
			} else if (k == K::StealthIndicator) {
				dirtyEdit |= ImGui::Checkbox(Tr("State (hidden / caution / detected)", "Состояние (скрыт / настороже / обнаружен)"), &ko.showStateText);
				ImGui::TextDisabled("%s", Tr("The percentage: Show Numbers / Show %.", "Процент: «Числа» / «Проценты»."));
			} else if (k == K::PlayerInfoClock) {
				dirtyEdit |= ImGui::Checkbox(Tr("Time", "Время"), &ko.showTime);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Level", "Уровень"), &ko.showLevel);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Date", "Дата"), &ko.showDate);
				dirtyEdit |= ImGui::Checkbox(Tr("Gold", "Золото"), &ko.showGold);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Carry weight", "Вес"), &ko.showWeight);
			} else if (k == K::NotificationFeed) {
				rows(Tr("Rows", "Строк"));
				dirtyEdit |= ImGui::Checkbox(Tr("Newest on top", "Новые сверху"), &ko.newestFirst);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Icons", "Иконки"), &ko.showIcons);
				spacing();
			} else if (k == K::EventBanner) {
				dirtyEdit |= ImGui::Checkbox(Tr("Quests and objectives", "Задания и цели"), &ko.evQuests);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Skills", "Навыки"), &ko.evSkills);
				dirtyEdit |= ImGui::Checkbox(Tr("Places found", "Открытые места"), &ko.evPlaces);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Words of power, dragon souls", "Слова силы, души драконов"), &ko.evWords);
				ImGui::SetNextItemWidth(160);
				dirtyEdit |= ImGui::SliderFloat(Tr("Seconds each stays", "Секунд на каждое"), &ko.evSeconds, 0.0f, 15.0f, ko.evSeconds < 0.5f ? Tr("time to read it", "сколько нужно прочесть") : "%.1f");
				if (ko.evSeconds < 0.5f) ko.evSeconds = 0.0f;
				ImGui::TextDisabled("%s", Tr("The box grows for a long list of objectives.", "Для длинного списка целей рамка растёт сама."));
			} else if (k == K::CompanionBars) {
				rows(Tr("Rows", "Строк"));
				dirtyEdit |= ImGui::Checkbox(Tr("Summoned creatures", "Призванные существа"), &ko.showSummons);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Names", "Имена"), &ko.showName);
				ImGui::SameLine();
				dirtyEdit |= ImGui::Checkbox(Tr("Icons", "Иконки"), &ko.showIcons);
				spacing();
				ImGui::TextDisabled("%s", Tr("Health as numbers / %: Show Numbers / Show %.", "Здоровье числами / в %: «Числа» / «Проценты»."));
			} else if (k == K::PerfStats) {
				ImGui::SetNextItemWidth(160);
				dirtyEdit |= ImGui::SliderInt(Tr("Lines", "Строк"), &ko.maxRows, 0, 3, ko.maxRows == 0 ? Tr("all", "все") : "%d");
			}
		}
		if (k == K::WeaponChargeBar) dirtyEdit |= ImGui::Checkbox(Tr("Left-hand weapon", "Оружие в левой руке"), &edited.dataBinding.weaponLeftHand);
		if (item) EditorPanels::RenderItemWidgetInspector(edited, dirtyEdit);
		if (compass) {
			EditorPanels::RenderCompassOptionsInspector(edited, dirtyEdit);
			if (ImGui::TreeNode(Tr("Marks on the compass", "Метки на компасе"))) {
				EditorPanels::RenderCompassMarkersInspector(edited, dirtyEdit);
				ImGui::TreePop();
			}
		}
		if (external) EditorPanels::RenderExternalWidgetInspector(edited, dirtyEdit);
		if (data) EditorPanels::RenderDataBindingInspector(edited, dirtyEdit);

		// ------------------------------------------------------------------ when it shows
		ImGui::SeparatorText(Tr("When it shows", "Когда показывать"));
		if (UI::BeginComboW(Tr("Show Condition", "Условие показа"), HUD::VisibilityModeName(edited.visibility.mode))) {
			for (int i = 0; i <= static_cast<int>(HUD::VisibilityMode::HasCompanions); ++i) {
				const auto vm = static_cast<HUD::VisibilityMode>(i);
				// "when damaged" / thresholds read the fill: a widget without one stays at 100 %
				if (IsPctVisibility(vm) && !HasFillValue(k) && vm != edited.visibility.mode) continue;
				if (UI::ComboItem(HUD::VisibilityModeName(vm), vm == edited.visibility.mode)) {
					edited.visibility.mode = vm;
					dirtyEdit = true;
				}
			}
			UI::EndComboW();
		}
		if (IsPctVisibility(edited.visibility.mode) && !HasFillValue(k)) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(Theme::kBad, "%s", Tr("This widget has no fill value: this condition never changes. Pick another.",
				"У этого виджета нет заполнения: условие никогда не меняется. Выберите другое."));
			ImGui::PopTextWrapPos();
		}
		if (edited.visibility.mode == HUD::VisibilityMode::BelowThreshold || edited.visibility.mode == HUD::VisibilityMode::AboveThreshold) {
			float pct = edited.visibility.thresholdPct * 100.0f;
			if (ImGui::SliderFloat(Tr("Threshold", "Порог"), &pct, 5.0f, 99.0f, "%.0f %%", ImGuiSliderFlags_AlwaysClamp)) {
				edited.visibility.thresholdPct = pct / 100.0f;
				dirtyEdit = true;
			}
		}
		dirtyEdit |= ImGui::Checkbox(Tr("Hide in Menus", "Скрывать в меню"), &edited.visibility.hideInMenus);
		ImGui::SameLine();
		dirtyEdit |= ImGui::Checkbox(Tr("Hide in Dialogue", "Скрывать в диалоге"), &edited.visibility.hideInDialogue);

		// ------------------------------------------------------------------ everything else
		ImGui::Spacing();
		if (ImGui::CollapsingHeader(Tr("In detail", "Подробно"))) {
			if (ImGui::TreeNode(Tr("Name and place", "Название и место"))) {
				dirtyEdit |= ImGui::InputText(Tr("Label", "Название"), &edited.label);
				dirtyEdit |= ImGui::Checkbox(Tr("Lock Position", "Зафиксировать"), &edited.locked);
				auto anchor = edited.anchor;
				if (EnumCombo(Tr("Anchor Point", "Точка привязки"), anchor, HUD::AnchorPoint::BottomRight, HUD::AnchorPointName)) reanchor = anchor;
				dirtyEdit |= ImGui::DragFloat(Tr("Offset X", "Смещение X"), &edited.offsetX, 1.0f, -2000.0f, 2000.0f, "%.1f");
				dirtyEdit |= ImGui::DragFloat(Tr("Offset Y", "Смещение Y"), &edited.offsetY, 1.0f, -2000.0f, 2000.0f, "%.1f");
				if (ImGui::Button(Tr("Turn: across / upright", "Повернуть: вдоль / стоймя"))) flip = true;
				ImGui::TreePop();
			}
			if (ImGui::TreeNode(Tr("Shape and effects", "Форма и эффекты"))) {
				if (barLike) {
					dirtyEdit |= EnumCombo(Tr("Fill Direction", "Направление"), edited.fillDir, HUD::FillDirection::VerticalCenterOut, HUD::FillDirectionName);
					if (edited.barShape == HUD::BarShape::Skewed) {
						dirtyEdit |= ImGui::SliderFloat(Tr("Skew Angle", "Скос (град.)"), &edited.style.skewDeg, -25.0f, 25.0f, "%.1f");
					} else if (edited.barShape == HUD::BarShape::Rounded) {
						dirtyEdit |= ImGui::SliderFloat(Tr("Rounding", "Скругление"), &edited.style.rounding, 0.0f, 24.0f, "%.1f");
					} else if (edited.barShape == HUD::BarShape::Segmented || edited.barShape == HUD::BarShape::Dots) {
						dirtyEdit |= ImGui::SliderInt(edited.barShape == HUD::BarShape::Dots ? Tr("Pips", "Точек") : Tr("Segments", "Деления"), &edited.style.segments, 2, 32);
					} else if (HUD::IsRadialShape(edited.barShape)) {
						dirtyEdit |= ImGui::SliderFloat(Tr("Ring Thickness", "Толщина кольца"), &edited.style.radialThickness, 2.0f, 36.0f, "%.1f");
						if (edited.barShape == HUD::BarShape::RadialRing) {
							dirtyEdit |= ImGui::SliderFloat(Tr("Start Angle", "Начальный угол"), &edited.style.radialStartAngleDeg, -180.0f, 180.0f, "%.0f deg");
						}
					}
				} else if (!squares && !cross) {
					// a panel's corners: drawn only with the (hidden) Rounded shape, so the slider shows what is
					// drawn and setting it makes the shape Rounded (a preset's Skewed compass had square corners)
					float r = edited.barShape == HUD::BarShape::Rounded ? edited.style.rounding : 0.0f;
					if (ImGui::SliderFloat(Tr("Rounding", "Скругление"), &r, 0.0f, 24.0f, "%.1f")) {
						edited.style.rounding = r;
						edited.barShape = HUD::BarShape::Rounded;
						dirtyEdit = true;
					}
				}
				if (!cross) {
					// a square's edge is never thinner than 1 px
					const float least = squares ? 1.0f : 0.0f;
					float       b = std::max(least, edited.style.borderThickness);
					if (ImGui::SliderFloat(Tr("Border Size", "Толщина рамки"), &b, least, 6.0f, "%.1f")) {
						edited.style.borderThickness = b;
						dirtyEdit = true;
					}
				}
				if (barLike && !stealth) {
					dirtyEdit |= EnumCombo(Tr("Gradient", "Градиент"), edited.style.gradient, static_cast<HUD::GradientMode>(static_cast<int>(HUD::GradientMode::COUNT) - 1), HUD::GradientModeName);
					if (edited.style.gradient == HUD::GradientMode::ThreeStop) {
						dirtyEdit |= ColorEditRow(Tr("Fill Middle (alpha 0 = auto)", "Середина (альфа 0 = авто)"), edited.style.fillColorMid);
					}
				}
				if (barLike) {
					dirtyEdit |= ImGui::Checkbox(Tr("Gloss", "Глянец"), &edited.style.gloss);
					ImGui::SameLine();
					dirtyEdit |= ImGui::Checkbox(Tr("Sheen", "Блик"), &edited.style.sheen);
					ImGui::SameLine();
					dirtyEdit |= ImGui::Checkbox(Tr("Glow", "Свечение"), &edited.style.glow);
					dirtyEdit |= ImGui::Checkbox(Tr("Bright edge", "Яркий край"), &edited.style.leadingEdge);
					ImGui::SameLine();
					dirtyEdit |= ImGui::Checkbox(Tr("Ticks 25/50/75", "Метки 25/50/75"), &edited.style.ticks);
				}
				if (barLike && !stealth) {
					dirtyEdit |= ImGui::Checkbox(Tr("Pulse Low", "Пульсация малого запаса"), &edited.style.pulseWhenLow);
					if (edited.style.pulseWhenLow) {
						float lowPct = edited.style.lowThreshold * 100.0f;
						if (ImGui::SliderFloat(Tr("\"Low\" below", "«Мало» ниже"), &lowPct, 1.0f, 75.0f, "%.0f %%")) {
							edited.style.lowThreshold = lowPct / 100.0f;
							dirtyEdit = true;
						}
					}
				}
				if (trail) {
					dirtyEdit |= ImGui::Checkbox(Tr("Phantom Trail", "Фантом урона"), &edited.style.enablePhantom);
					if (edited.style.enablePhantom) {
						dirtyEdit |= ColorEditRow(Tr("Phantom Color", "Фантомная полоса"), edited.style.phantomColor);
						dirtyEdit |= ImGui::SliderFloat(Tr("Trail hold (s)", "Задержка следа (с)"), &edited.style.phantomHoldSec, 0.0f, 2.0f, "%.2f");
						dirtyEdit |= ImGui::SliderFloat(Tr("Trail speed", "Скорость следа"), &edited.style.phantomSpeed, 0.2f, 8.0f, "%.1f");
					}
				}
				ImGui::TreePop();
			}
			if ((barLike || (!squares && !cross)) && ImGui::TreeNode(Tr("Text##detail", "Текст##detail"))) {
				if (barLike) {
					// spacing of the text: from the bar (outside layouts) and from its ends (inside); -1 = built-in.
					// Companions' rows always carry their text inside.
					const bool outside = !companions && (edited.textLayout == HUD::TextLayout::Above || edited.textLayout == HUD::TextLayout::Below ||
					                                     edited.textLayout == HUD::TextLayout::Left || edited.textLayout == HUD::TextLayout::Right);
					if (outside) {
						dirtyEdit |= ImGui::SliderFloat(Tr("Text gap from the bar", "Отступ текста от полосы"), &edited.style.textGap, -1.0f, 40.0f,
							edited.style.textGap < 0.0f ? Tr("auto", "авто") : "%.0f px");
					}
					dirtyEdit |= ImGui::SliderFloat(Tr("Text inset from the ends", "Отступ текста от краёв"), &edited.style.textInset, -1.0f, 40.0f,
						edited.style.textInset < 0.0f ? Tr("auto", "авто") : "%.0f px");
					if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Inside the bar: from its ends. Above / below: from its sides. -1 (far left) = automatic.",
						"Внутри полосы: от её концов. Сверху / снизу: от её краёв. Крайнее левое значение = автоматически."));
					if (edited.style.textGap > -1.0f && edited.style.textGap < 0.0f) edited.style.textGap = 0.0f;
					if (edited.style.textInset > -1.0f && edited.style.textInset < 0.0f) edited.style.textInset = 0.0f;
				}
				if (!squares && !cross) dirtyEdit |= ImGui::Checkbox(Tr("Shadow", "Тень текста"), &edited.style.showTextShadow);
				ImGui::TreePop();
			}
			if (barLike && ImGui::TreeNode(Tr("Pictures", "Картинки"))) {
				if (trail) {
					// a bar's icon of its own: an icon key (health, hunger...) or a picture (Textures/, Icons/, Data/)
					dirtyEdit |= ImGui::InputTextWithHint(Tr("Own icon", "Своя иконка"), Tr("key or .png - empty: the kind's", "ключ или .png - пусто: по виду"),
						&edited.itemOpts.customIconPath);
				}
				dirtyEdit |= ImGui::InputTextWithHint(Tr("BG Texture (.png/.dds)", "Текстура фона"), "bar_bg.png", &edited.style.bgTexturePath);
				dirtyEdit |= ImGui::InputTextWithHint(Tr("Frame Texture (.png/.dds)", "Текстура рамки"), "bar_frame.png", &edited.style.frameTexturePath);
				dirtyEdit |= ImGui::SliderFloat(Tr("Frame corners (9-slice)", "Углы рамки (9-slice)"), &edited.style.sliceMargin, 0.0f, 32.0f, "%.0f px");
				ImGui::TreePop();
			}
			if (ImGui::TreeNode(Tr("Opacity and rules", "Прозрачность и правила"))) {
				dirtyEdit |= ImGui::SliderFloat(Tr("Opacity when shown", "Непрозрачность, когда виден"), &edited.visibility.maxOpacity, 0.0f, 1.0f, "%.2f");
				dirtyEdit |= ImGui::SliderFloat(Tr("Opacity when not", "Непрозрачность, когда скрыт"), &edited.visibility.minOpacity, 0.0f, 1.0f, "%.2f");
				dirtyEdit |= ImGui::SliderFloat(Tr("Fade In Speed", "Скорость появления"), &edited.visibility.fadeInSpeed, 1.0f, 20.0f, "%.1f");
				dirtyEdit |= ImGui::SliderFloat(Tr("Fade Out Speed", "Скорость затухания"), &edited.visibility.fadeOutSpeed, 0.5f, 15.0f, "%.1f");
				EditorPanels::RenderConditionBuilderInspector(edited, dirtyEdit);
				ImGui::TreePop();
			}
			if (ImGui::TreeNode(Tr("As text (JSON)", "Текстом (JSON)"))) {
				if (ImGui::Button(Tr("Copy JSON", "Коп. JSON"))) {
					const std::string j = engine->ExportSelectedWidgetJson();
					if (!j.empty()) {
						ImGui::SetClipboardText(j.c_str());
						session->SetStatusToast(Tr("Widget JSON copied", "JSON виджета скопирован"));
					}
				}
				ImGui::SameLine();
				if (ImGui::Button(Tr("Paste JSON", "Вст. JSON"))) {
					if (const char* clip = ImGui::GetClipboardText(); clip) {
						std::string msg;
						engine->ImportWidgetFromJson(clip, msg);
						session->SetStatusToast(msg);
					}
				}
				ImGui::TreePop();
			}
		}
		ImGui::PopItemWidth();
		ImGui::EndChild();
		}

		if (dirtyEdit) {
			engine->WithPresetWrite([&edited](HUD::HudPreset& p) {
				for (auto& w : p.widgets) {
					if (w.id == edited.id) {
						w = edited;
						break;
					}
				}
			}, pushUndo);
			undoArmed_ = false;
		}
		// these change the widget themselves: after what was edited above is stored
		if (reanchor) engine->ReparentWidgetAnchor(edited.id, *reanchor, ImGui::GetIO().DisplaySize);
		if (flip) engine->FlipSelectedOrientation();
		if (!ImGui::IsAnyItemActive()) undoArmed_ = true;
	}
}
