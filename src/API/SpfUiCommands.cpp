#include "API/SpfCommands.h"

#include "API/EleriumApiServer.h"
#include "Core/Config.h"
#include "Core/SessionManager.h"
#include "Game/AlchemyModel.h"
#include "Game/CombatTracker.h"
#include "Game/CompassTracker.h"
#include "Game/CraftModel.h"
#include "Game/EnchantModel.h"
#include "Game/GameEvents.h"
#include "Game/GameTelemetry.h"
#include "Game/TemperModel.h"
#include "HUD/HudCanvasRenderer.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/ItemCapture.h"
#include "HUD/SkinManager.h"
#include "UI/Bundles.h"
#include "UI/EditorWindow.h"
#include "UI/HotkeyManager.h"
#include "UI/InventoryLayout.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "UI/Localization.h"
#include "UI/LootPanel.h"
#include "UI/MenuSkin.h"
#include "UI/OverlayRenderer.h"
#include "UI/SettingsCenter.h"
#include "UI/SetupWizard.h"
#include "UI/Themes.h"
#include "UI/UiItems.h"
#include "Utils/FormUtils.h"

// The windows, the crafting benches, the HUD and the settings for SPF's scripts (docs/SPF_BRIDGE.md).
// Everything runs on the main thread, which also draws while a game is played: the windows' state is
// read and set between two frames.

namespace Elerium::API::SpfBridge
{
	namespace
	{
		using UI::EditorWindow;
		using UI::InventoryMenu;
		using UI::InventoryWindow;
		using UI::OverlayRenderer;
		using UI::SettingsCenter;
		using UI::SettingsPage;

		std::optional<std::string> Text(const json& a_args, const char* a_name)
		{
			const auto it = a_args.find(a_name);
			if (it == a_args.end() || it->is_null()) return std::nullopt;
			if (!it->is_string()) Fail("bad_args", std::format("'{}' must be a string", a_name));
			return it->get<std::string>();
		}

		template <class C>
		std::string Joined(const C& a_names)
		{
			std::string out;
			for (const auto& n : a_names) out += (out.empty() ? "" : ", ") + std::string(n);
			return out;
		}

		// the name as the list has it, whatever its case
		std::string OneOf(const std::vector<std::string>& a_list, const std::string& a_name, const char* a_what)
		{
			const auto it = std::ranges::find_if(a_list, [&](const std::string& n) { return FormUtils::IEquals(n, a_name); });
			if (it == a_list.end()) Fail("no_such", std::format("there is no {} '{}'", a_what, a_name));
			return *it;
		}

		// waits off the main thread until a_done says so (asked on the main thread); false: it did not come to that
		bool WaitFor(std::chrono::milliseconds a_most, const std::function<bool()>& a_done)
		{
			if (OnMainThread()) return OnMain([&]() { return json(a_done()); }).get<bool>();
			const auto end = std::chrono::steady_clock::now() + a_most;
			for (;;) {
				if (OnMain([a_done]() { return json(a_done()); }).get<bool>()) return true;
				if (std::chrono::steady_clock::now() >= end) return false;
				std::this_thread::sleep_for(50ms);
			}
		}

		// ------------------------------------------------------------------ page

		constexpr const char* kSections[] = { "general", "inventory", "menus", "look", "keys", "advanced", "diagnostics", "simple", "themes" };
		static_assert(std::size(kSections) == static_cast<std::size_t>(SettingsPage::COUNT));
		constexpr const char* kViews[] = { "presets", "widget", "elements", "world" };

		template <std::size_t N>
		int IndexOf(const char* const (&a_names)[N], const std::string& a_name, const char* a_what)
		{
			for (std::size_t i = 0; i < N; ++i) {
				if (FormUtils::IEquals(a_names[i], a_name)) return static_cast<int>(i);
			}
			Fail("bad_args", std::format("'{}' must be one of: {}", a_what, Joined(a_names)));
		}

		bool StudioOpen() { return OverlayRenderer::GetSingleton()->IsEditorOpen(); }

		json PageState()
		{
			const bool studio = StudioOpen(), wizard = OverlayRenderer::GetSingleton()->IsSetupOpen(), open = InventoryMenu::IsOpen();
			auto*      win = InventoryWindow::GetSingleton();
			auto*      ed = EditorWindow::GetSingleton();
			auto*      engine = HUD::HudLayoutEngine::GetSingleton();
			const bool settings = studio ? ed->SettingsShown() : open && win->SettingsShown();
			json       out{
				{ "window", wizard ? "wizard" : studio ? "studio" : open ? "inventory" : "closed" },
				{ "page", PageName() },
				{ "tab", nullptr },
				{ "side_tabs", json::array() },
				{ "settings", settings ? json(kSections[static_cast<int>(SettingsCenter::GetSingleton()->GetPage())]) : json(nullptr) },
				{ "view", studio ? json(kViews[static_cast<int>(ed->GetView())]) : json(nullptr) },
				{ "widget", studio ? json(engine->GetSelectedWidgetId()) : json(nullptr) },
				{ "preview", studio && engine->IsPreviewMode() },
				{ "covered", open && InventoryMenu::OtherMenuOnTop() }
			};
			if (open && win->GetPage() <= InventoryWindow::Page::Magic) {
				out["tab"] = win->Category() == Game::InvCategory::All ? "all" : CategoryKey(win->Category());
				for (const auto t : win->ShownTabs()) out["side_tabs"].push_back(UI::InventoryLayouts::TabKey(t));
			}
			return out;
		}

		void CloseAll()
		{
			if (StudioOpen()) Core::SessionManager::GetSingleton()->CloseEditor();
			if (InventoryMenu::IsOpen()) InventoryMenu::RequestClose();
		}

		void SetTab(const std::string& a_tab)
		{
			auto* win = InventoryWindow::GetSingleton();
			if (!InventoryMenu::IsOpen()) Fail("window_closed", "Elerium's window is not open");
			for (int i = 0; i < static_cast<int>(Game::InvCategory::COUNT); ++i) {
				const auto c = static_cast<Game::InvCategory>(i);
				if (a_tab != (c == Game::InvCategory::All ? "all" : CategoryKey(c))) continue;
				if (win->GetPage() > InventoryWindow::Page::Magic) Fail("wrong_mode", "this page has no bag");
				win->SetCategory(c);
				return;
			}
			for (int i = 0; i < static_cast<int>(UI::InvTab::COUNT); ++i) {
				const auto t = static_cast<UI::InvTab>(i);
				if (a_tab != UI::InventoryLayouts::TabKey(t)) continue;
				if (win->GetPage() > InventoryWindow::Page::Magic || !win->ShowTab(t)) Fail("not_available", std::format("the window has no tab '{}' now", a_tab));
				return;
			}
			Fail("bad_args", std::format("no such tab '{}'", a_tab));
		}

