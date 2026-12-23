#pragma once

// Elerium UI Public Plugin SDK v2
// Standalone, ABI-safe C++17+ header with zero dependencies on ImGui or CommonLibSSE-NG.
// Third-party SKSE64 plugins can request EleriumAPI::IVersion1 or IVersion2 either via SKSE
// Messaging or directly via EleriumAPI::RequestPluginAPIDirect(). IVersion2 extends IVersion1
// (an IVersion2* is an IVersion1*), so a plugin written for v1 keeps working unchanged.

#include <cstdint>

#if defined(_WIN32)
#	ifndef WIN32_LEAN_AND_MEAN
#		define WIN32_LEAN_AND_MEAN
#	endif
#	ifndef NOMINMAX
#		define NOMINMAX
#	endif
#	include <Windows.h>
#	ifdef GetObject
#		undef GetObject
#	endif
#endif

namespace EleriumAPI
{
	inline constexpr const char*   kPluginName = "EleriumUI";
	inline constexpr std::uint32_t kMessageRequestAPI = 0x454C5549u;  // 'ELUI'

	enum class InterfaceVersion : std::uint32_t
	{
		V1 = 1,
		V2 = 2
	};

	enum class WidgetVisualKind : std::uint8_t
	{
		ProgressBar = 0,
		TextBadge = 1,
		RadialGauge = 2
	};

	struct ColorRGBA
	{
		float r{ 1.0f };
		float g{ 1.0f };
		float b{ 1.0f };
		float a{ 1.0f };
	};

	struct WidgetDesc
	{
		const char*      pluginName{ nullptr };
		const char*      widgetKey{ nullptr };
		const char*      displayLabel{ nullptr };
		WidgetVisualKind visualKind{ WidgetVisualKind::ProgressBar };
		float            initialValue{ 0.0f };
		float            maxValue{ 100.0f };
		ColorRGBA        fillStart{ 0.22f, 0.80f, 0.96f, 1.0f };
		ColorRGBA        fillEnd{ 0.12f, 0.48f, 0.78f, 1.0f };
		bool             showValueNumbers{ true };
		bool             showPercent{ false };
		bool             autoSpawnInPreset{ true };
	};

	struct NotificationDesc
	{
		const char*  text{ nullptr };
		std::int32_t count{ 1 };
		std::uint8_t iconId{ 45 };       // Maps to Elerium::HUD::IconId (45 = LootBag, 42 = BuffUp, etc.)
		float        durationSec{ 4.5f };
	};

	struct DamageNumberDesc
	{
		float         worldX{ 0.0f };
		float         worldY{ 0.0f };
		float         worldZ{ 0.0f };
		float         amount{ 0.0f };
		std::uint8_t  damageKind{ 0 };    // Maps to Elerium::Game::DamageKind (0=Physical .. 10=Heal)
		bool          isCrit{ false };
		std::uint32_t targetFormId{ 0 };  // Optional RE::FormID fallback if worldPos is (0,0,0)
	};

	// ---------------------------------------------------------------- v2 types

	// A line a plugin adds to the tooltip of an item (or a spell) in the Elerium windows.
	struct TooltipLine
	{
		char      text[160]{};
		ColorRGBA color{ 0.85f, 0.85f, 0.85f, 1.0f };
	};
	// Fill up to a_max lines, return how many. Called on the render thread, at most once a second
	// per form (the result is cached): read only, cheap, do not change the game from here.
	using ItemTooltipFn = std::uint32_t (*)(std::uint32_t a_formId, TooltipLine* a_out, std::uint32_t a_max, void* a_user);

	// A small mark on an item's cell in the bag, loot and trade grids ("new", "museum", "set").
	struct ItemBadge
	{
		char      text[8]{};                         // 1-3 characters fit best
		ColorRGBA textColor{ 1.0f, 1.0f, 1.0f, 1.0f };
		ColorRGBA fill{ 0.0f, 0.0f, 0.0f, 0.75f };
		ColorRGBA frame{ 0.0f, 0.0f, 0.0f, 0.0f };   // alpha 0: no frame on the cell
	};
	// Return true and fill a_out for a mark; false for none. Render thread, cached like tooltips.
	using ItemBadgeFn = bool (*)(std::uint32_t a_formId, ItemBadge* a_out, void* a_user);

