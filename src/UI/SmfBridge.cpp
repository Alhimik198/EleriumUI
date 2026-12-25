#include "UI/SmfBridge.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Core/PerfMonitor.h"
#include "Core/SessionManager.h"
#include "Game/InventoryModel.h"
#include "Game/VanillaHudSuppressor.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/ItemCapture.h"
#include "HUD/TextureManager.h"
#include "UI/HotkeyManager.h"
#include "UI/InventoryLayout.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "UI/Localization.h"
#include "UI/LootPanel.h"
#include "UI/MenuSkin.h"
#include "UI/OverlayRenderer.h"
#include "UI/ScreenElements.h"
#include "UI/SettingsCenter.h"
#include "Utils/UserFiles.h"
#include "UI/SetupWizard.h"
#include "Utils/KeyCodes.h"

namespace Elerium::UI::Smf
{
	namespace
	{
		std::int64_t NowMs() noexcept
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		std::mutex g_listsLock;
		Lists      g_lists;

		void EditFlags(const std::function<void(HUD::VanillaHudFlags&)>& a_edit, bool a_undo = true)
		{
			HUD::HudLayoutEngine::GetSingleton()->WithPresetWrite([&](HUD::HudPreset& p) { a_edit(p.vanillaHud); }, a_undo);
		}

		// the key being chosen: the framework's draw thread only, but for g_holdUntil
		int                       g_captureId = -1;
		std::int64_t              g_capturePolled = 0;
		std::array<bool, 256>     g_captureHeld{};  // down since before: not the answer (the click on the button)
		std::atomic<std::int64_t> g_holdUntil{ 0 };

		bool GameHasFocus()
		{
			DWORD pid = 0;
			::GetWindowThreadProcessId(::GetForegroundWindow(), &pid);
			return pid == ::GetCurrentProcessId();
		}

		// a virtual key as the DX code the ini and the hotkeys use; 0: not a key to bind
		std::uint32_t DxCode(int a_vk)
		{
			switch (a_vk) {
			case VK_LBUTTON:
			case VK_RBUTTON:
			case VK_CANCEL:
			case VK_SHIFT:
			case VK_CONTROL:
			case VK_MENU:
			case VK_LSHIFT:
			case VK_RSHIFT:
			case VK_LCONTROL:
			case VK_RCONTROL:
			case VK_LMENU:
			case VK_RMENU:
			case VK_LWIN:
			case VK_RWIN: return 0;
			case VK_MBUTTON: return 258;
			case VK_XBUTTON1: return 259;
			case VK_XBUTTON2: return 260;
			// the grey keys: a layout may report the numpad's codes for them
			case VK_INSERT: return 0xD2;
			case VK_DELETE: return 0xD3;
			case VK_HOME: return 0xC7;
			case VK_END: return 0xCF;
			case VK_PRIOR: return 0xC9;
			case VK_NEXT: return 0xD1;
			case VK_UP: return 0xC8;
			case VK_DOWN: return 0xD0;
			case VK_LEFT: return 0xCB;
			case VK_RIGHT: return 0xCD;
			case VK_DIVIDE: return 0xB5;
			case VK_SNAPSHOT: return 0xB7;
			case VK_PAUSE: return 0xC5;
			case VK_NUMLOCK: return 0x45;
			default: break;
			}
			const UINT sc = ::MapVirtualKeyW(static_cast<UINT>(a_vk), MAPVK_VK_TO_VSC_EX);
			const UINT low = sc & 0xFF, prefix = sc >> 8;
			if (low == 0 || low >= 0x80 || prefix == 0xE1) return 0;
			return prefix == 0xE0 ? low | 0x80 : low;
		}
	}

	// ------------------------------------------------------------------ settings
	Core::PluginConfig Config() { return Core::ConfigManager::GetSingleton()->Get(); }

