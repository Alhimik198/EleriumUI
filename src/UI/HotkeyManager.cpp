#include "UI/HotkeyManager.h"
#include "Game/Loadouts.h"
#include "Game/QuickSlots.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "UI/LootPanel.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Core/PatchGuard.h"
#include "Core/SessionManager.h"
#include "HUD/HudLayoutEngine.h"
#include "UI/OverlayRenderer.h"
#include "UI/SmfBridge.h"
#include "Utils/KeyCodes.h"

static_assert(Elerium::Core::PluginConfig::kLoadoutKeyCount == 19, "keyLoadout_ in HotkeyManager.h has one slot per profile key");

namespace Elerium::UI
{
	namespace
	{
		class FallbackInputSink final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_events) return RE::BSEventNotifyControl::kContinue;
				auto* self = HotkeyManager::GetSingleton();
				auto* overlay = OverlayRenderer::GetSingleton();
				for (auto* cur = *a_events; cur; cur = cur->next) {
					auto* btn = cur->AsButtonEvent();
					if (!btn || !btn->IsDown()) continue;
					if (!self->HandleButtonEvent(btn) && overlay->IsEditorOpen() &&
					    btn->GetDevice() == RE::INPUT_DEVICE::kMouse) {
						if (btn->GetIDCode() == RE::BSWin32MouseDevice::Key::kWheelUp) overlay->AddMouseWheel(1.0f);
						else if (btn->GetIDCode() == RE::BSWin32MouseDevice::Key::kWheelDown) overlay->AddMouseWheel(-1.0f);
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	HotkeyManager* HotkeyManager::GetSingleton()
	{
		static HotkeyManager instance;
		return &instance;
	}

	void HotkeyManager::ReloadKeysFromConfig()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		keyToggleEditor_.store(cfg.toggleEditorKey, std::memory_order_relaxed);
		keyToggleHud_.store(cfg.toggleHudKey, std::memory_order_relaxed);
		keyToggleInventory_.store(cfg.toggleInventoryKey, std::memory_order_relaxed);
		keyVanillaMenus_.store(cfg.vanillaMenusKey, std::memory_order_relaxed);
		for (int i = 0; i < Core::PluginConfig::kLoadoutKeyCount; ++i) keyLoadout_[static_cast<std::size_t>(i)].store(cfg.LoadoutKey(i), std::memory_order_relaxed);
		for (int i = 0; i < Core::PluginConfig::kQuickSlots; ++i) keyQuick_[static_cast<std::size_t>(i)].store(cfg.quickKeys[static_cast<std::size_t>(i)], std::memory_order_relaxed);
	}

	std::string HotkeyManager::GetToggleEditorKeyName() const
	{
		return Utils::KeyCodes::ScanCodeToName(static_cast<int>(GetToggleEditorKeyCode()));
	}

	void HotkeyManager::SetCaptureCallback(std::function<void(int)> a_cb)
	{
		std::scoped_lock lk(captureMutex_);
		captureCallback_ = std::move(a_cb);
		captureActive_.store(static_cast<bool>(captureCallback_), std::memory_order_release);
		OverlayRenderer::GetSingleton()->SetKeyCaptureActive(captureActive_.load(std::memory_order_acquire));
	}

	void HotkeyManager::ClearCaptureCallback()
	{
		std::scoped_lock lk(captureMutex_);
		captureCallback_ = nullptr;
		captureActive_.store(false, std::memory_order_release);
		OverlayRenderer::GetSingleton()->SetKeyCaptureActive(false);
	}

	bool HotkeyManager::IsCaptureActive() const
	{
		return captureActive_.load(std::memory_order_acquire);
	}

	void HotkeyManager::Install()
	{
		if (installed_) return;
		ReloadKeysFromConfig();

		try {
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(67315, 68617) };
			const auto site = target.address() + REL::Relocate(0x7B, 0x7B);
			if (!Core::IsRelCallSite(site)) {
				logger::warn("[HotkeyManager] ProcessInputQueue patch site mismatch; using fallback sink.");
				return;
			}
			ProcessInputQueueHook::orig = SKSE::GetTrampoline().write_call<5>(site, ProcessInputQueueHook::thunk);
			installed_ = true;
		} catch (const std::exception& e) {
			logger::warn("[HotkeyManager] Hook failed ({}); using fallback sink.", e.what());
			return;
		}

		logger::info("[HotkeyManager] Hooked ProcessInputQueue (Editor={}).", GetToggleEditorKeyName());
	}

