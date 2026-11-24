#pragma once

#include "API/EleriumAPI.h"

namespace Elerium::API
{
	struct ExternalWidgetState
	{
		std::string                 pluginName;
		std::string                 widgetKey;
		std::string                 label;
		std::string                 textOverride;
		float                       curVal{ 0.0f };
		float                       maxVal{ 100.0f };
		ImVec4                      fillStart{ 0.22f, 0.80f, 0.96f, 1.0f };
		ImVec4                      fillEnd{ 0.12f, 0.48f, 0.78f, 1.0f };
		bool                        hasColorOverride{ false };
		bool                        visible{ true };
		bool                        showValueNumbers{ true };
		bool                        showPercent{ false };
		EleriumAPI::WidgetVisualKind visualKind{ EleriumAPI::WidgetVisualKind::ProgressBar };
	};

	class EleriumApiServer final : public EleriumAPI::IVersion1
	{
	public:
		static EleriumApiServer* GetSingleton();

		static void HandlePluginMessage(SKSE::MessagingInterface::Message* a_msg);

		// EleriumAPI::IVersion1 implementation
		[[nodiscard]] std::uint32_t GetInterfaceVersion() const noexcept override;
		[[nodiscard]] std::uint32_t GetEleriumVersion() const noexcept override;

		bool RegisterWidget(const EleriumAPI::WidgetDesc& a_desc) noexcept override;
		bool UnregisterWidget(const char* a_pluginName, const char* a_widgetKey) noexcept override;

		bool SetWidgetValue(
			const char* a_pluginName,
			const char* a_widgetKey,
			float       a_cur,
			float       a_max,
			const char* a_textOverride) noexcept override;
		bool SetWidgetLabel(const char* a_pluginName, const char* a_widgetKey, const char* a_label) noexcept override;
		bool SetWidgetColors(const char* a_pluginName, const char* a_widgetKey, EleriumAPI::ColorRGBA a_start, EleriumAPI::ColorRGBA a_end) noexcept override;
		bool SetWidgetVisible(const char* a_pluginName, const char* a_widgetKey, bool a_visible) noexcept override;

		void PushNotification(const EleriumAPI::NotificationDesc& a_desc) noexcept override;
		void SpawnFloatingDamage(const EleriumAPI::DamageNumberDesc& a_desc) noexcept override;
		void PinBossActor(std::uint32_t a_actorFormId, const char* a_labelOverride) noexcept override;
		void ClearPinnedBossActor() noexcept override;

		// Queries for HUD renderer & Studio UI
		std::optional<ExternalWidgetState> GetWidgetState(std::string_view a_plugin, std::string_view a_key) const;
		std::vector<ExternalWidgetState>   GetAllRegisteredWidgets() const;

		// Studio SDK demo widget & event triggers
		void ToggleDemoWidget();
		bool IsDemoWidgetActive() const noexcept { return demoActive_.load(std::memory_order_acquire); }
		void TickDemoWidget(float a_dt);
		void FireDemoEvent();

	private:
		EleriumApiServer() = default;

		static std::string MakeCompositeKey(std::string_view a_plugin, std::string_view a_key);

		mutable std::shared_mutex                        mutex_;
		std::unordered_map<std::string, ExternalWidgetState> widgets_;

		std::atomic<bool> demoActive_{ false };
		float             demoPhase_{ 0.0f };
	};
}