	enum class MenuPage : std::int32_t
	{
		Closed = -1,
		Items = 0,
		Magic = 1,
		Craft = 2,      // a workbench or tempering
		Favorites = 3,
		Tween = 4,     // the Tab menu panel
		SleepWait = 5  // the sleep / wait panel
	};

	enum class UiEventType : std::uint32_t
	{
		MenuOpened = 1,     // value: MenuPage
		MenuClosed = 2,
		PageChanged = 3,    // value: MenuPage
		QuickSlotUsed = 4,  // index: slot (0-based), formId: what it holds
		LoadoutChanged = 5, // index: row (0 outfit, 1 weapons), value: the profile now active (0-based)
		ItemCrafted = 6,    // formId: the item made, value: how many times
		ItemTempered = 7    // formId: the item improved
	};
	struct UiEvent
	{
		UiEventType   type{ UiEventType::MenuOpened };
		std::uint32_t formId{ 0 };
		std::int32_t  index{ -1 };
		std::int32_t  value{ 0 };
	};
	// Called on the game's main thread (queued), never inside Elerium's drawing.
	using UiEventFn = void (*)(const UiEvent& a_event, void* a_user);

	struct CompassMarkerDesc
	{
		const char*   pluginName{ nullptr };
		const char*   markerKey{ nullptr };
		const char*   label{ nullptr };
		std::uint32_t refFormId{ 0 };              // follows this reference; 0: the fixed point below
		float         x{ 0.0f }, y{ 0.0f }, z{ 0.0f };
		std::uint8_t  iconId{ 0 };                 // Elerium::HUD::IconId; 0: the waypoint diamond
		ColorRGBA     color{ 0.24f, 0.92f, 0.98f, 1.0f };
	};

	struct ApiRequest
	{
		std::uint32_t requestedVersion{ static_cast<std::uint32_t>(InterfaceVersion::V1) };
		void*         outInterface{ nullptr };
	};

	class IVersion1
	{
	public:
		[[nodiscard]] virtual std::uint32_t GetInterfaceVersion() const noexcept = 0;
		[[nodiscard]] virtual std::uint32_t GetEleriumVersion() const noexcept = 0;

		virtual bool RegisterWidget(const WidgetDesc& a_desc) noexcept = 0;
		virtual bool UnregisterWidget(const char* a_pluginName, const char* a_widgetKey) noexcept = 0;

		virtual bool SetWidgetValue(
			const char* a_pluginName,
			const char* a_widgetKey,
			float       a_cur,
			float       a_max,
			const char* a_textOverride = nullptr) noexcept = 0;
		virtual bool SetWidgetLabel(const char* a_pluginName, const char* a_widgetKey, const char* a_label) noexcept = 0;
		virtual bool SetWidgetColors(const char* a_pluginName, const char* a_widgetKey, ColorRGBA a_start, ColorRGBA a_end) noexcept = 0;
		virtual bool SetWidgetVisible(const char* a_pluginName, const char* a_widgetKey, bool a_visible) noexcept = 0;

		virtual void PushNotification(const NotificationDesc& a_desc) noexcept = 0;
		virtual void SpawnFloatingDamage(const DamageNumberDesc& a_desc) noexcept = 0;
		virtual void PinBossActor(std::uint32_t a_actorFormId, const char* a_labelOverride = nullptr) noexcept = 0;
		virtual void ClearPinnedBossActor() noexcept = 0;

	protected:
		~IVersion1() = default;
	};

