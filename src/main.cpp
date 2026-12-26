#include "PCH.h"
#include "Utils/ThreadLog.h"
#include "Game/TrueHudBridge.h"

#include "API/EleriumApiServer.h"
#include "API/SpfBridge.h"
#include "UI/LootPanel.h"
#include "Core/Config.h"
#include "Core/SessionManager.h"
#include "UI/SmfBridge.h"
#include "Game/CraftConfirm.h"
#include "Game/GameEvents.h"
#include "UI/Bundles.h"
#include "UI/Diagnostics.h"
#include "Game/CombatTracker.h"
#include "Game/PlayerPreview.h"
#include "Game/DataBindingProvider.h"
#include "Game/GameTelemetry.h"
#include "Game/VanillaHudSuppressor.h"
#include "Game/ProfileAutoSwitcher.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/SkinManager.h"
#include "HUD/ItemCapture.h"
#include "Game/InventoryModel.h"
#include "Game/Loadouts.h"
#include "Game/QuickSlots.h"
#include "UI/HotkeyManager.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "UI/OverlayRenderer.h"
#include "UI/TutorialHints.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"

namespace
{
	void InitializeLog()
	{
		try {
			auto path = logger::log_directory();
			if (!path) return;

			*path /= "EleriumUI.log"sv;
			auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(
				Elerium::FormUtils::PathToUtf8(*path), true);
			auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));

			log->set_level(spdlog::level::info);
			log->flush_on(spdlog::level::info);

