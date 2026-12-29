#include "Core/SessionManager.h"
#include "Game/TrueHudBridge.h"
#include "Game/InventoryModel.h"
#include "Game/PlayerPreview.h"
#include "HUD/ItemCapture.h"
#include "HUD/IconPrewarm.h"
#include "UI/InventoryMenu.h"
#include "Core/Config.h"
#include "Game/CombatTracker.h"
#include "Game/CompassTracker.h"
#include "Game/GameEvents.h"
#include "Game/ConditionEvaluator.h"
#include "Game/DataBindingProvider.h"
#include "Game/ProfileAutoSwitcher.h"
#include "Game/VanillaHudSuppressor.h"
#include "HUD/HudLayoutEngine.h"
#include "UI/EditorWindow.h"
#include "UI/HotkeyManager.h"
#include "UI/OverlayRenderer.h"

#include <RE/S/SendHUDMessage.h>

namespace Elerium::Core
{
	SessionManager* SessionManager::GetSingleton()
	{
		static SessionManager instance;
		return &instance;
	}

	void SessionManager::OpenEditor()
	{
		const auto cfg = ConfigManager::GetSingleton()->Get();
		SetGamePaused(cfg.pauseInEditor);
		UI::OverlayRenderer::GetSingleton()->SetEditorOpen(true);
		UI::OverlayRenderer::GetSingleton()->LockGameControls(true);
		logger::info("[SessionManager] Elerium Studio opened (pause={}).", cfg.pauseInEditor);
	}

	void SessionManager::CloseEditor()
	{
		UI::EditorWindow::GetSingleton()->CancelKeyCaptures();
		UI::HotkeyManager::GetSingleton()->ClearCaptureCallback();
		UI::OverlayRenderer::GetSingleton()->SetKeyCaptureActive(false);

		SetGamePaused(false);
		UI::OverlayRenderer::GetSingleton()->LockGameControls(false);
		UI::OverlayRenderer::GetSingleton()->SetEditorOpen(false);
		logger::info("[SessionManager] Elerium Studio closed.");
	}

	void SessionManager::ToggleEditor()
	{
		if (UI::OverlayRenderer::GetSingleton()->IsEditorOpen()) {
			CloseEditor();
		} else {
			OpenEditor();
		}
	}

	void SessionManager::ToggleHudMaster()
	{
		bool nextState = true;
		ConfigManager::GetSingleton()->Update([&nextState](PluginConfig& c) {
			c.hudEnabled = !c.hudEnabled;
			nextState = c.hudEnabled;
		});
		ConfigManager::GetSingleton()->FlushIfDirty();
		const std::string msg = nextState ? "[Elerium UI] HUD Enabled" : "[Elerium UI] HUD Disabled";
		RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
	}

	void SessionManager::SetGamePaused(bool a_paused)
	{
		std::scoped_lock lk(mutex_);
		auto* main = RE::Main::GetSingleton();
		if (!main) {
			pausedByUs_ = false;
			pausedAtomic_.store(false, std::memory_order_release);
			return;
		}
		if (a_paused && !pausedByUs_) {
			prevFreezeTime_ = main->freezeTime;
			main->freezeTime = true;
			pausedByUs_ = true;
			pausedAtomic_.store(true, std::memory_order_release);
		} else if (!a_paused && pausedByUs_) {
			main->freezeTime = prevFreezeTime_;
			pausedByUs_ = false;
			pausedAtomic_.store(false, std::memory_order_release);
		}
	}

	void SessionManager::OnPreLoadGame()
	{
		if (UI::OverlayRenderer::GetSingleton()->IsEditorOpen()) {
			CloseEditor();
		} else {
			SetGamePaused(false);
		}
		UI::OverlayRenderer::GetSingleton()->ResetGameControlsOnLoad();
		Game::VanillaHudSuppressor::GetSingleton()->RequestReset();
		Game::CombatTracker::GetSingleton()->ResetOnLoad();
		Game::GameEvents::GetSingleton()->Clear();
		Game::CompassTracker::GetSingleton()->ResetOnLoad();
		Game::DataBindingProvider::GetSingleton()->InvalidateRuntimeCaches();
		Game::ConditionEvaluator::GetSingleton()->InvalidateCaches();
		Game::ProfileAutoSwitcher::GetSingleton()->OnPreLoadGame();
		Game::PlayerPreview::GetSingleton()->End();  // now, not when the menu's hide arrives on the new save
		Game::TrueHudBridge::GetSingleton()->ResetOnLoad();
		UI::InventoryMenu::RequestClose();
		UI::InventoryMenu::ResetSession();
		Game::InventoryModel::GetSingleton()->ResetSession();
		HUD::ItemCapture::GetSingleton()->OnRevert();
		HUD::IconPrewarm::OnRevert();
	}

	void SessionManager::OnPostLoadGame()
	{
		Game::VanillaHudSuppressor::GetSingleton()->RequestReset();
		Game::CompassTracker::GetSingleton()->ResetOnLoad();
		Game::DataBindingProvider::GetSingleton()->InvalidateRuntimeCaches();
		Game::ConditionEvaluator::GetSingleton()->InvalidateCaches();
		Game::ProfileAutoSwitcher::GetSingleton()->OnCharacterLoaded();
	}

	void SessionManager::OnNewGame()
	{
		if (UI::OverlayRenderer::GetSingleton()->IsEditorOpen()) {
			CloseEditor();
		} else {
			SetGamePaused(false);
		}
		Game::TrueHudBridge::GetSingleton()->ResetOnLoad();
		Game::PlayerPreview::GetSingleton()->End();
		UI::InventoryMenu::RequestClose();
		UI::InventoryMenu::ResetSession();
		Game::InventoryModel::GetSingleton()->ResetSession();
		HUD::ItemCapture::GetSingleton()->OnRevert();
		HUD::IconPrewarm::OnRevert();
		Game::VanillaHudSuppressor::GetSingleton()->RequestReset();
		Game::CombatTracker::GetSingleton()->ResetOnLoad();
		Game::GameEvents::GetSingleton()->Clear();
		Game::CompassTracker::GetSingleton()->ResetOnLoad();
		Game::DataBindingProvider::GetSingleton()->InvalidateRuntimeCaches();
		Game::ConditionEvaluator::GetSingleton()->InvalidateCaches();
		Game::ProfileAutoSwitcher::GetSingleton()->OnCharacterLoaded();
	}

	void SessionManager::SetStatusToast(std::string a_msg)
	{
		std::scoped_lock lk(mutex_);
		statusToast_ = std::move(a_msg);
		toastExpiresAt_ = std::chrono::steady_clock::now() + std::chrono::seconds(4);
	}

	std::string SessionManager::GetStatusToast() const
	{
		std::scoped_lock lk(mutex_);
		if (statusToast_.empty()) return {};
		if (std::chrono::steady_clock::now() > toastExpiresAt_) return {};
		return statusToast_;
	}
}