		json Page(const json& a_args, std::size_t)
		{
			const auto open = Text(a_args, "open");
			const auto section = Text(a_args, "section"), tab = Text(a_args, "tab"), view = Text(a_args, "view"), widget = Text(a_args, "widget");
			const auto preview = Flag(a_args, "preview");
			const int  sectionAt = section ? IndexOf(kSections, *section, "section") : -1;
			const int  viewAt = view ? IndexOf(kViews, *view, "view") : -1;
			std::string want = open.value_or("");
			int         settings = sectionAt;
			if (want == "diagnostics") {
				want = "settings";
				settings = static_cast<int>(SettingsPage::Diagnostics);
			}
			static constexpr const char* kOpen[] = { "items", "magic", "craft", "favorites", "settings", "diagnostics", "studio", "wizard", "closed" };
			if (open) (void)IndexOf(kOpen, want, "open");

			if (want == "closed") {
				OnMain([]() -> json {
					CloseAll();
					return {};
				});
				WaitOpen(false);
			} else if (want == "items" || want == "magic" || want == "favorites") {
				// first what is in the way: Studio, or the window on a page that cannot become this one
				const bool close = OnMain([want]() {
					NeedGame();
					if (OverlayRenderer::GetSingleton()->IsSetupOpen()) Fail("cannot_open", "the setup wizard is open");
					if (StudioOpen()) Core::SessionManager::GetSingleton()->CloseEditor();
					if (!InventoryMenu::IsOpen()) return json(false);
					auto*      win = InventoryWindow::GetSingleton();
					const auto now = win->GetPage();
					if (want == PageName()) return json(false);
					const bool light = now <= InventoryWindow::Page::Craft && want != "favorites" && !InventoryWindow::BenchLocksPage();
					if (light) {
						win->SetPage(want == "magic" ? InventoryWindow::Page::Magic : InventoryWindow::Page::Items);
						return json(false);
					}
					InventoryMenu::RequestClose();
					return json(true);
				}).get<bool>();
				if (close && OnMainThread()) return PageState();
				if (close) WaitOpen(false);
				WaitFor(1000ms, []() { return InventoryMenu::IsOpen() || InventoryMenu::CanOpenNow(); });
				OnMain([want]() -> json {
					if (InventoryMenu::IsOpen()) return {};
					if (!InventoryMenu::CanOpenNow()) Fail("cannot_open", "another menu is open, or Elerium's inventory is switched off");
					if (want == "magic") InventoryMenu::RequestOpenMagic();
					else if (want == "favorites") InventoryMenu::RequestOpenFavorites();
					else InventoryMenu::RequestOpen();
					return {};
				});
				WaitOpen(true);
			} else if (want == "craft") {
				OnMain([]() -> json {
					if (!InventoryMenu::IsOpen() || (!Game::CraftModel::GetSingleton()->HasBench() && !InventoryWindow::BenchLocksPage())) {
						Fail("no_bench", "the crafting page opens when a workbench is used");
					}
					InventoryWindow::GetSingleton()->SetPage(InventoryWindow::Page::Craft);
					return {};
				});
			} else if (want == "studio" || want == "wizard" || (want == "settings" && !OnMain([]() { return json(InventoryMenu::IsOpen()); }).get<bool>())) {
				OnMain([]() -> json {
					if (InventoryMenu::IsOpen()) InventoryMenu::RequestClose();
					return {};
				});
				WaitOpen(false);
				OnMain([want]() -> json {
					if (InventoryMenu::IsOpen()) Fail("cannot_open", "Elerium's inventory did not close");
					if (want == "wizard") {
						if (StudioOpen()) Core::SessionManager::GetSingleton()->CloseEditor();
						if (!OverlayRenderer::GetSingleton()->IsSetupOpen()) UI::SetupWizard::GetSingleton()->Open(false);
						return {};
					}
					if (OverlayRenderer::GetSingleton()->IsSetupOpen()) Fail("cannot_open", "the setup wizard is open");
					if (!StudioOpen()) Core::SessionManager::GetSingleton()->OpenEditor();
					if (want == "studio") EditorWindow::GetSingleton()->ShowSettings(false);
					return {};
				});
			}
			return OnMain([=]() {
				if (want == "settings" || settings >= 0) {
					auto* center = SettingsCenter::GetSingleton();
					if (StudioOpen()) EditorWindow::GetSingleton()->ShowSettings(true);
					else if (InventoryMenu::IsOpen() && InventoryWindow::GetSingleton()->GetPage() <= InventoryWindow::Page::Craft) InventoryWindow::GetSingleton()->ShowSettings(true);
					else Fail("window_closed", "the settings stand beside Studio or the inventory; ask with open: \"settings\"");
					if (settings >= 0) center->SetPage(static_cast<SettingsPage>(settings));
				} else if (InventoryMenu::IsOpen() && open) {
					InventoryWindow::GetSingleton()->ShowSettings(false);
				}
				if (viewAt >= 0 || widget || preview) {
					if (!StudioOpen()) Fail("window_closed", "'view', 'widget' and 'preview' are Studio's");
					auto* engine = HUD::HudLayoutEngine::GetSingleton();
					if (widget) {
						const auto p = engine->GetPresetCopy();
						if (std::ranges::find(p.widgets, *widget, &HUD::HudWidgetConfig::id) == p.widgets.end()) Fail("no_such", std::format("there is no widget '{}'", *widget));
						engine->SetSelectedWidgetId(*widget);
						EditorWindow::GetSingleton()->SetView(EditorWindow::View::Widget);
					}
					if (viewAt >= 0) EditorWindow::GetSingleton()->SetView(static_cast<EditorWindow::View>(viewAt));
					if (preview) engine->SetPreviewMode(*preview);
				}
				if (tab) SetTab(*tab);
				return PageState();
			});
		}

		// ------------------------------------------------------------------ pointer

		// The mouse and the keys for Elerium's own windows, and for nothing else: the events go into their ImGui.
		json Pointer(const json& a_args, std::size_t)
		{
			using Step = OverlayRenderer::PointerStep;
			const auto share = [&](const char* a_x, const char* a_y) -> std::optional<ImVec2> {
				const auto x = a_args.find(a_x), y = a_args.find(a_y);
				const bool hx = x != a_args.end() && !x->is_null(), hy = y != a_args.end() && !y->is_null();
				if (!hx && !hy) return std::nullopt;
				if (!hx || !hy || !x->is_number() || !y->is_number()) Fail("bad_args", std::format("'{}' and '{}' must both be numbers", a_x, a_y));
				const ImVec2 p(x->get<float>(), y->get<float>());
				if (!(p.x >= 0.0f && p.x <= 1.0f && p.y >= 0.0f && p.y <= 1.0f)) Fail("bad_args", std::format("'{}' and '{}' are shares of the screen, from 0 to 1", a_x, a_y));
				return p;
			};
			const auto pos = share("x", "y"), to = share("to_x", "to_y");
			const auto text = Text(a_args, "text"), keyName = Text(a_args, "key");
			const auto action = Text(a_args, "action").value_or(pos ? "move" : "read");
			const auto amount = static_cast<int>(Integer(a_args, "amount", -1, -50, 50));
			int        mods = 0;
			{
				std::istringstream in(FormUtils::ToLower(Text(a_args, "mods").value_or("")));
				for (std::string m; std::getline(in, m, '+');) {
					m = FormUtils::Trim(m);
					if (m.empty()) continue;
					if (m == "ctrl") mods |= ImGuiMod_Ctrl;
					else if (m == "shift") mods |= ImGuiMod_Shift;
					else if (m == "alt") mods |= ImGuiMod_Alt;
					else Fail("bad_args", "'mods' is made of ctrl, shift and alt, as \"ctrl+shift\"");
				}
			}
			ImGuiKey key = ImGuiKey_None;
			if (keyName) {
				for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
					if (FormUtils::IEquals(ImGui::GetKeyName(static_cast<ImGuiKey>(k)), *keyName)) key = static_cast<ImGuiKey>(k);
				}
				if (key == ImGuiKey_None || key >= ImGuiKey_MouseLeft) Fail("bad_args", std::format("no such key '{}' (ImGui's names: Enter, Escape, Delete, LeftArrow, F5, A...)", *keyName));
			}

