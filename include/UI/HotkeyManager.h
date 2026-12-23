#pragma once

namespace Elerium::UI
{
	class HotkeyManager
	{
	public:
		static HotkeyManager* GetSingleton();

		void Install();
		void InstallFallbackIfNeeded();
		void ReloadKeysFromConfig();

		std::uint32_t GetToggleEditorKeyCode() const { return keyToggleEditor_.load(std::memory_order_relaxed); }
		std::uint32_t GetToggleHudKeyCode() const { return keyToggleHud_.load(std::memory_order_relaxed); }
		std::uint32_t GetToggleInventoryKeyCode() const { return keyToggleInventory_.load(std::memory_order_relaxed); }
		std::string   GetToggleEditorKeyName() const;

		void SetCaptureCallback(std::function<void(int)> a_cb);
		void ClearCaptureCallback();
		bool IsCaptureActive() const;

		bool HandleButtonEvent(const RE::ButtonEvent* a_btn);

	private:
		HotkeyManager() = default;

		struct ProcessInputQueueHook
		{
			static void thunk(RE::BSTEventSource<RE::InputEvent*>* a_dispatcher, RE::InputEvent* const* a_events);
			static inline REL::Relocation<decltype(thunk)> orig;
		};

		std::atomic<std::uint32_t> keyToggleEditor_{ 0x42 };  // F8
		std::atomic<std::uint32_t> keyToggleHud_{ 0 };
		std::atomic<std::uint32_t> keyToggleInventory_{ 0x41 };  // F7
		std::atomic<std::uint32_t> keyVanillaMenus_{ 0x57 };     // F11
		std::array<std::atomic<std::uint32_t>, 19> keyLoadout_{};  // PluginConfig::kLoadoutKeyCount (static_assert in the .cpp)  // PluginConfig::LoadoutKey order
		std::array<std::atomic<std::uint32_t>, 20> keyQuick_{};  // PluginConfig::kQuickSlots
		bool                       installed_{ false };
		bool                       fallbackSink_{ false };

		mutable std::mutex         captureMutex_;
		std::function<void(int)>   captureCallback_;
		std::atomic<bool>          captureActive_{ false };
	};
}
