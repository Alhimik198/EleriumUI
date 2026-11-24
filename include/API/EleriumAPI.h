#pragma once

// Elerium UI Public Plugin SDK v1
// Standalone, ABI-safe C++17+ header with zero dependencies on ImGui or CommonLibSSE-NG.
// Third-party SKSE64 plugins can request EleriumAPI::IVersion1 either via SKSE Messaging
// or directly via EleriumAPI::RequestPluginAPIDirect().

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
		V1 = 1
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