			std::vector<Step> steps;
			steps.push_back({ .pos = pos, .mods = mods });  // it is there a frame before anything is pressed
			steps.push_back({});
			const auto press = [&](int a_button, bool a_down) { steps.push_back({ .button = a_button, .down = a_down }); };
			const auto click = [&](int a_button) {
				press(a_button, true);
				press(a_button, false);
			};
			if (action == "click") click(0);
			else if (action == "double") {
				click(0);
				click(0);
			} else if (action == "right") click(1);
			else if (action == "middle") click(2);
			else if (action == "down") press(0, true);
			else if (action == "up") press(0, false);
			else if (action == "wheel") {
				for (int i = 0; i < std::abs(amount); ++i) steps.push_back({ .wheel = amount > 0 ? 1.0f : -1.0f });
			} else if (action == "drag") {
				if (!pos || !to) Fail("bad_args", "'drag' goes from x, y to to_x, to_y");
				press(0, true);
				for (int i = 1; i <= 8; ++i) {
					const float t = static_cast<float>(i) / 8.0f;
					steps.push_back({ .pos = ImVec2(pos->x + (to->x - pos->x) * t, pos->y + (to->y - pos->y) * t) });
				}
				steps.push_back({});
				press(0, false);
			} else if (action != "move" && action != "read") {
				Fail("bad_args", "'action' must be one of: move, click, double, right, middle, down, up, wheel, drag, read");
			}
			if (text && !text->empty()) {
				steps.push_back({});
				steps.push_back({ .text = *text });
			}
			if (key != ImGuiKey_None) {
				steps.push_back({ .down = true, .key = key });
				steps.push_back({ .down = false, .key = key });
			}
			if (mods && action != "down") steps.push_back({ .mods = 0 });

			const bool only = action == "read" && !text && !keyName;
			OnMain([steps = std::move(steps), only]() -> json {
				auto* r = OverlayRenderer::GetSingleton();
				if (only) return {};
				if (!r->IsInteractive()) Fail("window_closed", "no window of Elerium's takes the mouse now");
				if (InventoryMenu::IsOpen() && !StudioOpen()) NeedUncovered();
				if (r->PointerBusy()) Fail("busy", "the last pointer command is still going on");
				r->QueuePointer(steps);
				return {};
			});
			// one step a frame
			const bool done = only || WaitFor(3000ms, []() { return !OverlayRenderer::GetSingleton()->PointerBusy(); });
			return OnMain([done]() {
				const auto& p = OverlayRenderer::GetSingleton()->GetPointer();
				json        out = PageState();
				const auto  clean = [](const std::string& a_n) {
					const auto at = a_n.find("###");
					return at == 0 ? a_n.substr(3) : a_n.substr(0, at);
				};
				out["done"] = done;
				out["pointer"] = json{ { "x", Num(p.pos.x) }, { "y", Num(p.pos.y) }, { "held", p.held }, { "window", clean(p.root) }, { "child", p.window }, { "item", p.item }, { "active", p.active },
					{ "text_field", p.textField }, { "popup", p.popup } };
				return out;
			});
		}

		// ------------------------------------------------------------------ ui

		json Ui(const json& a_args, std::size_t a_room)
		{
			const auto window = FormUtils::ToLower(Text(a_args, "window").value_or(""));
			const auto search = FormUtils::ToLower(Text(a_args, "search").value_or(""));
			const bool texts = Flag(a_args, "texts").value_or(true);
			const auto offset = static_cast<std::size_t>(Integer(a_args, "offset", 0, 0, 10000));
			const auto limit = static_cast<std::size_t>(Integer(a_args, "limit", 200, 1, 500));
			if (offset == 0) {  // the next pages go on with the same picture
				OnMain([]() -> json {
					if (!OverlayRenderer::GetSingleton()->IsInteractive()) Fail("window_closed", "no window of Elerium's is open");
					UI::UiItems::GetSingleton()->Ask();
					return {};
				});
				if (!WaitFor(2000ms, []() { return !UI::UiItems::GetSingleton()->Waiting(); }) && !OnMainThread()) Fail("timeout", "no frame was drawn in time");
			}
			return OnMain([=]() {
				const auto*  ui = UI::UiItems::GetSingleton();
				const auto   scr = ui->Screen();
				const float  w = std::max(1.0f, scr.x), h = std::max(1.0f, scr.y);
				const auto   round = [](float a_v) { return std::round(static_cast<double>(a_v) * 10000.0) / 10000.0; };
				const auto   fits = [&](const std::string& a_window, const std::string& a_words) {
					return (window.empty() || FormUtils::ToLower(a_window).find(window) != std::string::npos) && (search.empty() || FormUtils::ToLower(a_words).find(search) != std::string::npos);
				};
				std::vector<json> lines;
				for (const auto& it : ui->Items()) {
					if (!fits(it.window, it.label + " " + it.text)) continue;
					json line{ { "item", it.id }, { "window", it.window }, { "label", it.label }, { "text", it.text }, { "x", round((it.rect.x + it.rect.z) * 0.5f / w) }, { "y", round((it.rect.y + it.rect.w) * 0.5f / h) },
						{ "w", round((it.rect.z - it.rect.x) / w) }, { "h", round((it.rect.w - it.rect.y) / h) } };
					if (it.disabled) line["disabled"] = true;
					if (it.covered) line["covered"] = true;
					if (it.checkable) line["checked"] = it.checked;
					if (it.input) line["input"] = true;
					lines.push_back(std::move(line));
				}
				for (const auto& t : ui->Texts()) {
					if (texts && fits(t.window, t.text)) lines.push_back({ { "item", 0 }, { "window", t.window }, { "text", t.text }, { "x", round(t.pos.x / w) }, { "y", round(t.pos.y / h) } });
				}
				json        list = json::array();
				std::size_t used = 1024, at = offset;
				for (; at < lines.size() && list.size() < limit; ++at) {
					used += Dump(lines[at]).size() + 1;
					if (used > a_room && !list.empty()) break;
					list.push_back(std::move(lines[at]));
				}
				return json{ { "screen", json::array({ Num(scr.x), Num(scr.y) }) }, { "total", lines.size() }, { "offset", offset }, { "next_offset", at < lines.size() ? json(at) : json(nullptr) }, { "items", std::move(list) } };
			});
		}

		// ------------------------------------------------------------------ widgets

		json RectJson(const HUD::WidgetRect& a_r)
		{
			return json::array({ Num(a_r.min.x), Num(a_r.min.y), Num(a_r.max.x - a_r.min.x), Num(a_r.max.y - a_r.min.y) });
		}

		// what a widget that is no bar shows
		json Content(HUD::WidgetKind a_kind, const Game::HudTelemetrySnapshot& a_s)
		{
			using K = HUD::WidgetKind;
			json out = json::object();
			switch (a_kind) {
			case K::CompassStrip: {
				const auto c = Game::CompassTracker::GetSingleton()->GetSnapshotCopy();
				out["heading"] = Num(c.headingDeg);
				out["location"] = a_s.locationName;
				out["focus"] = c.hasFocus ? json(c.focusedTitle) : json(nullptr);
				out["markers"] = json::array();
				for (const auto& m : c.markers) {
					if (out["markers"].size() < 20) out["markers"].push_back({ { "label", m.label }, { "kind", static_cast<int>(m.kind) }, { "angle", Num(m.relAngleDeg) }, { "meters", Num(m.distanceMeters) } });
				}
				break;
			}
			case K::StealthIndicator:
				out["sneaking"] = a_s.isSneaking;
				out["detection"] = Num(a_s.stealthLevel);
				break;
			case K::ActiveEffectsList:
				out["effects"] = json::array();
				for (const auto& e : a_s.activeEffects) out["effects"].push_back({ { "name", e.name }, { "left", Num(e.remainingSec) }, { "harmful", e.isDetrimental } });
				break;
			case K::EquipmentSummary:
			case K::EquipSlotWidget:
				out["left"] = a_s.leftHandName;
				out["right"] = a_s.rightHandName;
				out["shout"] = a_s.shoutName;
				out["ammo"] = a_s.ammoSlot.name;
				out["ammo_count"] = a_s.ammoSlot.ammoCount;
				break;
			case K::PlayerInfoClock:
				out["time"] = a_s.gameTimeStr;
				out["date"] = a_s.gameDateStr;
				out["level"] = a_s.playerLevel;
				out["gold"] = a_s.goldAmount;
				out["carry"] = Num(a_s.carryCur);
				out["carry_max"] = Num(a_s.carryMax);
				break;
			case K::CompanionBars:
				out["companions"] = json::array();
				for (const auto& c : Game::CombatTracker::GetSingleton()->GetCompanionsCopy()) out["companions"].push_back({ { "name", c.name }, { "health", Num(c.hpCur) }, { "health_max", Num(c.hpMax) } });
				break;
			case K::EventBanner:
				out["waiting"] = Game::GameEvents::GetSingleton()->Waiting();
				if (const auto e = Game::GameEvents::GetSingleton()->Current(0.0f, 0xFFu, 0.0f)) {
					out["title"] = e->title;
					out["status"] = e->status;
					out["lines"] = json::array();
					for (const auto& [text, status] : e->lines) out["lines"].push_back({ { "text", text }, { "status", status } });
				}
				break;
			case K::NotificationFeed:
				out["lines"] = json::array();
				for (const auto& n : Game::CombatTracker::GetSingleton()->GetNotificationsCopy()) out["lines"].push_back({ { "text", n.text }, { "count", n.count } });
				break;
			default:
				return nullptr;
			}
			return out;
		}

