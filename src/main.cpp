#include "PCH.h"

#include "API/EleriumApiServer.h"
#include "Core/Config.h"
#include "Core/SessionManager.h"
#include "Game/CombatTracker.h"
#include "Game/DataBindingProvider.h"
#include "Game/GameTelemetry.h"
#include "Game/ProfileAutoSwitcher.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/SkinManager.h"
#include "UI/HotkeyManager.h"
#include "UI/OverlayRenderer.h"
#include "Utils/FormUtils.h"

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

	void OnRevert(SKSE::SerializationInterface*)
	{
		Elerium::Core::SessionManager::GetSingleton()->OnPreLoadGame();
	}

	void MessageHandler(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) return;

		try {
			switch (a_msg->type) {
			case SKSE::MessagingInterface::kPostPostLoad:
				logger::info("[Lifecycle] kPostPostLoad - loading EleriumUI.ini, skins, presets & input hook...");
				Elerium::Core::ConfigManager::GetSingleton()->Load();
				Elerium::HUD::SkinManager::GetSingleton()->EnsureBuiltInSkinsExist();
				Elerium::HUD::HudLayoutEngine::GetSingleton()->LoadActivePresetFromConfig();
				Elerium::Game::ProfileAutoSwitcher::GetSingleton()->Load();
				Elerium::UI::HotkeyManager::GetSingleton()->Install();
				break;

			case SKSE::MessagingInterface::kDataLoaded:
				logger::info("[Lifecycle] kDataLoaded - indexing globals, hooking combat/menus & DX11 overlay...");
				Elerium::Game::DataBindingProvider::GetSingleton()->BuildGlobalCatalogOnMainThread();
				Elerium::Game::GameTelemetry::GetSingleton()->InstallMenuSink();
				Elerium::Game::CombatTracker::GetSingleton()->Install();
				Elerium::UI::OverlayRenderer::GetSingleton()->Install();
				Elerium::UI::HotkeyManager::GetSingleton()->InstallFallbackIfNeeded();
				if (auto* console = RE::ConsoleLog::GetSingleton(); console) {
					console->Print(std::format("[Elerium UI] v{} ready - Studio: {}",
						ELERIUM_VERSION_STRING,
						Elerium::UI::HotkeyManager::GetSingleton()->GetToggleEditorKeyName()).c_str());
				}
				break;

			case SKSE::MessagingInterface::kPreLoadGame:
				Elerium::Core::SessionManager::GetSingleton()->OnPreLoadGame();
				break;

			case SKSE::MessagingInterface::kPostLoadGame:
				Elerium::Core::SessionManager::GetSingleton()->OnPostLoadGame();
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
	InitializeLog();

	const auto runtimeVer = a_skse ? a_skse->RuntimeVersion() : REL::Version{};
	const auto skseVer = a_skse ? a_skse->SKSEVersion() : 0;

	logger::info("============================================================");
	logger::info("Elerium UI - Universal Native HUD & Visual Studio v{}", ELERIUM_VERSION_STRING);
	logger::info("Skyrim Runtime: {} | SKSE Version: 0x{:08X}", runtimeVer.string(), skseVer);
	logger::info("============================================================");

	SKSE::Init(a_skse);
	SKSE::AllocTrampoline(256);

	if (const auto* ser = SKSE::GetSerializationInterface(); ser) {
		ser->SetUniqueID('ELUI');
		ser->SetRevertCallback(OnRevert);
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