	class IVersion2 : public IVersion1
	{
	public:
		// --- the windows: tooltip lines and cell marks for items (and spells, for tooltips)
		virtual bool RegisterItemTooltipProvider(const char* a_pluginName, ItemTooltipFn a_fn, void* a_user) noexcept = 0;
		virtual bool RegisterItemBadgeProvider(const char* a_pluginName, ItemBadgeFn a_fn, void* a_user) noexcept = 0;
		virtual void UnregisterProviders(const char* a_pluginName) noexcept = 0;  // tooltips, badges and events of that plugin
		virtual void InvalidateItemCache(std::uint32_t a_formId) noexcept = 0;    // 0: every form

		// --- icons of magic effects (an MGEF form id): an Elerium icon by id or by key ("hunger", "cold", ...)
		virtual bool SetEffectIcon(std::uint32_t a_effectFormId, std::uint8_t a_iconId) noexcept = 0;
		virtual bool SetEffectIconByKey(std::uint32_t a_effectFormId, const char* a_iconKey) noexcept = 0;

		// --- events
		virtual bool RegisterEventCallback(const char* a_pluginName, UiEventFn a_fn, void* a_user) noexcept = 0;

		// --- state of the Elerium window
		[[nodiscard]] virtual bool     IsMenuOpen() const noexcept = 0;
		[[nodiscard]] virtual MenuPage GetMenuPage() const noexcept = 0;

		// --- the HUD: hidden while any plugin's reason holds (photo mode, a cutscene); single widgets by id (Studio shows ids)
		virtual void              RequestHudHidden(const char* a_pluginName, const char* a_reason, bool a_hidden) noexcept = 0;
		[[nodiscard]] virtual bool IsHudHidden() const noexcept = 0;
		virtual void              RequestWidgetHidden(const char* a_pluginName, const char* a_widgetId, bool a_hidden) noexcept = 0;

		// --- quick slots and outfit / weapon profiles
		[[nodiscard]] virtual std::int32_t  GetQuickSlotCount() const noexcept = 0;
		[[nodiscard]] virtual std::uint32_t GetQuickSlot(std::int32_t a_index) const noexcept = 0;
		virtual bool                        SetQuickSlot(std::int32_t a_index, std::uint32_t a_formId) noexcept = 0;  // 0 clears
		virtual void                        UseQuickSlot(std::int32_t a_index) noexcept = 0;
		[[nodiscard]] virtual std::int32_t  GetActiveLoadout(std::int32_t a_row) const noexcept = 0;  // row 0 outfit, 1 weapons
		virtual void                        SelectLoadout(std::int32_t a_row, std::int32_t a_index) noexcept = 0;

		// --- compass markers of a plugin's own
		virtual bool SetCompassMarker(const CompassMarkerDesc& a_desc) noexcept = 0;  // adds or moves (same plugin + key)
		virtual bool RemoveCompassMarker(const char* a_pluginName, const char* a_markerKey) noexcept = 0;

	protected:
		~IVersion2() = default;
	};

	[[nodiscard]] inline void* RequestPluginAPIDirect(InterfaceVersion a_version = InterfaceVersion::V1) noexcept
	{
#if defined(_WIN32)
		using FnRequestApi = void* (*)(std::uint32_t);
		const HMODULE hMod = ::GetModuleHandleA("EleriumUI.dll");
		if (!hMod) return nullptr;
		const auto fn = reinterpret_cast<FnRequestApi>(::GetProcAddress(hMod, "Elerium_RequestPluginAPI"));
		if (!fn) return nullptr;
		return fn(static_cast<std::uint32_t>(a_version));
#else
		(void)a_version;
		return nullptr;
#endif
	}

	template <class MessagingT>
	[[nodiscard]] inline void* RequestPluginAPI(
		const MessagingT* a_messaging,
		InterfaceVersion  a_version = InterfaceVersion::V1) noexcept
	{
		if (a_messaging) {
			ApiRequest req{};
			req.requestedVersion = static_cast<std::uint32_t>(a_version);
			req.outInterface = nullptr;
			a_messaging->Dispatch(kMessageRequestAPI, &req, sizeof(req), kPluginName);
			if (req.outInterface) {
				return req.outInterface;
			}
		}
		return RequestPluginAPIDirect(a_version);
	}
}