		// why the whole HUD is not being drawn; nullptr: it is
		const char* CanvasOff()
		{
			if (HUD::HudCanvasRenderer::GetSingleton()->DrawnLately()) return nullptr;
			if (!Core::ConfigManager::GetSingleton()->IsHudEnabledFast() && !StudioOpen()) return "hud_off";
			if (OverlayRenderer::GetSingleton()->IsSetupOpen()) return "wizard_open";
			if (InventoryMenu::IsOpen()) return "elerium_window";
			if (EleriumApiServer::GetSingleton()->HudHiddenByApi()) return "hidden_by_plugin";
			return "not_drawn";
		}

		json Widgets(const json& a_args, std::size_t)
		{
			const auto only = Text(a_args, "id");
			return OnMain([only]() {
				auto*       engine = HUD::HudLayoutEngine::GetSingleton();
				auto*       canvas = HUD::HudCanvasRenderer::GetSingleton();
				const auto  preset = engine->GetPresetCopy();
				const auto& snap = Game::GameTelemetry::GetSingleton()->GetLatestSnapshot();
				const char* off = CanvasOff();
				const auto  screen = canvas->DrawnScreen();
				json        list = json::array();
				for (const auto& w : preset.widgets) {
					if (only && w.id != *only) continue;
					json line{
						{ "id", w.id },
						{ "name", HUD::WidgetLabel(w.label) },
						{ "kind", HUD::WidgetKindName(w.kind) },
						{ "enabled", w.enabled },
						{ "visible", false },
						{ "why", nullptr },
						{ "alpha", 0.0 },
						{ "rule", HUD::VisibilityModeName(w.visibility.mode) },
						{ "rect", screen.x > 1.0f ? RectJson(canvas->Scale().Seen(w, HUD::ComputeWidgetRect(w, screen, preset.safeZoneMarginX, preset.safeZoneMarginY))) : json(nullptr) },
						{ "scale", Num(canvas->Scale().Of(w.id).k) },
						{ "value", nullptr }
					};
					const auto  it = canvas->LastDrawn().find(w.id);
					const auto* d = it != canvas->LastDrawn().end() ? &it->second : nullptr;
					if (!w.enabled) {
						line["why"] = "disabled";
					} else if (off) {
						line["why"] = off;
					} else if (!d) {
						line["why"] = "not_drawn";
					} else {
						line["visible"] = d->alpha > 0.01f;
						line["alpha"] = Num(d->alpha);
						if (d->hidden) line["why"] = d->hidden;
						else if (d->alpha <= 0.01f) line["why"] = w.visibility.maxOpacity <= 0.01f ? "opacity_zero" : "fading_in";
					}
					if (d && d->bar) {
						line["value"] = json{ { "label", d->label }, { "text", d->text }, { "cur", Num(d->cur) }, { "max", Num(d->max) }, { "pct", Num(d->pct) }, { "sample", d->sample } };
					} else if (w.enabled) {
						line["value"] = Content(w.kind, snap);
					}
					list.push_back(std::move(line));
				}
				if (only && list.empty()) Fail("no_such", std::format("there is no widget '{}'", *only));
				return json{
					{ "preset", preset.name },
					{ "drawn", off == nullptr },
					{ "why", off ? json(off) : json(nullptr) },
					{ "screen", json::array({ Num(screen.x), Num(screen.y) }) },
					{ "widgets", std::move(list) }
				};
			});
		}

		// ------------------------------------------------------------------ craft

		enum class Bench
		{
			None,
			Recipes,
			Temper,
			Alchemy,
			Enchant
		};

		Bench CurrentBench()
		{
			if (Game::TemperModel::GetSingleton()->Active()) return Bench::Temper;
			if (Game::AlchemyModel::GetSingleton()->Active()) return Bench::Alchemy;
			if (Game::EnchantModel::GetSingleton()->Active()) return Bench::Enchant;
			return Game::CraftModel::GetSingleton()->HasBench() ? Bench::Recipes : Bench::None;
		}

		template <class N>
		json NeedsJson(const std::vector<N>& a_needs)
		{
			json out = json::array();
			for (const auto& n : a_needs) out.push_back({ { "form_id", n.obj ? n.obj->GetFormID() : 0 }, { "name", n.name }, { "need", n.need }, { "have", n.have } });
			return out;
		}

		template <class N>
		std::string Missing(const std::vector<N>& a_needs)
		{
			std::vector<std::string> names;
			for (const auto& n : a_needs) {
				if (n.have < n.need) names.push_back(std::format("{} ({} of {})", n.name, n.have, n.need));
			}
			return Joined(names);
		}

		const char* WhyNot(const Game::TemperRow& a_r)
		{
			return !a_r.haveAll ? "materials" : !a_r.conditionsOk ? "conditions" : !a_r.enabled ? "game_refuses" : nullptr;
		}

		json OrNull(const char* a_why) { return a_why ? json(a_why) : json(nullptr); }

		bool CraftBusy(Bench a_b)
		{
			switch (a_b) {
			case Bench::Recipes: return Game::CraftModel::GetSingleton()->Snapshot()->busy;
			case Bench::Temper: return Game::TemperModel::GetSingleton()->Busy();
			case Bench::Alchemy: return Game::AlchemyModel::GetSingleton()->Busy();
			case Bench::Enchant: return Game::EnchantModel::GetSingleton()->Busy();
			default: return false;
			}
		}