			spdlog::set_default_logger(std::move(log));
			spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] [%t] %v"s);
		} catch (...) {
		}
	}

	// The character view changes the player for the menu (facing, head tracking, face, some controls
	// off). Should a save or a load ever come while it is on, put all of it back first, so none of it
	// can end up in a save.
	void RestorePreviewForSave(const char* a_when)
	{
		auto* preview = Elerium::Game::PlayerPreview::GetSingleton();
		if (!preview->IsActive()) return;
		logger::warn("[Lifecycle] {} while the character view was on: player state restored first.", a_when);
		preview->End();
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		RestorePreviewForSave("load");
		Elerium::Core::SessionManager::GetSingleton()->OnPreLoadGame();
		Elerium::Game::Loadouts::GetSingleton()->Revert();
		Elerium::Game::QuickSlots::GetSingleton()->Revert();
		Elerium::UI::InventoryWindow::GetSingleton()->RevertOrder();
	}

	void OnSave(SKSE::SerializationInterface* a_intfc)
	{
		// (the character view is ended on kSaveGame, before the game writes - not from in here)
		Elerium::Game::Loadouts::GetSingleton()->Save(a_intfc);
		Elerium::Game::QuickSlots::GetSingleton()->Save(a_intfc);
		Elerium::UI::InventoryWindow::GetSingleton()->SaveOrder(a_intfc);
	}

	void OnLoad(SKSE::SerializationInterface* a_intfc)
	{
		std::uint32_t type = 0, version = 0, length = 0;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
			if (type == Elerium::Game::Loadouts::kRecord) Elerium::Game::Loadouts::GetSingleton()->Load(a_intfc, version);
			else if (type == Elerium::Game::QuickSlots::kRecord) Elerium::Game::QuickSlots::GetSingleton()->Load(a_intfc, version);
			else if (type == Elerium::UI::InventoryWindow::kOrderRecord) Elerium::UI::InventoryWindow::GetSingleton()->LoadOrder(a_intfc, version);
		}
		Elerium::Game::InventoryModel::GetSingleton()->MarkDirty();
	}

	void MessageHandler(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) return;

		try {
			switch (a_msg->type) {
			case SKSE::MessagingInterface::kPostLoad:
				// other plugins are loaded now: listen in on what mods tell TrueHUD (if it is there)
				Elerium::Core::ConfigManager::GetSingleton()->Load();
				Elerium::Game::TrueHudBridge::GetSingleton()->Install();
				break;

			case SKSE::MessagingInterface::kPostPostLoad:
				logger::info("[Lifecycle] kPostPostLoad - loading EleriumUI.ini, skins, presets & input hook...");
				Elerium::Core::ConfigManager::GetSingleton()->Load();
				Elerium::UserFiles::Adopt();  // before anything of the player's is read
				Elerium::HUD::SkinManager::GetSingleton()->EnsureBuiltInSkinsExist();
				Elerium::HUD::HudLayoutEngine::GetSingleton()->LoadActivePresetFromConfig();
				Elerium::Game::ProfileAutoSwitcher::GetSingleton()->Load();
				Elerium::UI::HotkeyManager::GetSingleton()->Install();
				// the frame hook goes in now, on the main thread, before the engine draws anything: at
				// kDataLoaded the loading-screen thread is already running the call it patches
				Elerium::UI::OverlayRenderer::GetSingleton()->Install();
				break;

			case SKSE::MessagingInterface::kDataLoaded:
				logger::info("[Lifecycle] kDataLoaded - indexing globals, hooking combat/menus & DX11 overlay...");
				Elerium::Game::DataBindingProvider::GetSingleton()->BuildGlobalCatalogOnMainThread();
				Elerium::Game::GameTelemetry::GetSingleton()->InstallMenuSink();
				Elerium::Game::VanillaHudSuppressor::GetSingleton()->InstallMenuSink();
				Elerium::Game::VanillaHudSuppressor::GetSingleton()->InstallMessageHook();
				Elerium::Game::GameEvents::GetSingleton()->Install();
				Elerium::Game::CraftConfirm::Install();
				Elerium::Game::CombatTracker::GetSingleton()->Install();
				Elerium::Game::PlayerPreview::InstallHooks();
				Elerium::UI::OverlayRenderer::GetSingleton()->SetGameReady();  // the hook only passes frames on until now
				Elerium::UI::InventoryMenu::Register();
				Elerium::UI::TutorialHints::Install();
				Elerium::Game::InventoryModel::GetSingleton()->Install();
				Elerium::UI::LootPanel::GetSingleton()->Install();
				Elerium::HUD::ItemCapture::Startup();  // the icon pack is read in the background from now on
				{
					// icons are captured before the inventory is first opened too (loot panel, trade, HUD):
					// they must be evened out from the start, or a dark copy lands in the disk cache
					const auto cfg = Elerium::Core::ConfigManager::GetSingleton()->Get();
					Elerium::HUD::ItemCapture::GetSingleton()->SetBrightness(cfg.inventoryIconNormalize ? cfg.inventoryIconBrightness : 0.0f);
					Elerium::HUD::ItemCapture::GetSingleton()->SetIconSize(cfg.inventoryIconSize);
					Elerium::HUD::ItemCapture::GetSingleton()->SetNativeRenderer(cfg.inventoryIconNative);
				}
				Elerium::UI::HotkeyManager::GetSingleton()->InstallFallbackIfNeeded();
				Elerium::UI::BundleManager::GetSingleton()->Preload();
				Elerium::API::SpfBridge::Request();
				if (Elerium::UI::Smf::Register()) logger::info("[SMF] SKSE Menu Framework found: the Elerium UI page is added.");
				if (auto* console = RE::ConsoleLog::GetSingleton(); console) {
					console->Print(std::format("[Elerium UI] v{} ready - Studio: {}",
						ELERIUM_VERSION_STRING,
						Elerium::UI::HotkeyManager::GetSingleton()->GetToggleEditorKeyName()).c_str());
				}
				break;

			case SKSE::MessagingInterface::kSaveGame:
				// sent before the save is written: the character view puts the player back first
				RestorePreviewForSave("save");
				break;

			case SKSE::MessagingInterface::kPreLoadGame:
				Elerium::Core::SessionManager::GetSingleton()->OnPreLoadGame();
				break;

			case SKSE::MessagingInterface::kPostLoadGame:
				// data: did the load succeed. A failed one leaves the game where it was; the caches were
				// dropped in kPreLoadGame all the same, so they are picked up again either way.
				if (!a_msg->data) logger::warn("[Lifecycle] kPostLoadGame: this load did not go through (or the game asks about it first); the current game goes on.");
				Elerium::Core::SessionManager::GetSingleton()->OnPostLoadGame();
				Elerium::UI::InventoryWindow::GetSingleton()->OrderAfterLoad();
				break;

			case SKSE::MessagingInterface::kNewGame:
				Elerium::Core::SessionManager::GetSingleton()->OnNewGame();
				break;

			default:
				break;
			}
		} catch (const std::exception& e) {
			logger::error("[Lifecycle] MessageHandler exception: {}", e.what());
		} catch (...) {
			logger::error("[Lifecycle] MessageHandler unknown exception.");
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	// Our own log, opened after SKSE::Init: CommonLib's own log (log = true) would open
	// EleriumUI.log again and wipe what was written before it.
	SKSE::Init(a_skse, { .log = false });
	InitializeLog();
	Elerium::Utils::MainThreadId().store(::GetCurrentThreadId());

	const auto runtimeVer = a_skse ? a_skse->RuntimeVersion() : REL::Version{};
	const auto skseVer = a_skse ? a_skse->SKSEVersion() : 0;
	const char* edition = REL::Module::IsVR() ? "VR" : (REL::Module::IsAE() ? "AE" : "SE");

	logger::info("============================================================");
	logger::info("Elerium UI - Universal Native HUD & Visual Studio v{}", ELERIUM_VERSION_STRING);
	logger::info("Skyrim Runtime: {} ({}) | SKSE Version: 0x{:08X}", runtimeVer.string(), edition, skseVer);
	logger::info("============================================================");

	Elerium::UI::Diagnostics::GetSingleton()->SetVersions(std::format("Skyrim {} ({}), SKSE {}.{}.{}", runtimeVer.string("."), edition,
		(skseVer >> 24) & 0xFF, (skseVer >> 16) & 0xFF, (skseVer >> 4) & 0xFFF));

	SKSE::AllocTrampoline(256);

	if (const auto* ser = SKSE::GetSerializationInterface(); ser) {
		ser->SetUniqueID('ELUI');
		ser->SetRevertCallback(OnRevert);
		ser->SetSaveCallback(OnSave);
		ser->SetLoadCallback(OnLoad);
	}

	const auto* messaging = SKSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(MessageHandler)) {
		logger::error("[Lifecycle] Failed to register SKSE messaging listener.");
		return false;
	}
	if (!messaging->RegisterListener(nullptr, Elerium::API::EleriumApiServer::HandlePluginMessage)) {
		logger::warn("[Lifecycle] Wildcard SKSE plugin API listener unsupported on this SKSE build; direct DLL API still active.");
	}

	return true;
}