	void HotkeyManager::InstallFallbackIfNeeded()
	{
		if (installed_ || fallbackSink_) return;
		if (auto* idm = RE::BSInputDeviceManager::GetSingleton(); idm) {
			static FallbackInputSink s_sink;
			idm->AddEventSink(&s_sink);
			fallbackSink_ = true;
			logger::info("[HotkeyManager] Fallback input event sink active (Editor={}).", GetToggleEditorKeyName());
		}
	}

	bool HotkeyManager::HandleButtonEvent(const RE::ButtonEvent* a_btn)
	{
		if (!a_btn || !a_btn->IsDown()) return false;
		if (Smf::HotkeysHeld()) return false;  // a key is being chosen in SKSE Menu Framework
		if (OverlayRenderer::GetSingleton()->IsSetupOpen()) return false;  // the setup wizard: no hotkeys (ImGui gets the keys)

		if (captureActive_.load(std::memory_order_acquire)) {
			const int dx = Utils::KeyCodes::InputEventToDXScanCode(a_btn);
			if (dx > 0) {
				std::function<void(int)> cb;
				{
					std::scoped_lock lk(captureMutex_);
					cb = captureCallback_;
				}
				if (cb) {
					Core::QueueMainTask([cb, dx]() { cb(dx); });
					return true;
				}
			}
			return false;
		}

		const auto dev = a_btn->GetDevice();
		const auto code = a_btn->GetIDCode();
		const bool editorOpen = OverlayRenderer::GetSingleton()->IsEditorOpen();
		const int  dx = Utils::KeyCodes::InputEventToDXScanCode(a_btn);

		// Elerium inventory: toggle key opens/closes; Esc / Tab / I close it while open.
		// a window over ours (a script's box, a mod's list...) gets the keys: ours is hidden under it
		const bool inventoryOpen = OverlayRenderer::GetSingleton()->IsInventoryOpen() && !OverlayRenderer::GameMessageBoxUp();
		const bool typing = inventoryOpen && InventoryWindow::GetSingleton()->WantsTextInput();
		const bool inPopup = inventoryOpen && InventoryWindow::GetSingleton()->BlocksClose();
		const std::uint32_t invKey = GetToggleInventoryKeyCode();
		// keys are matched by their DX code (keyboard = scan code, mouse 256+, gamepad 266+): a key
		// captured as a mouse or pad button now works too (the raw keyboard code missed those)
		const std::uint32_t ux = dx > 0 ? static_cast<std::uint32_t>(dx) : 0u;
		if (const auto vk = keyVanillaMenus_.load(std::memory_order_relaxed); !editorOpen && ux && vk > 0 && Utils::KeyCodes::ComboMatches(vk, ux) && !typing) {
			Core::QueueMainTask([]() { InventoryMenu::ToggleVanillaMenus(); });
			return true;
		}
		if (!editorOpen && ux && invKey > 0 && Utils::KeyCodes::ComboMatches(invKey, ux) && !typing && !OverlayRenderer::GameMessageBoxUp()) {
			Core::QueueMainTask([]() { InventoryMenu::Toggle(); });
			return true;
		}
		if (!editorOpen && dev == RE::INPUT_DEVICE::kKeyboard) {
			// a dialog or the search box takes Esc / Tab first (ImGui handles them); the next one closes
			if (inventoryOpen && !inPopup && code == 0x01 /*Esc*/ && InventoryWindow::GetSingleton()->HasGroupSelection()) {
				InventoryWindow::GetSingleton()->RequestClearSelection();
				return true;
			}
			// Alt+Tab leaves the game's window: it does not close ours
			const bool alt = (::GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
			if (inventoryOpen && !inPopup && (code == 0x01 /*Esc*/ || (code == 0x0F /*Tab*/ && !alt) || code == 0x17 /*I*/)) {
				Core::QueueMainTask([]() { InventoryMenu::RequestClose(); });
				return true;
			}
		}
		// a gamepad has no Esc: B, Back and Start close ours (every pad button is swallowed while it is up)
		if (!editorOpen && inventoryOpen && !inPopup && dev == RE::INPUT_DEVICE::kGamepad &&
		    (code == RE::BSWin32GamepadDevice::Key::kB || code == RE::BSWin32GamepadDevice::Key::kBack || code == RE::BSWin32GamepadDevice::Key::kStart)) {
			Core::QueueMainTask([]() { InventoryMenu::RequestClose(); });
			return true;
		}

		// the favourites key with nothing marked: the game opens no menu then, so there is nothing to replace
		if (const auto* ue = RE::UserEvents::GetSingleton(); ue && !editorOpen && !inventoryOpen && a_btn->QUserEvent() == ue->favorites) {
			InventoryMenu::OpenEmptyFavoritesSoon();
		}

		// outfit / weapon profiles: in play and in the inventory, not while typing or in Studio
		if (!editorOpen && !typing && ux) {
			for (int i = 0; i < Core::PluginConfig::kLoadoutKeyCount; ++i) {
				const auto k = keyLoadout_[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
				if (k == 0 || !Utils::KeyCodes::ComboMatches(k, ux)) continue;
				if (i < 4) {
					const auto row = i < 2 ? Game::LoadoutRow::Outfit : Game::LoadoutRow::Weapons;
					Game::Loadouts::GetSingleton()->RequestCycle(row, (i % 2) == 0 ? 1 : -1);
				} else {
					const auto row = i < 9 ? Game::LoadoutRow::Outfit : Game::LoadoutRow::Weapons;
					Game::Loadouts::GetSingleton()->RequestSelect(row, i < 9 ? i - 4 : i - 9);  // weapons 9..18 -> 0..9
				}
				return true;
			}
		}

		// quick slots: in play only (in the inventory the bar is right there to click)
		if (!editorOpen && !inventoryOpen && ux) {
			for (int i = 0; i < Core::PluginConfig::kQuickSlots; ++i) {
				const auto k = keyQuick_[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
				if (k == 0 || !Utils::KeyCodes::ComboMatches(k, ux)) continue;
				Game::QuickSlots::GetSingleton()->RequestUse(i);
				return true;
			}
		}

		const std::uint32_t hudKey = GetToggleHudKeyCode();
		if (hudKey > 0 && dx > 0 && Utils::KeyCodes::ComboMatches(hudKey, static_cast<std::uint32_t>(dx))) {
			Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->ToggleHudMaster(); });
			return true;
		}

		{
			// the editor key (any device); with Shift the HUD on / off (a combo that itself has Shift: only the editor)
			const bool          shift = (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
			const std::uint32_t edKey = GetToggleEditorKeyCode();
			const bool          edHit = ux && ((edKey & Utils::KeyCodes::kModShift) ? Utils::KeyCodes::ComboMatches(edKey, ux)
			                                                                       : Utils::KeyCodes::ComboMatches(edKey | (shift ? Utils::KeyCodes::kModShift : 0), ux));
			if (edHit && !inventoryOpen && !(edKey & Utils::KeyCodes::kModShift) && shift) {
				Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->ToggleHudMaster(); });
				return true;
			}
			if (edHit && !inventoryOpen) {
				Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->ToggleEditor(); });
				return true;
			}
		}

		if (dev == RE::INPUT_DEVICE::kKeyboard) {
			const bool ctrl = (::GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;

			if (editorOpen) {
				if (code == 0x01 /*Esc*/) {
					Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->CloseEditor(); });
					return true;
				}
				if (ctrl && code == 0x2C /*Z*/ && !OverlayRenderer::GetSingleton()->WantsTextInput()) {
					HUD::HudLayoutEngine::GetSingleton()->Undo();
					return true;
				}
				if (ctrl && code == 0x15 /*Y*/ && !OverlayRenderer::GetSingleton()->WantsTextInput()) {
					HUD::HudLayoutEngine::GetSingleton()->Redo();
					return true;
				}
			}
		}

		return false;
	}

	void HotkeyManager::ProcessInputQueueHook::thunk(
		RE::BSTEventSource<RE::InputEvent*>* a_dispatcher,
		RE::InputEvent* const*               a_events)
	{
		if (!a_events || !*a_events) {
			orig(a_dispatcher, a_events);
			return;
		}

		auto* self = GetSingleton();
		auto* overlay = OverlayRenderer::GetSingleton();
		const bool editorOpen = overlay->IsInteractive();  // editor or Elerium inventory own the input

		auto* ui = RE::UI::GetSingleton();
		const bool inMenu = ui && (ui->IsApplicationMenuOpen() ||
		                           ui->IsItemMenuOpen() ||
		                           ui->IsModalMenuOpen() ||
		                           ui->GameIsPaused() ||
		                           ui->IsMenuOpen(RE::Console::MENU_NAME) ||
		                           // a conversation (Smart Talk answers on number keys) and the favourites
		                           // (1..8 bind there) do not pause the game: their keys are theirs
		                           ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) ||
		                           ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME) ||
		                           ui->IsMenuOpen(RE::MainMenu::MENU_NAME) ||
		                           ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME));

		if (inMenu && !editorOpen) {
			// the "vanilla menus" key works inside the vanilla menus too (that is where it is wanted);
			// the key itself still goes to the menu
			if (const auto vk = self->keyVanillaMenus_.load(std::memory_order_relaxed); vk > 0 && !overlay->IsSetupOpen() && !Smf::HotkeysHeld()) {
				for (auto* cur = *a_events; cur; cur = cur->next) {
					auto* btn = cur->AsButtonEvent();
					if (!btn || !btn->IsDown()) continue;
					const int dx = Utils::KeyCodes::InputEventToDXScanCode(btn);
					if (dx > 0 && Utils::KeyCodes::ComboMatches(vk, static_cast<std::uint32_t>(dx))) {
						Core::QueueMainTask([]() { InventoryMenu::ToggleVanillaMenus(); });
						break;
					}
				}
			}
			orig(a_dispatcher, a_events);
			return;
		}

		RE::InputEvent* first = *a_events;
		RE::InputEvent* last = *a_events;
		std::size_t     keptCount = 0;

		for (auto* cur = *a_events; cur != nullptr; cur = cur->next) {
			bool suppress = false;

			if (auto* btn = cur->AsButtonEvent(); btn && btn->IsDown()) {
				suppress = self->HandleButtonEvent(btn);
				if (!suppress && editorOpen && btn->GetDevice() == RE::INPUT_DEVICE::kMouse) {
					if (btn->GetIDCode() == RE::BSWin32MouseDevice::Key::kWheelUp) {
						overlay->AddMouseWheel(1.0f);
					} else if (btn->GetIDCode() == RE::BSWin32MouseDevice::Key::kWheelDown) {
						overlay->AddMouseWheel(-1.0f);
					}
				}
			}

			if (!suppress && !editorOpen) {
				if (auto* btn = cur->AsButtonEvent(); btn && LootPanel::GetSingleton()->ConsumeInput(btn)) suppress = true;
			}

			if (editorOpen) {
				suppress = true;
			}

			if (suppress) {
				if (cur != last) {
					last->next = cur->next;
				} else {
					last = cur->next;
					first = cur->next;
				}
			} else {
				last = cur;
				++keptCount;
			}
		}

		if (keptCount == 0) {
			constexpr RE::InputEvent* const empty[] = { nullptr };
			orig(a_dispatcher, empty);
		} else {
			RE::InputEvent* const out[] = { first };
			orig(a_dispatcher, out);
		}
	}
}