		// the bench, what came of the last craft; the lists are added by CraftList
		json CraftState()
		{
			const auto b = CurrentBench();
			json       out{
				{ "kind", b == Bench::Recipes ? "recipes" : b == Bench::Temper ? "temper" : b == Bench::Alchemy ? "alchemy" : b == Bench::Enchant ? "enchant" : "none" },
				{ "bench", "" },
				{ "busy", CraftBusy(b) },
				{ "message", "" },
				// the game may ask first (its own message box)
				{ "covered", InventoryMenu::IsOpen() && (InventoryMenu::OtherMenuOnTop() || OverlayRenderer::GameMessageBoxUp()) }
			};
			if (b == Bench::Recipes) {
				const auto s = Game::CraftModel::GetSingleton()->Snapshot();
				out["bench"] = s->benchName;
				out["message"] = s->message;
			} else if (b == Bench::Temper) {
				out["bench"] = Game::TemperModel::GetSingleton()->BenchName();
				out["message"] = Game::TemperModel::GetSingleton()->LastMessage();
			} else if (b == Bench::Alchemy) {
				const auto& s = Game::AlchemyModel::GetSingleton()->Get();
				out["bench"] = s.benchName;
				out["message"] = s.lastMessage;
				out["chosen"] = s.chosen;
				out["result"] = s.result;
				out["result_effects"] = s.resultEffects;
			} else if (b == Bench::Enchant) {
				const auto s = Game::EnchantModel::GetSingleton()->Snapshot();
				out["bench"] = s->benchName;
				out["message"] = s->message;
				out["ready"] = s->Ready();
				out["result"] = s->resultName;
				out["result_effects"] = s->resultEffects;
				out["charge"] = Num(s->charge);
				out["cost"] = Num(s->cost);
				out["effects"] = s->effects;
				out["effects_allowed"] = s->effectsAllowed;
			}
			return out;
		}

		void RefreshBench(Bench a_b)
		{
			if (a_b == Bench::Recipes) Game::CraftModel::GetSingleton()->Refresh(true);
			else if (a_b == Bench::Temper) Game::TemperModel::GetSingleton()->Refresh(true);
			else if (a_b == Bench::Alchemy) Game::AlchemyModel::GetSingleton()->Refresh(true);
			else if (a_b == Bench::Enchant) Game::EnchantModel::GetSingleton()->Refresh(true);
		}

		json CraftList(const std::string& a_search, bool a_onlyCan, std::size_t a_offset, std::size_t a_limit, std::size_t a_room)
		{
			json              out = CraftState();
			const auto        b = CurrentBench();
			std::vector<json> rows;
			const std::string search = FormUtils::ToLower(a_search);
			const auto        fits = [&](const std::string& a_name, bool a_can) { return (!a_onlyCan || a_can) && (search.empty() || FormUtils::ToLower(a_name).find(search) != std::string::npos); };
			if (b == Bench::Recipes) {
				for (const auto& r : Game::CraftModel::GetSingleton()->Snapshot()->recipes) {
					if (!r.cobj || !fits(r.name, r.canMake > 0)) continue;
					rows.push_back({ { "id", r.cobj->GetFormID() }, { "item_id", r.item ? r.item->GetFormID() : 0 }, { "name", r.name }, { "group", r.group },
						{ "category", Game::CraftModel::KindName(static_cast<Game::CraftKind>(r.kind)) },
						{ "makes", r.count }, { "can_make", r.canMake }, { "why", OrNull(r.canMake > 0 ? nullptr : "materials") }, { "have", r.have }, { "value", r.value },
						{ "weight", Num(r.weight) }, { "damage", Num(r.damage) }, { "armor", Num(r.armor) }, { "favorite", r.favorite }, { "needs", NeedsJson(r.needs) } });
				}
			} else if (b == Bench::Temper) {
				for (const auto& r : *Game::TemperModel::GetSingleton()->Rows()) {
					const char* why = WhyNot(r);
					if (!fits(r.text, !why)) continue;
					rows.push_back({ { "index", r.index }, { "item_id", r.item ? r.item->GetFormID() : 0 }, { "name", r.text }, { "worn", r.worn }, { "can_make", why ? 0 : 1 }, { "why", OrNull(why) },
						{ "needs", NeedsJson(r.needs) } });
				}
			} else if (b == Bench::Alchemy) {
				for (const auto& r : Game::AlchemyModel::GetSingleton()->Get().items) {
					if (!fits(r.name, r.usable)) continue;
					json fx = json::array();
					for (const auto& e : r.effects) fx.push_back(e.known ? json(e.name) : json(nullptr));
					rows.push_back({ { "index", r.index }, { "item_id", r.obj ? r.obj->GetFormID() : 0 }, { "name", r.name }, { "count", r.count }, { "chosen", r.selected },
						{ "can_make", r.usable ? 1 : 0 }, { "why", OrNull(r.usable ? nullptr : "does_not_fit") }, { "effects", std::move(fx) } });
				}
			}
			if (b == Bench::Enchant) {
				static constexpr const char* kKinds[] = { "item", "effect", "soul_gem", "learn" };
				for (const auto& r : Game::EnchantModel::GetSingleton()->Snapshot()->rows) {
					if (!fits(r.name, r.usable)) continue;
					rows.push_back({ { "index", r.index }, { "category", kKinds[static_cast<int>(r.kind)] }, { "item_id", r.obj ? r.obj->GetFormID() : 0 }, { "name", r.name }, { "soul", r.soul }, { "teaches", r.teaches }, { "chosen", r.chosen },
						{ "can_make", r.usable ? 1 : 0 }, { "why", OrNull(r.usable ? nullptr : r.kind == Game::EnchantRow::Kind::Learn ? "known" : "does_not_fit") }, { "power", Num(r.magnitude) }, { "power_max", Num(r.maxMagnitude) } });
				}
			}
			json        list = json::array();
			std::size_t used = 2048, at = a_offset;
			for (; at < rows.size() && list.size() < a_limit; ++at) {
				used += Dump(rows[at]).size() + 1;
				if (used > a_room && !list.empty()) break;
				list.push_back(std::move(rows[at]));
			}
			out["total"] = rows.size();
			out["offset"] = a_offset;
			out["next_offset"] = at < rows.size() ? json(at) : json(nullptr);
			out["items"] = std::move(list);
			return out;
		}

		Bench NeedBench()
		{
			NeedGame();
			const auto b = CurrentBench();
			if (b == Bench::None) Fail("no_bench", "no workbench is in use, or its menu was left to the game");
			if (!InventoryMenu::IsOpen()) Fail("window_closed", "Elerium's crafting page is not open");
			return b;
		}

