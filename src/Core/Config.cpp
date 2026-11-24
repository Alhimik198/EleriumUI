#include "Core/Config.h"
#include "Utils/FormUtils.h"
#include "Utils/KeyCodes.h"

namespace Elerium::Core
{
	namespace
	{
		bool ParseBool(std::string_view a_val, bool a_fallback)
		{
			const auto low = FormUtils::ToLower(FormUtils::Trim(a_val));
			if (low == "1" || low == "true" || low == "yes" || low == "on") return true;
			if (low == "0" || low == "false" || low == "no" || low == "off") return false;
			return a_fallback;
		}

		std::string_view StripInlineComment(std::string_view a_sv)
		{
			const auto semi = a_sv.find(';');
			const auto hash = a_sv.find('#');
			const auto cut = std::min(semi, hash);
			return cut != std::string_view::npos ? a_sv.substr(0, cut) : a_sv;
		}

		void TryParseFloatClamped(std::string_view a_val, float& a_out, float a_min, float a_max)
		{
			try {
				const float f = std::stof(std::string(a_val));
				if (std::isfinite(f)) {
					a_out = std::clamp(f, a_min, a_max);
				}
			} catch (...) {
			}
		}
	}

	ConfigManager* ConfigManager::GetSingleton()
	{
		static ConfigManager instance;
		return &instance;
	}

