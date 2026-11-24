#pragma once

namespace Elerium::Core
{
	struct PluginConfig
	{
		std::uint32_t toggleEditorKey{ 0x42 };  // F8
		std::uint32_t toggleHudKey{ 0 };        // Optional dedicated key; Shift+toggleEditorKey also toggles HUD

		bool        hudEnabled{ true };
		bool        pauseInEditor{ false };
		float       uiScale{ 1.00f };
		std::string language{ "en" };
		std::string activePreset{ "EleriumDefault" };

		bool  snapToGrid{ true };
		float gridSize{ 8.0f };
		bool  showGuides{ true };
		float safeZoneX{ 0.0f };
		float safeZoneY{ 0.0f };

		float editorPosX{ -1.0f };
		float editorPosY{ -1.0f };
		float editorWidth{ 0.0f };
		float editorHeight{ 0.0f };
		bool  compactBar{ false };
	};

	class ConfigManager
	{
	public:
		static ConfigManager* GetSingleton();

		void         Load();
		bool         Save();
		void         FlushIfDirty();
		void         MaybeAutoSave();
		PluginConfig Get() const;
		void         Update(const std::function<void(PluginConfig&)>& a_mutator, bool a_markDirty = true);

		bool IsHudEnabledFast() const noexcept { return hudEnabledFast_.load(std::memory_order_acquire); }

		static std::filesystem::path GetIniPath();

	private:
		ConfigManager() = default;

		mutable std::shared_mutex             mutex_;
		PluginConfig                          config_{};
		std::atomic<bool>                     hudEnabledFast_{ true };
		std::atomic<bool>                     dirty_{ false };
		std::chrono::steady_clock::time_point lastDirtyAt_{};
	};
}