		json Craft(const json& a_args, std::size_t a_room)
		{
			const auto action = Text(a_args, "do").value_or("list");
			const auto search = Text(a_args, "search").value_or("");
			const bool onlyCan = Flag(a_args, "can_make").value_or(false);
			const auto offset = static_cast<std::size_t>(Integer(a_args, "offset", 0, 0, 100000));
			const auto limit = static_cast<std::size_t>(Integer(a_args, "limit", 100, 1, 100));
			const auto id = static_cast<RE::FormID>(Integer(a_args, "id", 0, 0, std::numeric_limits<std::uint32_t>::max()));
			const int  index = static_cast<int>(Integer(a_args, "index", -1, 0, 100000));
			const int  count = static_cast<int>(Integer(a_args, "count", 1, 1, 99));
			const bool agreed = Flag(a_args, "confirm").value_or(false);  // enchanting: the game's question answered

			if (action == "list") {
				return OnMain([=]() {
					NeedGame();
					RefreshBench(CurrentBench());
					return CraftList(search, onlyCan, offset, limit, a_room);
				});
			}
			if (action == "result") return OnMain([]() { return CraftState(); });
			if (action == "choose" && OnMain([]() { return json(CurrentBench() == Bench::Enchant); }).get<bool>()) {
				const auto name = Text(a_args, "name");
				std::optional<float> power;
				if (const auto it = a_args.find("power"); it != a_args.end() && !it->is_null()) {
					if (!it->is_number()) Fail("bad_args", "'power' must be a number");
					power = it->get<float>();
				}
				OnMain([=]() -> json {
					NeedBench();
					NeedUncovered();
					auto* em = Game::EnchantModel::GetSingleton();
					if (em->Busy()) Fail("busy", "the game is still at the last one");
					if (name) {
						if (em->Snapshot()->resultName.empty()) Fail("not_available", "nothing to name yet: choose an item first");
						em->RequestName(*name);
					}
					if (index < 0) {
						if (!name) Fail("bad_args", "'index' is missing");
						return {};
					}
					const auto  s = em->Snapshot();
					const auto  it = std::ranges::find(s->rows, index, &Game::EnchantRow::index);
					if (it == s->rows.end()) Fail("no_item", std::format("there is no row with index {}", index));
					if (it->kind == Game::EnchantRow::Kind::Learn) Fail("wrong_mode", "an item is learnt from with do: \"make\" and its index; it is destroyed");
					if (power && it->chosen) {
						em->RequestMagnitude(index, *power);
						return {};
					}
					if (!it->chosen && !it->usable) Fail("not_available", "it does not go with what is chosen");
					em->RequestChoose(index);
					if (power) em->RequestMagnitude(index, *power);
					return {};
				});
				return OnMain([]() {
					RefreshBench(Bench::Enchant);
					return CraftState();
				});
			}
			if (action == "choose") {
				OnMain([=]() -> json {
					if (NeedBench() != Bench::Alchemy) Fail("wrong_mode", "only ingredients are chosen; ask a recipe or an item with do: \"make\"");
					NeedUncovered();
					const auto& items = Game::AlchemyModel::GetSingleton()->Get().items;
					const auto  it = std::ranges::find(items, index, &Game::AlchemyIngredient::index);
					if (it == items.end()) Fail("no_item", std::format("there is no ingredient with index {}", index));
					if (!it->selected && !it->usable) Fail("not_available", "it does not fit what is chosen");
					Game::AlchemyModel::GetSingleton()->RequestToggle(index);
					return {};
				});
				return OnMain([]() {  // behind it in the queue
					RefreshBench(Bench::Alchemy);
					return CraftState();
				});
			}
			if (action != "make") Fail("bad_args", "'do' must be one of: list, make, choose, result");

			const json asked = OnMain([=]() {
				const auto b = NeedBench();
				NeedUncovered();
				if (CraftBusy(b)) Fail("busy", "the game is still making the last one");
				RefreshBench(b);
				RE::FormID item = 0;
				if (b == Bench::Recipes) {
					const auto  s = Game::CraftModel::GetSingleton()->Snapshot();
					const auto  it = std::ranges::find_if(s->recipes, [&](const Game::CraftRecipe& r) { return r.cobj && r.cobj->GetFormID() == id; });
					if (it == s->recipes.end()) Fail("no_item", std::format("there is no recipe {:08X} at this bench", id));
					if (it->canMake < count) Fail("no_materials", std::format("enough for {}; missing: {}", it->canMake, it->canMake > 0 ? "for the rest" : Missing(it->needs)));
					item = it->item ? it->item->GetFormID() : 0;
					Game::CraftModel::GetSingleton()->RequestCraft(id, count);
				} else if (b == Bench::Temper) {
					const auto rows = Game::TemperModel::GetSingleton()->Rows();
					const auto it = std::ranges::find(*rows, index, &Game::TemperRow::index);
					if (it == rows->end()) Fail("no_item", std::format("there is no item with index {}", index));
					if (!it->haveAll) Fail("no_materials", "missing: " + Missing(it->needs));
					// perks and the limit of the skill: the game's own answer comes back in 'message'
					Game::TemperModel::GetSingleton()->RequestImprove(index);
				} else if (b == Bench::Enchant) {
					auto*      em = Game::EnchantModel::GetSingleton();
					const auto s = em->Snapshot();
					if (index >= 0) {
						const auto it = std::ranges::find(s->rows, index, &Game::EnchantRow::index);
						if (it == s->rows.end() || it->kind != Game::EnchantRow::Kind::Learn) Fail("no_item", "with an index only an item to learn from is taken; the rest is chosen with do: \"choose\"");
						if (!it->usable) Fail("not_available", "its enchantment is known already");
						em->RequestChoose(index, agreed, it->name);
					} else {
						if (!s->Ready()) Fail("not_available", "choose an item, an enchantment and a soul gem first");
						em->RequestEnchant(agreed);
					}
				} else {
					const auto& s = Game::AlchemyModel::GetSingleton()->Get();
					if (s.chosen < 2 || s.result.empty()) Fail("not_available", "choose two or three ingredients that share an effect first");
					Game::AlchemyModel::GetSingleton()->RequestCreate();
				}
				return json{ { "item", item }, { "before", item ? CountIn(RE::PlayerCharacter::GetSingleton(), item) : 0 } };
			});
			// the request is behind this in the queue: one turn lets it begin, then until the game is done
			// (or asks something first)
			OnMain([]() { return json(nullptr); });
			WaitFor(4000ms, []() { return !CraftBusy(CurrentBench()); });
			return OnMain([asked]() {
				json       out = CraftState();
				const auto item = asked["item"].get<RE::FormID>();
				out["item_id"] = item;
				// still at it (the game's question is up): nothing to count yet, ask "result" later
				out["made"] = item && !CraftBusy(CurrentBench()) ? json(std::max(0, CountIn(RE::PlayerCharacter::GetSingleton(), item) - asked["before"].get<std::int32_t>())) : json(nullptr);
				return out;
			});
		}

		// ------------------------------------------------------------------ looks

		void LoadPreset(const std::string& a_name)
		{
			auto*       engine = HUD::HudLayoutEngine::GetSingleton();
			std::string msg;
			const auto  name = OneOf(engine->ListPresets(), a_name, "HUD preset");
			if (!engine->LoadPreset(name, msg)) Fail("failed", msg);
		}

		json Preset(const json& a_args, std::size_t)
		{
			const auto set = Text(a_args, "set");
			return OnMain([set]() {
				auto* engine = HUD::HudLayoutEngine::GetSingleton();
				if (set) LoadPreset(*set);
				const auto now = engine->GetPresetCopy();
				json       list = json::array();
				for (const auto& n : engine->ListPresets()) list.push_back({ { "name", n }, { "ready_made", engine->IsStockPreset(n) } });
				return json{ { "active", now.name }, { "ready_made", now.stock }, { "based_on", now.basedOn }, { "presets", std::move(list) } };
			});
		}

		void LoadWindowSkin(const std::string& a_name)
		{
			auto* m = UI::MenuSkinManager::GetSingleton();
			if (!m->Load(OneOf(m->List(), a_name, "window skin"))) Fail("failed", std::format("the skin '{}' could not be read", a_name));
		}

		void LoadTabSkin(const std::string& a_name)
		{
			auto* m = UI::MenuSkinManager::GetSingleton();
			if (!m->LoadTween(a_name.empty() ? a_name : OneOf(m->List(), a_name, "window skin"))) Fail("failed", std::format("the skin '{}' could not be read", a_name));
		}

		json Skin(const json& a_args, std::size_t)
		{
			const auto windows = Text(a_args, "windows"), tab = Text(a_args, "tab_menu"), hud = Text(a_args, "hud");
			return OnMain([=]() {
				auto* m = UI::MenuSkinManager::GetSingleton();
				auto* skins = HUD::SkinManager::GetSingleton();
				if (windows) LoadWindowSkin(*windows);
				if (tab) LoadTabSkin(*tab);
				if (hud) {
					std::string msg;
					if (!HUD::HudLayoutEngine::GetSingleton()->ApplySkinPack(OneOf(skins->ListSkins(), *hud, "HUD skin"), msg)) Fail("failed", msg);
				}
				const auto cfg = Core::ConfigManager::GetSingleton()->Get();
				return json{
					{ "windows", cfg.menuSkin },
					{ "tab_menu", cfg.tweenSkin },
					{ "hud", HUD::HudLayoutEngine::GetSingleton()->GetPresetCopy().activeSkin },
					{ "window_skins", m->List() },
					{ "hud_skins", skins->ListSkins() }
				};
			});
		}

