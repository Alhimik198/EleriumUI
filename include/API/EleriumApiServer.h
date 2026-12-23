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

	struct ApiTooltipLine
	{
		std::string text;
		ImVec4      color;
	};

	struct ApiCompassMarker
	{
		std::string   plugin;
		std::string   label;
		std::uint32_t refFormId{ 0 };
		float         x{ 0 }, y{ 0 }, z{ 0 };
		std::uint8_t  iconId{ 0 };
		ImVec4        color{ 0.24f, 0.92f, 0.98f, 1.0f };
	};

	// for Elerium's own code: tell the plugins (queued to the main thread)
	void EmitUiEvent(EleriumAPI::UiEventType a_type, std::uint32_t a_formId = 0, std::int32_t a_index = -1, std::int32_t a_value = 0);

	class EleriumApiServer final : public EleriumAPI::IVersion2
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

		// EleriumAPI::IVersion2 implementation
		bool RegisterItemTooltipProvider(const char* a_pluginName, EleriumAPI::ItemTooltipFn a_fn, void* a_user) noexcept override;
		bool RegisterItemBadgeProvider(const char* a_pluginName, EleriumAPI::ItemBadgeFn a_fn, void* a_user) noexcept override;
		void UnregisterProviders(const char* a_pluginName) noexcept override;
		void InvalidateItemCache(std::uint32_t a_formId) noexcept override;
		bool SetEffectIcon(std::uint32_t a_effectFormId, std::uint8_t a_iconId) noexcept override;
		bool SetEffectIconByKey(std::uint32_t a_effectFormId, const char* a_iconKey) noexcept override;
		bool RegisterEventCallback(const char* a_pluginName, EleriumAPI::UiEventFn a_fn, void* a_user) noexcept override;
		[[nodiscard]] bool                 IsMenuOpen() const noexcept override;
		[[nodiscard]] EleriumAPI::MenuPage GetMenuPage() const noexcept override;
		void               RequestHudHidden(const char* a_pluginName, const char* a_reason, bool a_hidden) noexcept override;
		[[nodiscard]] bool IsHudHidden() const noexcept override;
		void               RequestWidgetHidden(const char* a_pluginName, const char* a_widgetId, bool a_hidden) noexcept override;
		[[nodiscard]] std::int32_t  GetQuickSlotCount() const noexcept override;
		[[nodiscard]] std::uint32_t GetQuickSlot(std::int32_t a_index) const noexcept override;
		bool                        SetQuickSlot(std::int32_t a_index, std::uint32_t a_formId) noexcept override;
		void                        UseQuickSlot(std::int32_t a_index) noexcept override;
		[[nodiscard]] std::int32_t  GetActiveLoadout(std::int32_t a_row) const noexcept override;
		void                        SelectLoadout(std::int32_t a_row, std::int32_t a_index) noexcept override;
		bool SetCompassMarker(const EleriumAPI::CompassMarkerDesc& a_desc) noexcept override;
		bool RemoveCompassMarker(const char* a_pluginName, const char* a_markerKey) noexcept override;

		// for Elerium's windows / HUD (render thread)
		std::vector<ApiTooltipLine>          TooltipLines(std::uint32_t a_formId);
		std::vector<EleriumAPI::ItemBadge>   Badges(std::uint32_t a_formId);
		bool                                 HasBadgeProviders() const noexcept { return hasBadges_.load(std::memory_order_acquire); }
		bool                                 HudHiddenByApi() const noexcept { return hudHiddenCount_.load(std::memory_order_acquire) > 0; }
		bool                                 IsWidgetHiddenByApi(std::string_view a_widgetId) const;
		std::vector<ApiCompassMarker>        CompassMarkers() const;
		void                                 Emit(const EleriumAPI::UiEvent& a_event);
		std::vector<std::string>             HudHideReasons() const;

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

		struct TooltipProvider { std::string plugin; EleriumAPI::ItemTooltipFn fn; void* user; };
		struct BadgeProvider { std::string plugin; EleriumAPI::ItemBadgeFn fn; void* user; };
		struct EventListener { std::string plugin; EleriumAPI::UiEventFn fn; void* user; };
		template <class T> struct Cached { T value; std::uint64_t at{ 0 }; };
		mutable std::mutex                                                  provMtx_;
		std::vector<TooltipProvider>                                        tooltipProviders_;
		std::vector<BadgeProvider>                                          badgeProviders_;
		std::vector<EventListener>                                          listeners_;
		std::unordered_map<std::uint32_t, Cached<std::vector<ApiTooltipLine>>>        tooltipCache_;
		std::unordered_map<std::uint32_t, Cached<std::vector<EleriumAPI::ItemBadge>>> badgeCache_;
		std::atomic<bool>                                                   hasBadges_{ false };
		mutable std::mutex                                                  hudMtx_;
		std::set<std::string>                                               hudReasons_;   // plugin::reason
		std::set<std::string>                                               hiddenWidgets_;  // lower-case widget ids (any plugin)
		std::map<std::string, std::set<std::string>>                        widgetHiders_;   // widget id -> plugins
		std::atomic<int>                                                    hudHiddenCount_{ 0 };
		std::map<std::string, ApiCompassMarker>                             markers_;       // plugin::key

		std::atomic<bool> demoActive_{ false };
		float             demoPhase_{ 0.0f };
	};
}
