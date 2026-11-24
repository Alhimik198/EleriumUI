#include "UI/HotkeyManager.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Core/PatchGuard.h"
#include "Core/SessionManager.h"
#include "HUD/HudLayoutEngine.h"
#include "UI/OverlayRenderer.h"
#include "Utils/KeyCodes.h"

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

		const std::uint32_t hudKey = GetToggleHudKeyCode();
		if (hudKey > 0 && dx == static_cast<int>(hudKey)) {
			Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->ToggleHudMaster(); });
			return true;
		}

		if (dev == RE::INPUT_DEVICE::kKeyboard) {
			const bool shift = (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
			const bool ctrl = (::GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;

			if (code == GetToggleEditorKeyCode()) {
				if (shift) {
					Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->ToggleHudMaster(); });
				} else {
					Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->ToggleEditor(); });
				}
				return true;
			}

			if (editorOpen) {
				if (code == 0x01 /*Esc*/) {
					Core::QueueMainTask([]() { Core::SessionManager::GetSingleton()->CloseEditor(); });
					return true;
				}
				if (ctrl && code == 0x2C /*Z*/) {
					HUD::HudLayoutEngine::GetSingleton()->Undo();
					return true;
				}
				if (ctrl && code == 0x15 /*Y*/) {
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
		const bool editorOpen = overlay->IsEditorOpen();

		auto* ui = RE::UI::GetSingleton();
		const bool inMenu = ui && (ui->IsApplicationMenuOpen() ||
		                           ui->IsItemMenuOpen() ||
		                           ui->IsModalMenuOpen() ||
		                           ui->GameIsPaused() ||
		                           ui->IsMenuOpen(RE::Console::MENU_NAME) ||
		                           ui->IsMenuOpen(RE::MainMenu::MENU_NAME) ||
		                           ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME));

		if (inMenu && !editorOpen) {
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