		std::string ApplyBundle(const std::string& a_id)
		{
			auto*       b = UI::BundleManager::GetSingleton();
			const auto  list = b->List();
			const auto  it = std::ranges::find_if(list, [&](const UI::BundleInfo& i) { return FormUtils::IEquals(i.id, a_id); });
			std::string msg;
			if (it == list.end()) Fail("no_such", std::format("there is no bundle '{}'", a_id));
			if (!b->Apply(*it, msg)) Fail("failed", msg);
			return msg;
		}

		json Bundle(const json& a_args, std::size_t)
		{
			const auto set = Text(a_args, "set");
			return OnMain([set]() {
				if (set) UI::Themes::GetSingleton()->Remember(*set);
				const std::string msg = set ? ApplyBundle(*set) : std::string{};
				json              list = json::array();
				for (const auto& b : UI::BundleManager::GetSingleton()->List()) {
					list.push_back({ { "id", b.id }, { "name", UI::Tr(b.nameEn.c_str(), b.nameRu.c_str()) }, { "preset", b.hudPreset }, { "hud_skin", b.hudSkin }, { "window_skin", b.menuSkin }, { "icon_pack", b.iconPack }, { "missing", b.missing } });
				}
				// "last": parts of it may have been changed since
				return json{ { "active", OrNull(UI::BundleManager::GetSingleton()->Current().empty() ? nullptr : UI::BundleManager::GetSingleton()->Current().c_str()) }, { "last", Core::ConfigManager::GetSingleton()->Get().activeBundle }, { "message", msg }, { "bundles", std::move(list) } };
			});
		}

