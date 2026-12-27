// Elerium UI without the game: Studio, the settings and the HUD (in preview) drawn into a picture, driven by a
// script. It is linked from the .obj files of the last build, so it shows what the DLL would. What needs the
// game itself (inventory, hiding, telemetry) is not reached. How to run: tools/bench/README.md
#include <d3d11.h>
#include "API/SpfCommands.h"
#include "Core/Config.h"
#include "Core/SessionManager.h"
#include "HUD/ItemCapture.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/HudCanvasRenderer.h"
#include "HUD/TextureManager.h"
#include "Game/CombatTracker.h"
#include "Game/EnchantModel.h"
#include "Game/GameEvents.h"
#include "UI/CraftWindow.h"
#include "Game/GameTelemetry.h"
#include "UI/Bundles.h"
#include "UI/Clock.h"
#include "UI/EditorWindow.h"
#include "UI/SettingsCenter.h"
#include "UI/InventoryWindow.h"
#include "UI/OverlayRenderer.h"
#include "UI/ScreenElements.h"
#include "UI/FastImGuiDX11.h"
#include "UI/Localization.h"
#include "UI/MenuSkin.h"
#include "UI/Theme.h"
#include "UI/ShareSet.h"
#include "UI/Diagnostics.h"
#include "API/SpfBridge.h"
#include "API/SpfPluginApi.h"
#include "Utils/FormUtils.h"
#include "Utils/ThreadLog.h"
#include "Utils/UserFiles.h"
#include "UI/InventoryLayout.h"
#include <fstream>
#include <iostream>
using namespace Elerium;
namespace Elerium::UI
{
	struct BenchAccess
	{
		// a made-up 3D icon: a dark blade of w x h, its upper (right) end red
		static void Sprite(ID3D11Device* a_dev, const std::string& a_key, int a_w, int a_h)
		{
			std::vector<std::uint8_t> px(static_cast<std::size_t>(a_w * a_h) * 4);
			for (int y = 0; y < a_h; ++y) for (int x = 0; x < a_w; ++x) {
				auto* p = &px[static_cast<std::size_t>(y * a_w + x) * 4]; const bool end = a_h >= a_w ? y < a_h / 6 : x > a_w * 5 / 6;
				p[0] = end ? 170 : 52; p[1] = end ? 40 : 54; p[2] = end ? 30 : 60; p[3] = 255;
			}
			auto* c = HUD::ItemCapture::GetSingleton(); std::scoped_lock lk(c->mtx_); HUD::ItemCapture::Entry e;  // the atlas asks the game for its device: a texture of our own
			D3D11_TEXTURE2D_DESC d{ (UINT)a_w, (UINT)a_h, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0 }; const D3D11_SUBRESOURCE_DATA init{ px.data(), (UINT)a_w * 4, 0 };
			ID3D11Texture2D* tex{}; if (FAILED(a_dev->CreateTexture2D(&d, &init, &tex)) || FAILED(a_dev->CreateShaderResourceView(tex, nullptr, &e.sprite.srv))) return;
			e.sprite.texId = (ImTextureID)e.sprite.srv; e.sprite.width = a_w; e.sprite.height = a_h; c->icons_.insert_or_assign(a_key, e);
		}
		// the character's column, the sets' switchers and the bag's footer, as the window draws them
		static void Character(float a_w)
		{
			auto* win = InventoryWindow::GetSingleton(); Game::InvSnapshot s; s.playerName = "Довакин"; s.raceName = "Норд"; s.level = 17; s.levelProgress = 0.4f; s.damageRight = 34; s.damageLeft = 12; s.armorRating = 118;
			s.health = 230; s.healthMax = 320; s.magicka = 145; s.magickaMax = 250; s.stamina = 235; s.staminaMax = 280; s.carry = 287; s.carryMax = 300; s.gold = 12450; s.resist = { 10, 0, 50, 0, -25, 100 };
			ImGui::SetNextWindowPos({ 60, 40 }); ImGui::SetNextWindowSize({ 1800, 1000 }); ImGui::Begin("Bench", nullptr, ImGuiWindowFlags_NoTitleBar);
			win->RenderCharacterColumn(s, nullptr, a_w, 820); ImGui::SameLine(0, 40);
			const ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddRect(p, { p.x + a_w * 1.6f, p.y + 820 }, IM_COL32(120, 100, 70, 255)); win->RenderLoadoutSwitchers(p, { p.x + a_w * 1.6f, p.y + 820 });
			ImGui::SetCursorScreenPos({ 75, 900 }); ImGui::BeginChild("f", { a_w * 2.7f, 90 }); win->RenderFooter(s); ImGui::EndChild(); ImGui::End();
		}
	};
}
static LONG WINAPI Crash(EXCEPTION_POINTERS* e)
{
	std::cerr << "CRASH " << std::hex << e->ExceptionRecord->ExceptionCode << " at +" << (reinterpret_cast<std::uintptr_t>(e->ExceptionRecord->ExceptionAddress) - reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))) << std::endl;
	TerminateProcess(GetCurrentProcess(), 3); return 0;
}
static std::atomic<int> g_step{ 0 };
static DWORD            g_main{ 0 };
static std::atomic<int> g_beat{ 0 };  // frames drawn: a long "frames n" beside a running game is slow, not stuck
static void Watch()
{
	int last = -1, beat = -1;
	for (;;) {
		Sleep(6000);
		if (g_step == last && g_beat == beat) {
			std::cerr << "STUCK after step " << last << ", frame " << beat << std::endl;
			// where: the main thread's return addresses inside this program, looked up in bench.map
			if (HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, g_main)) {
				SuspendThread(t);
				CONTEXT c{}; c.ContextFlags = CONTEXT_FULL; GetThreadContext(t, &c);
				const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
				auto where = [&](std::uintptr_t a) { HMODULE m{}; char n[MAX_PATH]{}; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(a), &m); GetModuleFileNameA(m, n, MAX_PATH); std::string s = n; std::cerr << "  " << s.substr(s.find_last_of('\\') + 1) << "+" << std::hex << (a - reinterpret_cast<std::uintptr_t>(m)) << std::dec << std::endl; };
				(void)base;
				for (int i = 0; i < 24 && c.Rip; ++i) {
					where(c.Rip);
					DWORD64 b = 0; auto* f = RtlLookupFunctionEntry(c.Rip, &b, nullptr);
					if (!f) { c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp); c.Rsp += 8; continue; }
					void* h = nullptr; DWORD64 e = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, b, c.Rip, f, &c, &h, &e, nullptr);
				}
			}
			EnumWindows([](HWND h, LPARAM) -> BOOL { DWORD p; GetWindowThreadProcessId(h, &p); if (p == GetCurrentProcessId() && IsWindowVisible(h)) EnumChildWindows(h, [](HWND c, LPARAM) -> BOOL { char b[1500]{}; GetWindowTextA(c, b, 1500); std::cerr << "  [" << b << "]" << std::endl; return TRUE; }, 0); return TRUE; }, 0);
			TerminateProcess(GetCurrentProcess(), 4);
		}
		last = g_step;
		beat = g_beat;
	}
}
// the bridge's commands as SPF gets them
static std::map<std::string, std::pair<SPF_CommandCallback, void*>> g_commands;
static void TakeCommands()
{
	static SPF_PluginApiV1 api{ SPF_PLUGIN_API_VERSION, [](const char*, const char*) { return true; },
		[](const char*, const char* n, const char*, const char*, SPF_CommandCallback c, void* u) { g_commands[n] = { c, u }; return true; }, nullptr, nullptr };
	SKSE::MessagingInterface::Message msg{};
	msg.type = SPF_MSG_REQUEST_API; msg.data = &api; msg.dataLen = sizeof(api);
	API::SpfBridge::OnMessage(msg);
}
// bench.exe <script> [language] [preset]; the script's words are in the README
int main(int argc, char** argv)
{
	SetUnhandledExceptionFilter(Crash);
	(void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	g_main = GetCurrentThreadId(); std::thread(Watch).detach();
	// the screen: BENCH_SCREEN=3440x1440; 1920 x 1080 when not set
	UINT W = 1920, H = 1080;
	if (const char* s = std::getenv("BENCH_SCREEN")) (void)sscanf_s(s, "%ux%u", &W, &H);
	ID3D11Device* dev{}; ID3D11DeviceContext* ctx{};
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx))) return 1;
	D3D11_TEXTURE2D_DESC td{ W, H, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0 };
	ID3D11Texture2D *rt{}, *st{}; dev->CreateTexture2D(&td, nullptr, &rt);
	ID3D11RenderTargetView* rtv{}; dev->CreateRenderTargetView(rt, nullptr, &rtv);
	td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; dev->CreateTexture2D(&td, nullptr, &st);
	UserFiles::SetRoot("User"); Core::ConfigManager::GetSingleton()->Load(); UserFiles::Adopt();
	auto cfg = Core::ConfigManager::GetSingleton()->Get();
	UI::SetUiLanguageCode(argc > 2 ? argv[2] : "ru");
	ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr;
	float sc = 1.0f;
	auto style = [&]() { ImGuiStyle f; f.FontSizeBase = ImGui::GetStyle().FontSizeBase; ImGui::GetStyle() = f; UI::Theme::SetPalette(UI::Theme::Palette::Hearth); UI::Theme::ApplyEleriumStyle(ImGui::GetStyle()); if (sc != 1.0f) ImGui::GetStyle().ScaleAllSizes(sc); ImGui::GetStyle().FontSizeBase = 17.5f * sc; };
	io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 17.5f);
	ImFontConfig mc; mc.MergeMode = true; io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/seguisym.ttf", 17.0f, &mc);
	style();
	if (!UI::FastImGuiDX11::Init(dev, ctx)) return 2;
	HUD::TextureManager::GetSingleton()->Initialize(dev);
	UI::MenuSkinManager::GetSingleton()->Init();
	auto* eng = HUD::HudLayoutEngine::GetSingleton();
	HUD::TextureManager::GetSingleton()->SetIconPack(cfg.iconPack); eng->EnsureBuiltInPresetsExist(); eng->LoadActivePresetFromConfig();
	std::string m; eng->LoadPreset(argc > 3 ? argv[3] : "BrassAutomaton", m); std::cout << "preset: " << m << "\n";
	eng->SetPreviewMode(true);
	float sky = 0.0f; std::optional<Game::HudTelemetrySnapshot> hands;
	auto frame = [&]() {
		// WARP draws behind us: beside a running game hundreds of frames would pile up, and a shot wait for all of them
		static ID3D11Query* done = nullptr;
		if (!done) { D3D11_QUERY_DESC q{ D3D11_QUERY_EVENT, 0 }; dev->CreateQuery(&q, &done); }
		if (done && ++g_beat % 8 == 0) { ctx->End(done); BOOL b = FALSE; while (ctx->GetData(done, &b, sizeof(b), 0) == S_FALSE) Sleep(0); }
		D3D11_VIEWPORT vp{ 0, 0, (float)W, (float)H, 0, 1 }; ctx->RSSetViewports(1, &vp);
		const float c[4]{ .23f + sky * .62f, .27f + sky * .60f, .30f + sky * .60f, 1 }; ctx->OMSetRenderTargets(1, &rtv, nullptr); ctx->ClearRenderTargetView(rtv, c);
		UI::FastImGuiDX11::NewFrame(); io.DisplaySize = { (float)W, (float)H }; io.DeltaTime = 1 / 60.f; UI::OverlayRenderer::GetSingleton()->DrivePointer(io, true, false); ImGui::NewFrame();
		UI::EditorWindow::GetSingleton()->Render();
		const bool drag = !UI::EditorWindow::GetSingleton()->ShouldSuppressCanvasDrag();
		HUD::HudCanvasRenderer::GetSingleton()->Render(hands ? *hands : Game::GameTelemetry::GetSingleton()->GetLatestSnapshot(), io.DisplaySize, 1 / 60.f, true, drag);
		UI::OverlayRenderer::GetSingleton()->ReadPointer(); ImGui::Render(); UI::FastImGuiDX11::RenderDrawData(ImGui::GetDrawData());
	};
	auto feed = [&]() { Game::CombatTracker::GetSingleton()->UpdateOnMainThread(0.0f, eng->GetPublished()->preset.worldHud, 0, true, false, false, false, false); };
	std::ifstream in(argv[1]); std::string line;
	while (std::getline(in, line)) {
		++g_step; std::istringstream ss(line); std::string op; ss >> op; float x = 0, y = 0;
		if (op == "frames") { int n; ss >> n; while (n--) frame(); }
		else if (op == "click" || op == "rclick" || op == "move") { ss >> x >> y; io.AddMousePosEvent(x, y); frame(); frame(); if (op != "move") { int b = op == "rclick"; io.AddMouseButtonEvent(b, true); frame(); frame(); io.AddMouseButtonEvent(b, false); frame(); frame(); frame(); } }
		else if (op == "down") { io.AddMouseButtonEvent(0, true); frame(); frame(); }
		else if (op == "up") { io.AddMouseButtonEvent(0, false); frame(); frame(); }
		else if (op == "wheel") { ss >> y; io.AddMouseWheelEvent(0, y); for (int i = 0; i < 12; ++i) frame(); }
		else if (op == "text") { std::string t; std::getline(ss >> std::ws, t); io.AddInputCharactersUTF8(t.c_str()); for (int i = 0; i < 4; ++i) frame(); }
		else if (op == "scale") { ss >> sc; style(); frame(); frame(); frame(); }
		else if (op == "load") { std::string t; std::getline(ss >> std::ws, t); eng->LoadPreset(t, m); std::cout << m << "\n"; frame(); }
		else if (op == "simple") { int n; ss >> n; UI::SettingsCenter::GetSingleton()->SetSimple(n != 0); frame(); }
		else if (op == "export") { std::string t; std::getline(ss >> std::ws, t); bool k = UI::ShareSet::GetSingleton()->Export(t, m); std::cout << "EXPORT " << k << " " << m << "\n"; }
		else if (op == "import") { std::string t; std::getline(ss >> std::ws, t); bool k = UI::ShareSet::GetSingleton()->Import(FormUtils::Utf8ToPath(t), m); std::cout << "IMPORT " << k << " " << m << "\n"; frame(); }
		else if (op == "nudge") { for (auto& w : eng->GetPresetCopy().widgets) { eng->SetSelectedWidgetId(w.id); break; } eng->NudgeSelectedWidget(40, 0); frame(); eng->FlushPresetIfDirty(); Sleep(300); }
		else if (op == "delete") { std::string t; std::getline(ss >> std::ws, t); std::cout << "DELETE " << eng->DeletePreset(t) << "\n"; }
		else if (op == "cfg") { auto c = Core::ConfigManager::GetSingleton()->Get(); std::cout << "CFG preset=" << c.activePreset << " menuSkin=" << c.menuSkin << " tween=" << c.tweenSkin << " layout=" << c.inventoryLayout << " pack=" << c.iconPack << " theme=" << c.uiTheme << " scale=" << c.uiScale << " simple=" << c.simpleMode << "\n"; }
		else if (op == "sleep") { int n; ss >> n; Sleep(n); }
		else if (op == "stages") { frame(); auto& g = UI::FastImGuiDX11::LastStages(); std::cout << "STAGES tex " << g.texturesUs << " buf " << g.buffersUs << " save " << g.saveUs << " cmd " << g.commandsUs << " rest " << g.restoreUs << " made " << g.texturesMade << "\n"; }
		else if (op == "page") { int n; ss >> n; UI::SettingsCenter::GetSingleton()->SetPage(static_cast<UI::SettingsPage>(n)); frame(); }
		else if (op == "report") { UI::Diagnostics::GetSingleton()->SaveReport(); Sleep(1500); }
		else if (op == "notes") { UI::Diagnostics::GetSingleton()->Note("MagicMenu", UI::Diagnostics::Menu::Ours); UI::Diagnostics::GetSingleton()->Note("Crafting Menu", UI::Diagnostics::Menu::Yielded, "Hearthcooking.dll"); }
		else if (op == "message") { std::string t; std::getline(ss >> std::ws, t); Game::CombatTracker::GetSingleton()->PushGameMessage(t, "added"); feed(); }
		else if (op == "loot") { std::string t; std::getline(ss >> std::ws, t); Game::CombatTracker::GetSingleton()->PushExternalNotification(t, 2, HUD::IconId::LootBag, 6.0f); feed(); }
		else if (op == "preload") { UI::BundleManager::GetSingleton()->Preload(); Sleep(1500); }
		else if (op == "times") { std::cout << "TIMES"; for (int i = 0; i < 6; ++i) { const auto a = std::chrono::steady_clock::now(); frame(); std::cout << " " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); } std::cout << " ms\n"; }
		else if (op == "command") {
			// a command of the bridge with its JSON
			if (g_commands.empty()) TakeCommands();
			std::string n, t; ss >> n; std::getline(ss >> std::ws, t);
			std::string out(65536, '\0'); const auto& c = g_commands.at(n);
			const bool k = c.first(t.c_str(), out.data(), (uint32_t)out.size(), c.second);
			std::cout << "COMMAND " << k << " " << out.c_str() << std::endl; feed();
		}
		else if (op == "expand") { std::string t; std::getline(ss >> std::ws, t); std::cout << "EXPAND " << FormUtils::ExpandTextMarkup(t) << std::endl; }
		else if (op == "boxes") {
			// where each widget of the preset really draws (its text and plates too), alone on the screen
			const auto full = eng->GetPresetCopy();
			for (const auto& w : full.widgets) {
				if (!w.enabled) continue;
				eng->WithPresetWrite([&](HUD::HudPreset& p) { p = full; p.name = "Bench"; p.stock = false; std::erase_if(p.widgets, [&](const HUD::HudWidgetConfig& o) { return o.id != w.id; }); }, false);
				ImVec2 lo(1e9f, 1e9f), hi(-1e9f, -1e9f);
				for (int f = 0; f < 3; ++f) {
					UI::FastImGuiDX11::NewFrame(); io.DisplaySize = { (float)W, (float)H }; io.DeltaTime = 1 / 60.f; UI::OverlayRenderer::GetSingleton()->DrivePointer(io, true, false); ImGui::NewFrame();
					HUD::HudCanvasRenderer::GetSingleton()->Render(hands ? *hands : Game::GameTelemetry::GetSingleton()->GetLatestSnapshot(), io.DisplaySize, 1.0f, true, false);
					auto* dl = ImGui::GetBackgroundDrawList();
					if (f == 2) for (const auto& c : dl->CmdBuffer) for (unsigned i = 0; i + 2 < c.ElemCount; i += 3) {
						// a triangle as far as its clip rectangle lets it be seen
						ImVec2 a(1e9f, 1e9f), z(-1e9f, -1e9f);
						bool   seen = false;
						for (unsigned k = 0; k < 3; ++k) {
							const auto& v = dl->VtxBuffer[c.VtxOffset + dl->IdxBuffer[c.IdxOffset + i + k]];
							seen |= (v.col >> 24) >= 40 && v.col != IM_COL32(60, 205, 245, 70);  // not the soft end of a glow, nor the safe zone's frame
							a.x = std::min(a.x, v.pos.x); a.y = std::min(a.y, v.pos.y); z.x = std::max(z.x, v.pos.x); z.y = std::max(z.y, v.pos.y);
						}
						const bool all = c.ClipRect.x <= 0 && c.ClipRect.y <= 0 && c.ClipRect.z >= W && c.ClipRect.w >= H;  // past the screen's edge: told
						if (!all) { a.x = std::max(a.x, c.ClipRect.x); a.y = std::max(a.y, c.ClipRect.y); z.x = std::min(z.x, c.ClipRect.z); z.y = std::min(z.y, c.ClipRect.w); }
						if (!seen || a.x >= z.x || a.y >= z.y) continue;
						lo.x = std::min(lo.x, a.x); lo.y = std::min(lo.y, a.y); hi.x = std::max(hi.x, z.x); hi.y = std::max(hi.y, z.y);
					}
					ImGui::Render();
				}
				const auto r = HUD::ComputeWidgetRect(w, io.DisplaySize, full.safeZoneMarginX, full.safeZoneMarginY);
				std::cout << "BOX|" << full.name << "|" << w.id << "|" << (int)w.kind << "|" << r.min.x << "|" << r.min.y << "|" << r.max.x << "|" << r.max.y
				          << "|" << lo.x << "|" << lo.y << "|" << hi.x << "|" << hi.y << std::endl;
			}
		}
		else if (op == "spf") {
			std::string name, args; ss >> name; std::getline(ss >> std::ws, args);
			Utils::MainThreadId().store(GetCurrentThreadId());
			UI::OverlayRenderer::GetSingleton()->SetEditorOpen(true);
			for (const auto& c : API::SpfBridge::UiCommands()) {
				if (name != c.name) continue;
				try { std::cout << "SPF " << line << "\n    " << API::SpfBridge::Dump(c.run(args.empty() ? nlohmann::json::object() : nlohmann::json::parse(args), 65536)).substr(0, 2400) << "\n"; }
				catch (const API::SpfBridge::Error& e) { std::cout << "SPF " << line << "\n    ERROR " << e.code << ": " << e.text << "\n"; }
			}
			frame();
		}
		else if (op == "event") {  // kind | title | status | objective ; its status | ... | pct
			std::string t; std::getline(ss >> std::ws, t); std::vector<std::string> p; std::istringstream q(t); for (std::string x; std::getline(q, x, '|');) p.push_back(FormUtils::Trim(x));
			Game::GameEvent e; e.kind = static_cast<Game::GameEvent::Kind>(std::stoi(p[0])); e.title = p[1]; e.status = p[2];
			for (std::size_t i = 3; i < p.size(); ++i) { if (p[i].starts_with("%")) { e.pct = std::stof(p[i].substr(1)); e.levelUp = e.pct >= 1.0f; } else { const auto c = p[i].find(';'); e.lines.emplace_back(p[i].substr(0, c), c == std::string::npos ? "" : p[i].substr(c + 1)); } }
			Game::GameEvents::GetSingleton()->Push(e);
		}
		else if (op == "enchant") {  // the page alone, in a window, with a made-up bench; 1 = all chosen, 2 = nothing chosen
			int how; ss >> how; using R = Game::EnchantRow; Game::EnchantSnapshot s; s.benchName = "Пентаграмма душ"; int i = 0;
			auto add = [&](R::Kind k, const char* n, bool c, bool u, float mag = 0, float mx = 0, const char* soul = "") { R r; r.index = i++; r.kind = k; r.name = n; r.chosen = c && how == 1; r.usable = u || how != 1; r.magnitude = mag; r.maxMagnitude = mx; r.soul = soul; s.rows.push_back(r); };
			for (const char* n : { "Стальной меч (отличный)", "Эбонитовый боевой топор", "Лук Фалкрита", "Кольчужный капюшон", "Серебряное кольцо с сапфиром и очень длинным названием" }) add(R::Kind::Item, n, i == 0, true);
			for (const char* n : { "Огненный урон", "Захват души", "Поглощение здоровья", "Повышение запаса сил", "Сопротивление магии" }) add(R::Kind::Effect, n, i == 5, i < 8, 14, i == 6 ? 0.0f : 25.0f);
			add(R::Kind::SoulGem, "Великий камень душ", true, true, 0, 0, "Великая"); add(R::Kind::SoulGem, "Малый камень душ", false, true, 0, 0, "Малая");
			add(R::Kind::Learn, "Железный кинжал холода", false, true); add(R::Kind::Learn, "Сапоги мула", false, false); s.rows[s.rows.size() - 2].teaches = "Урон холодом";
			if (how == 1) { s.hasItem = s.hasGem = s.weapon = true; s.effects = 1; s.effectsAllowed = 2; s.resultName = "Стальной меч огня"; s.resultEffects = { "Огненный урон 14" }; s.resultValue = 612; s.charge = 3000; s.cost = 21; s.message = "Зачаровано: Железный кинжал"; }
			Game::EnchantModel::GetSingleton()->Show(s);
			std::string n; float cx = -1, cy = -1; ss >> n >> cx >> cy;  // and a click there first
			for (int k = 0; k < 8; ++k) {
				if (cx >= 0) { io.AddMousePosEvent(cx, cy); if (k == 2 || k == 3) io.AddMouseButtonEvent(0, k == 2); }
				D3D11_VIEWPORT vp{ 0, 0, (float)W, (float)H, 0, 1 }; ctx->RSSetViewports(1, &vp); const float c[4]{ .23f, .27f, .30f, 1 }; ctx->OMSetRenderTargets(1, &rtv, nullptr); ctx->ClearRenderTargetView(rtv, c);
				UI::FastImGuiDX11::NewFrame(); io.DisplaySize = { (float)W, (float)H }; io.DeltaTime = 1 / 60.f; ImGui::NewFrame();
				ImGui::SetNextWindowPos({ 300, 120 }); ImGui::SetNextWindowSize({ 1240, 780 }); { const UI::SkinScope colours; ImGui::Begin("Bench"); UI::CraftWindow::GetSingleton()->RenderEnchant(); ImGui::End(); }
				ImGui::Render(); UI::FastImGuiDX11::RenderDrawData(ImGui::GetDrawData());
			}
			ctx->CopyResource(st, rt); D3D11_MAPPED_SUBRESOURCE mp; ctx->Map(st, 0, D3D11_MAP_READ, 0, &mp);
			std::ofstream o(n + ".raw", std::ios::binary); for (UINT r = 0; r < H; ++r) o.write((char*)mp.pData + r * mp.RowPitch, W * 4); ctx->Unmap(st, 0);
		}
		else if (op == "others") {  // hide an element of another mod; what is hidden
			std::string k; std::getline(ss >> std::ws, k); if (!k.empty()) eng->WithPresetWrite([&](HUD::HudPreset& p) { p.vanillaHud.hiddenExternal.push_back(k); });
			std::cout << "OTHERS " << eng->GetPresetCopy().name << " stock=" << eng->GetPresetCopy().stock << ":"; for (auto& h : eng->GetVanillaFlags().hiddenExternal) std::cout << " " << h; std::cout << "\n"; Sleep(300);
			std::ifstream f("User/other_huds.json"); std::string l, all; while (std::getline(f, l)) all += FormUtils::Trim(l); std::cout << "FILE " << all << "\n";
		}
		else if (op == "sky") { ss >> sky; frame(); }  // 0 the usual grey .. 1 a bright sky behind the HUD
		else if (op == "missing") { eng->AddMissingWidgets(m); std::cout << m << "\n"; frame(); }
		else if (op == "plain") { std::string t; std::getline(ss >> std::ws, t); for (std::size_t i; (i = t.find("\\n")) != std::string::npos;) t.replace(i, 2, "\n"); std::cout << "PLAIN [" << FormUtils::PlainText(t, true) << "] [" << FormUtils::PlainText(t, false) << "]\n"; }
		else if (op == "clock") {
			for (const char* s : { "Tirdas, 11:57 AM, 3rd of Sun's Dusk, 4E 201", "Тирдас, 9:05 PM, 3-й день", "11:57", "no time here", "A: 7:30 до полудня, x" }) {
				for (const bool h12 : { false, true }) std::cout << "CLOCK " << s << " -> " << UI::Clock::InDate(s, 23.95f, h12) << "\n";
			}
			std::cout << "CLOCK " << UI::Clock::Time(0.0f, true) << " | " << UI::Clock::Time(12.5f, true) << " | " << UI::Clock::Time(0.0f, false) << " | " << UI::Clock::Time(23.999f, false) << "\n";
		}
		else if (op == "character") {  // width name: made-up numbers
			float w; std::string n; ss >> w >> n; UI::OverlayRenderer::GetSingleton()->RequestThemeApply();
			const float sc = Core::ConfigManager::GetSingleton()->Get().uiScale; ImGui::GetStyle().FontSizeBase = 17.5f * sc;
			for (int k = 0; k < 4; ++k) {
				D3D11_VIEWPORT vp{ 0, 0, (float)W, (float)H, 0, 1 }; ctx->RSSetViewports(1, &vp); const float c[4]{ .05f, .05f, .05f, 1 }; ctx->OMSetRenderTargets(1, &rtv, nullptr); ctx->ClearRenderTargetView(rtv, c);
				UI::FastImGuiDX11::NewFrame(); io.DisplaySize = { (float)W, (float)H }; io.DeltaTime = 1 / 60.f; ImGui::NewFrame(); UI::BenchAccess::Character(w); ImGui::Render(); UI::FastImGuiDX11::RenderDrawData(ImGui::GetDrawData());
			}
			ctx->CopyResource(st, rt); D3D11_MAPPED_SUBRESOURCE mp; ctx->Map(st, 0, D3D11_MAP_READ, 0, &mp);
			std::ofstream o(n + ".raw", std::ios::binary); for (UINT r = 0; r < H; ++r) o.write((char*)mp.pData + r * mp.RowPitch, W * 4); ctx->Unmap(st, 0); ImGui::GetStyle().FontSizeBase = 17.5f;
		}
		else if (op == "hands") {  // things in the hands with made-up 3D icons: a sword, a shield, a staff on its side
			hands = Game::GameTelemetry::GetSingleton()->GetLatestSnapshot(); const auto put = [&](Game::EquippedSlotInfo& s, const char* k, int w, int h) { UI::BenchAccess::Sprite(dev, k, w, h); s.valid = true; s.name = k; s.sprite = k; s.icon = HUD::IconId::Sword; };
			put(hands->rightHand, "sword", 24, 128); put(hands->leftHand, "shield", 110, 128); put(hands->shoutSlot, "staff", 128, 16); put(hands->ammoSlot, "coming", 20, 128); hands->ammoSlot.isAmmo = true;
		}
		else if (op == "gamesize") { int v; ss >> v; HUD::HudCanvasRenderer::GetSingleton()->ViewAtGameSize(v != 0); }
		else if (op == "sizes") {
			// what each widget grew by, and whether any two lie on each other that did not at 100 %, or hang over the edge
			auto* c = HUD::HudCanvasRenderer::GetSingleton(); const auto p = eng->GetPresetCopy(); std::cout << "SIZES " << p.name;
			struct B { std::string id; HUD::WidgetRect a, b; }; std::vector<B> all;
			for (const auto& w : p.widgets) if (w.enabled) { const auto r = HUD::ComputeWidgetRect(w, io.DisplaySize, p.safeZoneMarginX, p.safeZoneMarginY); const auto pl = c->Scale().Of(w.id); all.push_back({ w.id, r, c->Scale().Seen(w, r) }); std::cout << " " << w.id << "=" << pl.k; }
			std::cout << "\n"; auto hit = [](const HUD::WidgetRect& x, const HUD::WidgetRect& y) { return x.min.x < y.max.x && y.min.x < x.max.x && x.min.y < y.max.y && y.min.y < x.max.y; };
			for (std::size_t i = 0; i < all.size(); ++i) {
				const auto& x = all[i]; if (x.b.min.x < std::min(0.0f, x.a.min.x) || x.b.min.y < std::min(0.0f, x.a.min.y) || x.b.max.x > std::max(io.DisplaySize.x, x.a.max.x) || x.b.max.y > std::max(io.DisplaySize.y, x.a.max.y)) std::cout << "BAD over the edge: " << x.id << "\n";
				for (std::size_t k = i + 1; k < all.size(); ++k) if (hit(x.b, all[k].b) && !hit(x.a, all[k].a)) std::cout << "BAD on each other: " << x.id << " " << all[k].id << "\n";
			}
		}
		else if (op == "skinfile") {  // the windows' skin in use, into a file
			std::string t; std::getline(ss >> std::ws, t); std::ofstream(FormUtils::Utf8ToPath(t), std::ios::binary) << UI::MenuSkinManager::GetSingleton()->InUse().dump(1);
		}
		else if (op == "undo") { eng->Undo(); frame(); }
		else if (op == "flush") { eng->FlushPresetIfDirty(); }
		else if (op == "info") {
			auto p = eng->GetPresetCopy(); std::cout << "INFO " << p.name << " stock=" << p.stock << " basedOn=" << p.basedOn << " sel=" << eng->GetSelectedWidgetId() << " |";
			for (auto& e : UI::ScreenElements()) std::cout << (int)UI::GetScreenState(p, e); std::cout << "\n"; }
		else if (op == "shot") {
			std::string n; ss >> n; frame(); ctx->CopyResource(st, rt); D3D11_MAPPED_SUBRESOURCE mp; ctx->Map(st, 0, D3D11_MAP_READ, 0, &mp);
			std::ofstream o(n + ".raw", std::ios::binary); for (UINT r = 0; r < H; ++r) o.write((char*)mp.pData + r * mp.RowPitch, W * 4); ctx->Unmap(st, 0); }
	}
	std::cout << "DONE" << std::endl; TerminateProcess(GetCurrentProcess(), 0);
}