	void Change(const std::function<void(Core::PluginConfig&)>& a_set, After a_after)
	{
		Core::ConfigManager::GetSingleton()->Update(a_set);  // written to the ini by MaybeAutoSave
		switch (a_after) {
		case After::Loot:
			Core::QueueMainTask([]() { LootPanel::GetSingleton()->ApplyQuickLootMode(); });
			break;
		case After::Keys:
			HotkeyManager::GetSingleton()->ReloadKeysFromConfig();
			break;
		case After::Icons:
			Core::QueueMainTask([]() {
				const auto c = Core::ConfigManager::GetSingleton()->Get();
				HUD::ItemCapture::GetSingleton()->SetIconSize(c.inventoryIconSize);
				HUD::ItemCapture::GetSingleton()->SetBrightness(c.inventoryIconNormalize ? c.inventoryIconBrightness : 0.0f);
			});
			break;
		case After::Theme:
			OverlayRenderer::GetSingleton()->RequestThemeApply();
			break;
		case After::Bag:
			Core::QueueMainTask([]() { Game::InventoryModel::GetSingleton()->MarkDirty(); });
			break;
		case After::Layout:
			Core::QueueMainTask([]() { InventoryLayouts::GetSingleton()->Invalidate(); });
			break;
		default:
			break;
		}
	}