		// "#RRGGBB"
		std::optional<ImVec4> Colour(const json& a_args, const char* a_name)
		{
			const auto text = Text(a_args, a_name);
			if (!text) return std::nullopt;
			std::uint32_t rgb = 0;
			const char*   end = text->data() + text->size();
			if (text->size() != 7 || (*text)[0] != '#' || std::from_chars(text->data() + 1, end, rgb, 16).ptr != end) Fail("bad_args", std::format("'{}' must be \"#RRGGBB\"", a_name));
			return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, 1.0f);
		}

		json ThemeCommand(const json& a_args, std::size_t)
		{
			using UI::Themes;
			const auto action = Text(a_args, "do").value_or("list");
			const auto id = Text(a_args, "id").value_or(""), name = Text(a_args, "name").value_or("");
			const auto accent = Colour(a_args, "accent"), back = Colour(a_args, "background");
			const auto number = [&](const char* a_k, double a_lo, double a_hi) -> std::optional<float> {
				const auto it = a_args.find(a_k);
				if (it == a_args.end() || it->is_null()) return std::nullopt;
				if (!it->is_number() || it->get<double>() < a_lo || it->get<double>() > a_hi) Fail("bad_args", std::format("'{}' must be from {} to {}", a_k, a_lo, a_hi));
				return it->get<float>();
			};
			const auto opacity = number("opacity", 0.3, 1.0), text = number("text", 0.8, 1.3);
			int        parts = -1;
			if (const auto p = Text(a_args, "parts")) {
				parts = 0;
				std::istringstream in(FormUtils::ToLower(*p));
				for (std::string one; std::getline(in, one, '+');) parts |= 1 << IndexOf(Themes::kPartKeys, FormUtils::Trim(one), "parts");
			}
			static constexpr const char* kDo[] = { "list", "apply", "back", "first", "again", "save", "tune" };
			(void)IndexOf(kDo, action, "do");
			return OnMain([=]() {
				auto*       t = Themes::GetSingleton();
				std::string msg;
				bool        ok = true;
				if (action == "apply") {
					if (std::ranges::find(t->List(), id, &Themes::Look::id) == t->List().end()) Fail("no_such", std::format("there is no theme '{}'", id));
					ok = t->Apply(id, parts >= 0 ? parts : Core::ConfigManager::GetSingleton()->Get().themeParts, msg);
				} else if (action == "back" || action == "again") {
					if ((action == "back" ? t->BackTo() : t->AgainTo()).empty()) Fail("not_available", "nothing to bring back");
					ok = action == "back" ? t->Back(msg) : t->Again(msg);
				} else if (action == "first") {
					if (t->BackTo().empty()) Fail("not_available", "nothing to bring back");
					ok = t->First(msg);
				} else if (action == "save") {
					if (FormUtils::Trim(name).empty()) Fail("bad_args", "'name' is missing");
					ok = t->SaveMine(name, msg);
				} else if (action == "tune") {
					auto now = Themes::Current();
					if (accent) now.accent = *accent;
					if (back) now.back = *back;
					if (opacity) now.opacity = *opacity;
					if (text) now.text = *text;
					t->Remember("tune");
					t->Set(now);
				}
				json list = json::array();
				for (const auto& x : t->List()) list.push_back({ { "id", x.id }, { "name", x.name }, { "mine", x.mine } });
				const auto back_ = t->BackTo(), again_ = t->AgainTo();
				const auto cfg = Core::ConfigManager::GetSingleton()->Get();
				json       on = json::array();
				for (int i = 0; i < 4; ++i) {
					if (cfg.themeParts & (1 << i)) on.push_back(Themes::kPartKeys[i]);
				}
				return json{ { "ok", ok }, { "message", msg }, { "last", cfg.activeBundle }, { "parts", std::move(on) }, { "back", back_.empty() ? json(nullptr) : json(back_) }, { "again", again_.empty() ? json(nullptr) : json(again_) },
					{ "themes", std::move(list) } };
			});
		}

		json Scale(const json& a_args, std::size_t)
		{
			std::optional<float> set;
			if (const auto it = a_args.find("set"); it != a_args.end() && !it->is_null()) {
				if (!it->is_number() || it->get<double>() < 0.6 || it->get<double>() > 2.5) Fail("bad_args", "'set' must be from 0.6 to 2.5");
				set = it->get<float>();
			}
			std::optional<float> hud;
			if (const auto it = a_args.find("hud"); it != a_args.end() && !it->is_null()) {
				if (!it->is_number() || it->get<double>() < 0.6 || it->get<double>() > 2.0) Fail("bad_args", "'hud' must be from 0.6 to 2");
				hud = it->get<float>();
			}
			return OnMain([set, hud]() {
				if (hud) Core::ConfigManager::GetSingleton()->Update([&](Core::PluginConfig& c) { c.hudScale = *hud; });
				if (set) {
					Core::ConfigManager::GetSingleton()->Update([&](Core::PluginConfig& c) { c.uiScale = *set; });
					OverlayRenderer::GetSingleton()->RequestThemeApply();
				}
				const auto cfg = Core::ConfigManager::GetSingleton()->Get();
				return json{ { "scale", Num(cfg.uiScale) }, { "min", 0.6 }, { "max", 2.5 }, { "hud", Num(cfg.hudScale) }, { "hud_min", 0.6 }, { "hud_max", 2.0 } };
			});
		}

		// ------------------------------------------------------------------ settings

		// what a changed setting needs besides being stored, as Elerium's own windows do it
		void AfterChange(const std::string& a_name, const Core::PluginConfig& a_old, const Core::PluginConfig& a_new)
		{
			if (a_old.uiScale != a_new.uiScale || a_old.uiTheme != a_new.uiTheme) OverlayRenderer::GetSingleton()->RequestThemeApply();
			if (a_name.starts_with("[hotkeys]") || a_name.starts_with("[loot]")) UI::HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
			if (a_name.starts_with("[loot]")) UI::LootPanel::GetSingleton()->ApplyQuickLootMode();
			if (a_name.starts_with("[inventory]")) {
				auto* cap = HUD::ItemCapture::GetSingleton();
				if (a_old.inventoryIconSize != a_new.inventoryIconSize) cap->SetIconSize(a_new.inventoryIconSize);
				if (a_old.inventoryIconNormalize != a_new.inventoryIconNormalize || a_old.inventoryIconBrightness != a_new.inventoryIconBrightness) {
					cap->SetBrightness(a_new.inventoryIconNormalize ? a_new.inventoryIconBrightness : 0.0f);
				}
				if (a_old.inventoryIconNative != a_new.inventoryIconNative) cap->SetNativeRenderer(a_new.inventoryIconNative);
				UI::InventoryLayouts::GetSingleton()->Invalidate();
				Game::InventoryModel::GetSingleton()->MarkDirty();
			}
			if (a_old.simpleMode != a_new.simpleMode) SettingsCenter::GetSingleton()->OpenFirstPage();
		}

		// those that name a file or a language are set by whoever reads it
		bool SetByOwner(const std::string& a_name, const std::string& a_value)
		{
			if (a_name == "[general] active_preset") LoadPreset(a_value);
			else if (a_name == "[general] active_bundle") {
				if (a_value.empty()) return false;  // no bundle: only the name goes
				ApplyBundle(a_value);
			}
			else if (a_name == "[inventory] menu_skin") LoadWindowSkin(a_value);
			else if (a_name == "[inventory] tween_skin") LoadTabSkin(a_value);
			else if (a_name == "[general] icon_pack") UI::BundleManager::SetIconPack(a_value.empty() ? a_value : OneOf(UI::BundleManager::IconPacks(), a_value, "icon pack"));
			else if (a_name == "[general] language") {
				std::vector<std::string> codes;
				for (const auto& l : UI::AvailableLanguages()) codes.push_back(l.code);
				UI::SetUiLanguageCode(OneOf(codes, a_value, "language"));
			} else if (a_name == "[inventory] layout" && !a_value.empty()) {
				(void)OneOf(UI::InventoryLayouts::GetSingleton()->List(), a_value, "inventory layout");
				return false;
			} else return false;
			return true;
		}

		json Settings(const json& a_args, std::size_t)
		{
			auto                       name = FormUtils::ToLower(FormUtils::Trim(Text(a_args, "name").value_or("")));
			std::optional<std::string> value;
			if (const auto it = a_args.find("value"); it != a_args.end() && !it->is_null()) {
				if (it->is_structured()) Fail("bad_args", "'value' must be a string, a number or true / false");
				value = it->is_string() ? it->get<std::string>() : Dump(*it);
				if (value->find_first_of(";#\r\n") != std::string::npos) Fail("bad_args", "'value' cannot have ; # or a new line in it");
				if (name.empty()) Fail("bad_args", "'name' is missing");
			}
			return OnMain([name, value]() {
				auto*      cm = Core::ConfigManager::GetSingleton();
				const auto all = cm->Settings();
				// "[inventory] cell_size", "inventory.cell_size" or "cell_size" when only one section has it
				const auto dotted = [](const std::string& a_n) {
					const auto c = a_n.find("] ");
					return a_n.substr(1, c - 1) + "." + a_n.substr(c + 2);
				};
				if (name.empty()) {
					json out = json::object();
					for (const auto& [n, v] : all) out[dotted(n)] = v;
					return json{ { "settings", std::move(out) } };
				}
				std::vector<std::string> found;
				for (const auto& [n, v] : all) {
					const auto d = dotted(n);
					if (name == n || name == d) {
						found = { n };
						break;
					}
					if (d.ends_with("." + name)) found.push_back(n);
				}
				if (found.empty()) Fail("no_such", std::format("there is no setting '{}'", name));
				if (found.size() > 1) Fail("bad_args", std::format("more than one: {}", Joined(found)));
				const auto& full = found.front();
				bool        exact = true;
				const auto  valueNow = [&]() {
					for (const auto& [n, v] : cm->Settings()) {
						if (n == full) return v;
					}
					return std::string{};
				};
				const auto before = valueNow();
				if (value && !SetByOwner(full, *value)) {
					const auto old = cm->Get();
					auto       probe = old;
					if (!Core::ConfigManager::Read(probe, full, *value, exact)) Fail("bad_value", std::format("'{}' was not understood for {}; it stays {}", *value, dotted(full), before));
					bool same = true;
					cm->Update([&](Core::PluginConfig& c) { (void)Core::ConfigManager::Read(c, full, *value, same); });
					AfterChange(full, old, cm->Get());
				}
				return json{ { "name", dotted(full) }, { "value", valueNow() }, { "before", before }, { "exact", exact } };
			});
		}

		// ------------------------------------------------------------------ feed

		json Feed(const json& a_args, std::size_t a_room)
		{
			const auto  limit = static_cast<std::size_t>(Integer(a_args, "limit", 20, 1, 100));
			const auto  log = Game::CombatTracker::GetSingleton()->GetFeedLog();  // it has a lock of its own
			const auto  now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
			json        lines = json::array();
			std::size_t used = 1024;
			for (auto it = log.rbegin(); it != log.rend() && lines.size() < limit; ++it) {
				json line{ { "age", static_cast<double>(now - it->atMs) / 1000.0 }, { "source", it->source }, { "text", it->text }, { "count", it->count }, { "seconds", Num(it->seconds) },
					{ "shown", it->dropped == nullptr }, { "why", OrNull(it->dropped) } };
				used += Dump(line).size() + 1;
				if (used > a_room) break;
				lines.push_back(std::move(line));
			}
			return json{ { "total", log.size() }, { "lines", std::move(lines) } };
		}

		constexpr Command kCommands[] = {
			{ "page", "Which Elerium window and page is open; open another one.",
				R"({"open":"str?","section":"str?","tab":"str?","view":"str?","widget":"str?","preview":"bool?"})", &Page },
			{ "pointer", "The mouse and keys for Elerium's own windows: move, click, double, right, middle, down, up, wheel, drag, read.",
				R"({"action":"str?","x":"float?","y":"float?","to_x":"float?","to_y":"float?","amount":"int?","text":"str?","key":"str?","mods":"str?"})", &Pointer },
			{ "ui", "Every element and text of Elerium's open windows, with its place.",
				R"({"window":"str?","search":"str?","texts":"bool?","offset":"int?","limit":"int?"})", &Ui },
			{ "widgets", "The widgets of the HUD preset: where they are, what they show, why one is not seen.", R"({"id":"str?"})", &Widgets },
			{ "craft", "The workbench in use: what can be made and why not; make it.",
				R"({"do":"str?","id":"int?","index":"int?","count":"int?","name":"str?","power":"float?","confirm":"bool?","can_make":"bool?","search":"str?","offset":"int?","limit":"int?"})", &Craft },
			{ "preset", "The HUD presets; switch to one.", R"({"set":"str?"})", &Preset },
			{ "skin", "The skins of the windows, the Tab menu and the HUD; put one on.", R"({"windows":"str?","tab_menu":"str?","hud":"str?"})", &Skin },
			{ "bundle", "The ready-made bundles; apply one.", R"({"set":"str?"})", &Bundle },
			{ "theme", "Themes: list, apply (all of one or parts), back, again, save the look in use, tune the colours.",
				R"({"do":"str?","id":"str?","parts":"str?","name":"str?","accent":"str?","background":"str?","opacity":"float?","text":"float?"})", &ThemeCommand },
			{ "scale", "The size of the windows and of the HUD; set them.", R"({"set":"float?","hud":"float?"})", &Scale },
			{ "settings", "Every setting of EleriumUI.ini, or one by name; change it.", R"({"name":"str?","value":"str?"})", &Settings },
			{ "feed", "The last lines sent to the notification feed.", R"({"limit":"int?"})", &Feed },
		};
	}

	std::span<const Command> UiCommands() { return kCommands; }
}