	std::filesystem::path ConfigManager::GetIniPath()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI.ini";
	}

	void ConfigManager::Load()
	{
		const auto path = GetIniPath();
		std::error_code ec;
		if (!std::filesystem::exists(path, ec)) {
			logger::info("[Config] {} not found; creating default EleriumUI.ini.", FormUtils::PathToUtf8(path));
			Save();
			return;
		}

		std::ifstream ifs(path);
		if (!ifs.is_open()) {
			logger::warn("[Config] Could not open {}; using defaults.", FormUtils::PathToUtf8(path));
			return;
		}

		PluginConfig loaded{};
		std::string  section;
		std::string  line;

		while (std::getline(ifs, line)) {
			const auto trimmed = FormUtils::Trim(StripInlineComment(line));
			if (trimmed.empty()) continue;

			if (trimmed.front() == '[' && trimmed.back() == ']') {
				section = FormUtils::ToLower(FormUtils::Trim(std::string_view(trimmed).substr(1, trimmed.size() - 2)));
				continue;
			}
			const auto eq = trimmed.find('=');
			if (eq == std::string::npos) continue;

			const auto key = FormUtils::ToLower(FormUtils::Trim(std::string_view(trimmed).substr(0, eq)));
			const auto val = FormUtils::Trim(std::string_view(trimmed).substr(eq + 1));

			if (section == "hotkeys") {
				if (key == "toggle_editor") {
					if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code && *code > 0) {
						loaded.toggleEditorKey = static_cast<std::uint32_t>(*code);
					}
				} else if (key == "toggle_hud") {
					if (const auto code = Utils::KeyCodes::ParseKeyNameOrCode(val); code) {
						loaded.toggleHudKey = static_cast<std::uint32_t>(*code);
					}
				}
			} else if (section == "general") {
				if (key == "hud_enabled") loaded.hudEnabled = ParseBool(val, loaded.hudEnabled);
				else if (key == "pause_in_editor") loaded.pauseInEditor = ParseBool(val, loaded.pauseInEditor);
				else if (key == "ui_scale") TryParseFloatClamped(val, loaded.uiScale, 0.60f, 2.50f);
				else if (key == "language") {
					const auto low = FormUtils::ToLower(val);
					loaded.language = (low == "ru") ? "ru" : "en";
				} else if (key == "active_preset" && !val.empty()) {
					loaded.activePreset = FormUtils::SanitizeFilename(val);
				}
			} else if (section == "editor") {
				if (key == "snap_to_grid") loaded.snapToGrid = ParseBool(val, loaded.snapToGrid);
				else if (key == "grid_size") TryParseFloatClamped(val, loaded.gridSize, 2.0f, 64.0f);
				else if (key == "show_guides") loaded.showGuides = ParseBool(val, loaded.showGuides);
				else if (key == "safe_zone_x") TryParseFloatClamped(val, loaded.safeZoneX, 0.0f, 0.35f);
				else if (key == "safe_zone_y") TryParseFloatClamped(val, loaded.safeZoneY, 0.0f, 0.35f);
			} else if (section == "window") {
				if (key == "editor_pos_x") TryParseFloatClamped(val, loaded.editorPosX, -16384.0f, 16384.0f);
				else if (key == "editor_pos_y") TryParseFloatClamped(val, loaded.editorPosY, -16384.0f, 16384.0f);
				else if (key == "editor_width") TryParseFloatClamped(val, loaded.editorWidth, 0.0f, 16384.0f);
				else if (key == "editor_height") TryParseFloatClamped(val, loaded.editorHeight, 0.0f, 16384.0f);
				else if (key == "compact_bar") loaded.compactBar = ParseBool(val, loaded.compactBar);
			}
		}

		{
			std::unique_lock lk(mutex_);
			config_ = std::move(loaded);
			SyncFastAtomicsLocked(config_);
		}
		dirty_.store(false, std::memory_order_release);
		logger::info("[Config] Loaded {} (editorKey={}, hudEnabled={}, lang={}, preset={}).",
			FormUtils::PathToUtf8(path),
			Utils::KeyCodes::ScanCodeToName(static_cast<int>(config_.toggleEditorKey)),
			config_.hudEnabled, config_.language, config_.activePreset);
	}

	void ConfigManager::SyncFastAtomicsLocked(const PluginConfig& a_cfg) noexcept
	{
		hudEnabledFast_.store(a_cfg.hudEnabled, std::memory_order_release);
		langFast_.store(a_cfg.language == "ru" ? 1 : 0, std::memory_order_release);
		snapToGridFast_.store(a_cfg.snapToGrid, std::memory_order_release);
		showGuidesFast_.store(a_cfg.showGuides, std::memory_order_release);
		gridSizeFast_.store(a_cfg.gridSize, std::memory_order_release);
	}

	bool ConfigManager::Save()
	{
		const PluginConfig cfg = Get();
		std::ostringstream ss;
		ss << "; ---------------------------------------------------------------------------\n"
		   << "; Elerium UI - Universal Native DX11 Skyrim HUD & Visual Layout Studio\n"
		   << "; ---------------------------------------------------------------------------\n\n"
		   << "[Hotkeys]\n"
		   << "toggle_editor = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.toggleEditorKey)) << "\n"
		   << "toggle_hud = " << Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.toggleHudKey)) << "\n\n"
		   << "[General]\n"
		   << "hud_enabled = " << (cfg.hudEnabled ? "true" : "false") << "\n"
		   << "pause_in_editor = " << (cfg.pauseInEditor ? "true" : "false") << "\n"
		   << std::format("ui_scale = {:.2f}\n", cfg.uiScale)
		   << "language = " << (cfg.language == "ru" ? "ru" : "en") << "\n"
		   << "active_preset = " << (cfg.activePreset.empty() ? "EleriumDefault" : cfg.activePreset) << "\n\n"
		   << "[Editor]\n"
		   << "snap_to_grid = " << (cfg.snapToGrid ? "true" : "false") << "\n"
		   << std::format("grid_size = {:.1f}\n", cfg.gridSize)
		   << "show_guides = " << (cfg.showGuides ? "true" : "false") << "\n"
		   << std::format("safe_zone_x = {:.3f}\n", cfg.safeZoneX)
		   << std::format("safe_zone_y = {:.3f}\n\n", cfg.safeZoneY)
		   << "[Window]\n"
		   << std::format("editor_pos_x = {:.1f}\n", cfg.editorPosX)
		   << std::format("editor_pos_y = {:.1f}\n", cfg.editorPosY)
		   << std::format("editor_width = {:.1f}\n", cfg.editorWidth)
		   << std::format("editor_height = {:.1f}\n", cfg.editorHeight)
		   << "compact_bar = " << (cfg.compactBar ? "true" : "false") << "\n";

		const bool ok = FormUtils::WriteTextFileAtomic(GetIniPath(), ss.str());
		if (ok) {
			dirty_.store(false, std::memory_order_release);
		}
		return ok;
	}

	void ConfigManager::FlushIfDirty()
	{
		if (dirty_.load(std::memory_order_acquire)) {
			Save();
		}
	}

	void ConfigManager::MaybeAutoSave()
	{
		if (!dirty_.load(std::memory_order_acquire)) return;
		std::chrono::steady_clock::time_point last;
		{
			std::shared_lock lk(mutex_);
			last = lastDirtyAt_;
		}
		if (std::chrono::steady_clock::now() - last >= std::chrono::milliseconds(400)) {
			Save();
		}
	}

	PluginConfig ConfigManager::Get() const
	{
		std::shared_lock lk(mutex_);
		return config_;
	}

	void ConfigManager::Update(const std::function<void(PluginConfig&)>& a_mutator, bool a_markDirty)
	{
		if (!a_mutator) return;
		{
			std::unique_lock lk(mutex_);
			a_mutator(config_);
			SyncFastAtomicsLocked(config_);
			if (a_markDirty) {
				lastDirtyAt_ = std::chrono::steady_clock::now();
			}
		}
		if (a_markDirty) {
			dirty_.store(true, std::memory_order_release);
		}
	}
}