	Info GetInfo()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		return { player && player->Is3DLoaded(), ELERIUM_VERSION_STRING };
	}

	std::string KeyName(std::uint32_t a_key) { return Utils::KeyCodes::ScanCodeToName(static_cast<int>(a_key)); }

	Lists GetLists()
	{
		static std::atomic<std::int64_t> s_last{ 0 };
		const auto                       now = NowMs();
		if (now - s_last.exchange(now) > 1000) {  // a page just opened: the files may have changed
			Core::QueueMainTask([]() {
				Lists l;
				l.skins = MenuSkinManager::GetSingleton()->List();
				l.layouts = InventoryLayouts::GetSingleton()->List();
				RefreshLanguages();
				for (const auto& f : AvailableLanguages()) l.languages.emplace_back(f.code, f.name);
				std::scoped_lock lk(g_listsLock);
				g_lists = std::move(l);
			});
		}
		std::scoped_lock lk(g_listsLock);
		return g_lists;
	}

	void SetLanguage(const std::string& a_code)
	{
		Core::QueueMainTask([a_code]() { SetUiLanguageCode(a_code); });
	}

	void SetWindowSkin(const std::string& a_name)
	{
		Core::QueueMainTask([a_name]() { MenuSkinManager::GetSingleton()->Load(a_name); });
	}

	void SetTweenSkin(const std::string& a_name)
	{
		Core::QueueMainTask([a_name]() { MenuSkinManager::GetSingleton()->LoadTween(a_name); });
	}

	// ------------------------------------------------------------------ keys
	void BeginKeyCapture(int a_id)
	{
		g_captureId = a_id;
		g_capturePolled = NowMs();
		g_holdUntil.store(g_capturePolled + 400, std::memory_order_release);
		for (int vk = 1; vk < 256; ++vk) g_captureHeld[static_cast<std::size_t>(vk)] = (::GetAsyncKeyState(vk) & 0x8000) != 0;
	}

	void CancelKeyCapture() { g_captureId = -1; }

	int CapturingKey()
	{
		// the page was left while it waited: nothing is chosen behind the player's back
		if (g_captureId >= 0 && NowMs() - g_capturePolled > 500) g_captureId = -1;
		return g_captureId;
	}

	bool PollKeyCapture(std::uint32_t& a_out)
	{
		if (CapturingKey() < 0) return false;
		g_capturePolled = NowMs();
		g_holdUntil.store(g_capturePolled + 400, std::memory_order_release);
		if (!GameHasFocus()) return false;
		for (int vk = 1; vk < 255; ++vk) {
			const bool down = (::GetAsyncKeyState(vk) & 0x8000) != 0;
			bool&      held = g_captureHeld[static_cast<std::size_t>(vk)];
			if (!down) {
				held = false;
				continue;
			}
			if (held) continue;
			if (vk == VK_ESCAPE) {  // leaves the key as it was
				g_captureId = -1;
				return false;
			}
			std::uint32_t v = DxCode(vk);
			if (!v) continue;
			if (::GetAsyncKeyState(VK_CONTROL) & 0x8000) v |= Utils::KeyCodes::kModCtrl;
			if (::GetAsyncKeyState(VK_SHIFT) & 0x8000) v |= Utils::KeyCodes::kModShift;
			if (::GetAsyncKeyState(VK_MENU) & 0x8000) v |= Utils::KeyCodes::kModAlt;
			g_captureId = -1;
			a_out = v;
			return true;
		}
		return false;
	}

	bool HotkeysHeld() noexcept { return NowMs() < g_holdUntil.load(std::memory_order_acquire); }

	// ------------------------------------------------------------------ the game's HUD and other mods'
	HudState GetHud()
	{
		const auto flags = HUD::HudLayoutEngine::GetSingleton()->GetVanillaFlags();
		HudState   s;
		if (const auto pub = HUD::HudLayoutEngine::GetSingleton()->GetPublished()) {
			const auto all = ScreenElements();
			for (std::size_t i = 0; i < s.elements.size() && i < all.size(); ++i) {
				s.elements[i] = { static_cast<int>(GetScreenState(pub->preset, all[i])), all[i].kind.has_value() };
			}
		}
		for (const auto& e : Game::VanillaHudSuppressor::GetSingleton()->ListExternal(flags)) {
			OtherHud o;
			o.key = e.key;
			o.label = e.label;
			o.working = e.working;
			o.hidden = std::ranges::find(flags.hiddenExternal, e.key) != flags.hiddenExternal.end();
			if (const auto it = std::ranges::find(flags.movedExternal, e.key, &HUD::ExternalTransform::key); it != flags.movedExternal.end()) {
				o.moved = true;
				o.x = it->x;
				o.y = it->y;
				o.scale = it->scale;
			}
			s.others.push_back(std::move(o));
		}
		return s;
	}

	// a change may add a widget, which reads its skin's file: on the main thread, as Studio's other work
	void SetElement(int a_which, int a_state)
	{
		if (a_which < 0 || a_which >= static_cast<int>(ScreenElements().size()) || a_state < 0 || a_state > 2) return;
		Core::QueueMainTask([a_which, a_state]() { SetScreenState(ScreenElements()[static_cast<std::size_t>(a_which)], static_cast<ScreenState>(a_state)); });
	}

	void SetAllElements(int a_state)
	{
		if (a_state < 0 || a_state > 2) return;
		Core::QueueMainTask([a_state]() { SetAllScreenStates(static_cast<ScreenState>(a_state)); });
	}

	void FindOtherHuds() { Game::VanillaHudSuppressor::GetSingleton()->RequestScan(); }

	void SetOtherHidden(const std::string& a_key, bool a_hide)
	{
		EditFlags([&](HUD::VanillaHudFlags& f) {
			std::erase(f.hiddenExternal, a_key);
			if (a_hide) f.hiddenExternal.push_back(a_key);
		});
	}

	void SetAllOthersHidden(bool a_hide)
	{
		auto* sup = Game::VanillaHudSuppressor::GetSingleton();
		EditFlags([&](HUD::VanillaHudFlags& f) { sup->HideAllExternal(f, a_hide); });
	}

	void SetOtherPlace(const std::string& a_key, float a_x, float a_y, float a_scale)
	{
		EditFlags([&](HUD::VanillaHudFlags& f) {
			const HUD::ExternalTransform t{ a_key, a_x, a_y, a_scale };
			const auto it = std::ranges::find(f.movedExternal, a_key, &HUD::ExternalTransform::key);
			if (it != f.movedExternal.end()) *it = t;
			else f.movedExternal.push_back(t);
		}, false);  // a slider being dragged: not an undo step per frame
	}

	void ResetOtherPlace(const std::string& a_key)
	{
		EditFlags([&](HUD::VanillaHudFlags& f) { std::erase_if(f.movedExternal, [&](const HUD::ExternalTransform& t) { return t.key == a_key; }); });
	}

	// ------------------------------------------------------------------ the Tab menu, sleep / wait
	TweenPlace GetTween()
	{
		const auto l = HUD::HudLayoutEngine::GetSingleton()->GetTweenLayout();
		return { l.style, l.scale, l.spread, l.offsetX, l.offsetY };
	}

	void SetTween(const TweenPlace& a_p)
	{
		HUD::HudLayoutEngine::GetSingleton()->WithPresetWrite([a_p](HUD::HudPreset& p) {
			p.tween.style = a_p.style;
			p.tween.scale = a_p.scale;
			p.tween.spread = a_p.spread;
			p.tween.offsetX = a_p.x;
			p.tween.offsetY = a_p.y;
		}, false);
	}

	SleepPlace GetSleep()
	{
		const auto l = HUD::HudLayoutEngine::GetSingleton()->GetSleepWaitLayout();
		return { l.style, l.scale, l.offsetX, l.offsetY, l.showDate, l.showQuick, l.showEnd, l.dayNight, l.allNumbers, l.timeFormat };
	}

	void SetSleep(const SleepPlace& a_p)
	{
		HUD::HudLayoutEngine::GetSingleton()->WithPresetWrite([a_p](HUD::HudPreset& p) {
			auto& l = p.sleepWait;
			l.style = a_p.style;
			l.scale = a_p.scale;
			l.offsetX = a_p.x;
			l.offsetY = a_p.y;
			l.showDate = a_p.showDate;
			l.showQuick = a_p.showQuick;
			l.showEnd = a_p.showEnd;
			l.dayNight = a_p.dayNight;
			l.allNumbers = a_p.allNumbers;
			l.timeFormat = a_p.timeFormat;
		}, false);
	}

	Perf GetPerf()
	{
		const auto s = Core::PerfMonitor::GetSingleton()->GetSnapshot();
		return { s.fps, s.frameTimeMs, s.endFrameUs, s.telemetryUs, s.worldHudUs, s.canvasHudUs, s.editorUs, s.dx11DrawUs, s.mainTaskUsPerSec };
	}

	// ------------------------------------------------------------------ actions
	void ResetPage(ResetWhat a_what)
	{
		SettingsPage p = SettingsPage::General;
		switch (a_what) {
		case ResetWhat::Keys: p = SettingsPage::Keys; break;
		case ResetWhat::Menus: p = SettingsPage::Menus; break;
		case ResetWhat::Inventory: p = SettingsPage::Inventory; break;
		default: break;
		}
		Core::QueueMainTask([p]() {
			SettingsCenter::GetSingleton()->ResetPage(p);
			if (p == SettingsPage::Menus) LootPanel::GetSingleton()->ApplyQuickLootMode();
		});
	}

	void ResetCellSizes()
	{
		Core::QueueMainTask([]() { InventoryWindow::GetSingleton()->ResetCellSizes(); });
	}

	void OpenStudio()
	{
		Core::QueueMainTask([]() {
			if (!OverlayRenderer::GetSingleton()->IsEditorOpen()) Core::SessionManager::GetSingleton()->OpenEditor();
		});
	}

	void OpenInventory()
	{
		Core::QueueMainTask([]() { InventoryMenu::RequestOpen(); });
	}

	void OpenSetupWizard()
	{
		Core::QueueMainTask([]() { SetupWizard::GetSingleton()->Open(false); });
	}

	void ReloadTextures()
	{
		Core::QueueMainTask([]() { HUD::TextureManager::GetSingleton()->ClearCache(); });
	}

	void OpenMyFiles() { UserFiles::OpenFolder(UserFiles::Root()); }

	void RenderBagIcons()
	{
		Core::QueueMainTask([]() { HUD::ItemCapture::GetSingleton()->QueueAllInventory(); });
	}

	void RecaptureIcons()
	{
		Core::QueueMainTask([]() { HUD::ItemCapture::GetSingleton()->ResetCache(true); });
	}

	void SaveNow()
	{
		Core::QueueMainTask([]() { Core::ConfigManager::GetSingleton()->Save(); });
	}
}
