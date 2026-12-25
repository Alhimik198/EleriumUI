#include "API/EleriumApiServer.h"
#include "API/SpfBridge.h"
#include "Game/CombatTracker.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/HudTypes.h"
#include "HUD/IconRenderer.h"
#include "Utils/FormUtils.h"
#include "Core/MainTask.h"
#include "Game/Loadouts.h"
#include "Game/QuickSlots.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"

namespace Elerium::API
{
	namespace
	{
		constexpr std::string_view kDemoPlugin = "EleriumDemo";
		constexpr std::string_view kDemoKey = "arcane_resonance";
	}

	EleriumApiServer* EleriumApiServer::GetSingleton()
	{
		static EleriumApiServer instance;
		return &instance;
	}

	std::string EleriumApiServer::MakeCompositeKey(std::string_view a_plugin, std::string_view a_key)
	{
		std::string out;
		out.reserve(a_plugin.size() + a_key.size() + 2);
		out.append(FormUtils::ToLower(FormUtils::Trim(a_plugin)));
		out.append("::");
		out.append(FormUtils::ToLower(FormUtils::Trim(a_key)));
		return out;
	}

	void EleriumApiServer::HandlePluginMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) return;
		// SPF's answer too: SKSE keeps one listener for a sender, so it cannot have one of its own
		if (SpfBridge::OnMessage(*a_msg)) return;
		if (a_msg->type != EleriumAPI::kMessageRequestAPI) return;
		if (!a_msg->data || a_msg->dataLen < sizeof(EleriumAPI::ApiRequest)) return;

		auto* req = static_cast<EleriumAPI::ApiRequest*>(a_msg->data);
		if (req->requestedVersion == static_cast<std::uint32_t>(EleriumAPI::InterfaceVersion::V1)) {
			req->outInterface = static_cast<EleriumAPI::IVersion1*>(GetSingleton());
			logger::info("[EleriumAPI] Dispensed IVersion1 via SKSE messaging to '{}'.",
				a_msg->sender ? a_msg->sender : "<unknown>");
		} else if (req->requestedVersion == static_cast<std::uint32_t>(EleriumAPI::InterfaceVersion::V2)) {
			req->outInterface = static_cast<EleriumAPI::IVersion2*>(GetSingleton());
			logger::info("[EleriumAPI] Dispensed IVersion2 via SKSE messaging to '{}'.",
				a_msg->sender ? a_msg->sender : "<unknown>");
		}
	}

	std::uint32_t EleriumApiServer::GetInterfaceVersion() const noexcept
	{
		return static_cast<std::uint32_t>(EleriumAPI::InterfaceVersion::V1);
	}

	std::uint32_t EleriumApiServer::GetEleriumVersion() const noexcept
	{
		return (static_cast<std::uint32_t>(ELERIUM_VERSION_MAJOR) << 16) |
		       (static_cast<std::uint32_t>(ELERIUM_VERSION_MINOR) << 8) |
		       static_cast<std::uint32_t>(ELERIUM_VERSION_PATCH);
	}

	bool EleriumApiServer::RegisterWidget(const EleriumAPI::WidgetDesc& a_desc) noexcept
	{
		try {
			if (!a_desc.pluginName || !a_desc.widgetKey) return false;
			const std::string plugin = FormUtils::Trim(a_desc.pluginName);
			const std::string key = FormUtils::Trim(a_desc.widgetKey);
			if (plugin.empty() || key.empty()) return false;

			ExternalWidgetState st;
			st.pluginName = plugin;
			st.widgetKey = key;
			st.label = (a_desc.displayLabel && a_desc.displayLabel[0] != '\0') ? a_desc.displayLabel : key;
			st.curVal = std::isfinite(a_desc.initialValue) ? a_desc.initialValue : 0.0f;
			st.maxVal = (std::isfinite(a_desc.maxValue) && a_desc.maxValue > 0.001f) ? a_desc.maxValue : 100.0f;
			st.fillStart = ImVec4(a_desc.fillStart.r, a_desc.fillStart.g, a_desc.fillStart.b, a_desc.fillStart.a);
			st.fillEnd = ImVec4(a_desc.fillEnd.r, a_desc.fillEnd.g, a_desc.fillEnd.b, a_desc.fillEnd.a);
			st.hasColorOverride = false;
			st.visible = true;
			st.showValueNumbers = a_desc.showValueNumbers;
			st.showPercent = a_desc.showPercent;
			st.visualKind = a_desc.visualKind;

			const std::string mapKey = MakeCompositeKey(plugin, key);
			{
				std::unique_lock lk(mutex_);
				widgets_[mapKey] = st;
			}

			if (a_desc.autoSpawnInPreset) {
				auto* engine = HUD::HudLayoutEngine::GetSingleton();
				const auto pub = engine->GetPublished();
				bool alreadyInPreset = false;
				if (pub) {
					for (const auto& w : pub->preset.widgets) {
						if (w.kind == HUD::WidgetKind::ExternalPluginWidget &&
							FormUtils::IEquals(w.externalPlugin, plugin) &&
							FormUtils::IEquals(w.externalKey, key)) {
							alreadyInPreset = true;
							break;
						}
					}
				}
				if (!alreadyInPreset) {
					engine->WithPresetWrite([&](HUD::HudPreset& p) {
						for (const auto& w : p.widgets) {
							if (w.kind == HUD::WidgetKind::ExternalPluginWidget &&
								FormUtils::IEquals(w.externalPlugin, plugin) &&
								FormUtils::IEquals(w.externalKey, key)) {
								return;
							}
						}
						int maxZ = 0;
						std::unordered_set<std::string> usedIds;
						for (const auto& w : p.widgets) {
							maxZ = std::max(maxZ, w.zOrder);
							usedIds.insert(w.id);
						}
						std::string baseId = FormUtils::SanitizeFilename("ext_" + plugin + "_" + key);
						if (baseId.empty()) baseId = "ext_widget";
						std::string id = baseId;
						for (int n = 2; usedIds.contains(id) && n < 999; ++n) {
							id = std::format("{}_{}", baseId, n);
						}

						auto w = HUD::HudLayoutEngine::CreateDefaultWidget(
							HUD::WidgetKind::ExternalPluginWidget, id, st.label, maxZ + 1);
						w.externalPlugin = plugin;
						w.externalKey = key;
						w.style.fillColorStart = st.fillStart;
						w.style.fillColorEnd = st.fillEnd;
						w.style.showValueNumbers = st.showValueNumbers;
						w.style.showPercent = st.showPercent;
						if (st.visualKind == EleriumAPI::WidgetVisualKind::RadialGauge) {
							w.barShape = HUD::BarShape::RadialRing;
							w.width = 76.0f;
							w.height = 76.0f;
							w.textLayout = HUD::TextLayout::InsideCenter;
						}
						p.widgets.push_back(std::move(w));
					}, false);
				}
			}

			logger::info("[EleriumAPI] Registered external widget '{}::{}' ('{}').", plugin, key, st.label);
			return true;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::UnregisterWidget(const char* a_pluginName, const char* a_widgetKey) noexcept
	{
		try {
			if (!a_pluginName || !a_widgetKey) return false;
			const std::string mapKey = MakeCompositeKey(a_pluginName, a_widgetKey);
			std::unique_lock lk(mutex_);
			return widgets_.erase(mapKey) > 0;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::SetWidgetValue(
		const char* a_pluginName,
		const char* a_widgetKey,
		float       a_cur,
		float       a_max,
		const char* a_textOverride) noexcept
	{
		try {
			if (!a_pluginName || !a_widgetKey) return false;
			const std::string mapKey = MakeCompositeKey(a_pluginName, a_widgetKey);
			std::unique_lock lk(mutex_);
			auto it = widgets_.find(mapKey);
			if (it == widgets_.end()) return false;
			it->second.curVal = std::isfinite(a_cur) ? a_cur : 0.0f;
			if (std::isfinite(a_max) && a_max > 0.001f) {
				it->second.maxVal = a_max;
			}
			it->second.textOverride = a_textOverride ? a_textOverride : "";
			return true;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::SetWidgetLabel(const char* a_pluginName, const char* a_widgetKey, const char* a_label) noexcept
	{
		try {
			if (!a_pluginName || !a_widgetKey || !a_label) return false;
			const std::string mapKey = MakeCompositeKey(a_pluginName, a_widgetKey);
			std::unique_lock lk(mutex_);
			auto it = widgets_.find(mapKey);
			if (it == widgets_.end()) return false;
			it->second.label = a_label;
			return true;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::SetWidgetColors(
		const char*          a_pluginName,
		const char*          a_widgetKey,
		EleriumAPI::ColorRGBA a_start,
		EleriumAPI::ColorRGBA a_end) noexcept
	{
		try {
			if (!a_pluginName || !a_widgetKey) return false;
			const std::string mapKey = MakeCompositeKey(a_pluginName, a_widgetKey);
			std::unique_lock lk(mutex_);
			auto it = widgets_.find(mapKey);
			if (it == widgets_.end()) return false;
			it->second.fillStart = ImVec4(a_start.r, a_start.g, a_start.b, a_start.a);
			it->second.fillEnd = ImVec4(a_end.r, a_end.g, a_end.b, a_end.a);
			it->second.hasColorOverride = true;
			return true;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::SetWidgetVisible(const char* a_pluginName, const char* a_widgetKey, bool a_visible) noexcept
	{
		try {
			if (!a_pluginName || !a_widgetKey) return false;
			const std::string mapKey = MakeCompositeKey(a_pluginName, a_widgetKey);
			std::unique_lock lk(mutex_);
			auto it = widgets_.find(mapKey);
			if (it == widgets_.end()) return false;
			it->second.visible = a_visible;
			return true;
		} catch (...) {
			return false;
		}
	}

	void EleriumApiServer::PushNotification(const EleriumAPI::NotificationDesc& a_desc) noexcept
	{
		try {
			if (!a_desc.text || a_desc.text[0] == '\0') return;
			const auto maxIcon = static_cast<std::uint16_t>(HUD::IconId::COUNT) - 1;
			const auto icon = static_cast<HUD::IconId>(std::min<std::uint16_t>(a_desc.iconId, maxIcon));
			const float dur = std::clamp(std::isfinite(a_desc.durationSec) ? a_desc.durationSec : 4.5f, 0.5f, 30.0f);
			Game::CombatTracker::GetSingleton()->PushExternalNotification(
				a_desc.text, std::max<std::int32_t>(1, a_desc.count), icon, dur);
		} catch (...) {
		}
	}

	void EleriumApiServer::SpawnFloatingDamage(const EleriumAPI::DamageNumberDesc& a_desc) noexcept
	{
		try {
			if (!std::isfinite(a_desc.amount)) return;
			const auto dk = static_cast<Game::DamageKind>(
				std::min<std::uint8_t>(a_desc.damageKind, static_cast<std::uint8_t>(Game::DamageKind::PlayerTaken)));
			Game::CombatTracker::GetSingleton()->SpawnExternalDamage(
				RE::NiPoint3(a_desc.worldX, a_desc.worldY, a_desc.worldZ),
				a_desc.amount, dk, a_desc.isCrit, static_cast<RE::FormID>(a_desc.targetFormId));
		} catch (...) {
		}
	}

	void EleriumApiServer::PinBossActor(std::uint32_t a_actorFormId, const char* a_labelOverride) noexcept
	{
		try {
			Game::CombatTracker::GetSingleton()->SetPinnedBossActor(
				static_cast<RE::FormID>(a_actorFormId),
				a_labelOverride ? a_labelOverride : "");
		} catch (...) {
		}
	}

	void EleriumApiServer::ClearPinnedBossActor() noexcept
	{
		try {
			Game::CombatTracker::GetSingleton()->ClearPinnedBossActor();
		} catch (...) {
		}
	}

	std::optional<ExternalWidgetState> EleriumApiServer::GetWidgetState(
		std::string_view a_plugin,
		std::string_view a_key) const
	{
		if (a_plugin.empty() || a_key.empty()) return std::nullopt;
		const std::string mapKey = MakeCompositeKey(a_plugin, a_key);
		std::shared_lock lk(mutex_);
		if (const auto it = widgets_.find(mapKey); it != widgets_.end()) {
			return it->second;
		}
		return std::nullopt;
	}

	std::vector<ExternalWidgetState> EleriumApiServer::GetAllRegisteredWidgets() const
	{
		std::vector<ExternalWidgetState> out;
		std::shared_lock lk(mutex_);
		out.reserve(widgets_.size());
		for (const auto& [k, v] : widgets_) {
			out.push_back(v);
		}
		std::ranges::sort(out, [](const ExternalWidgetState& a, const ExternalWidgetState& b) {
			if (a.pluginName != b.pluginName) return a.pluginName < b.pluginName;
			return a.widgetKey < b.widgetKey;
		});
		return out;
	}

	void EleriumApiServer::ToggleDemoWidget()
	{
		const bool next = !demoActive_.load(std::memory_order_acquire);
		demoActive_.store(next, std::memory_order_release);
		if (next) {
			demoPhase_ = 0.0f;
			EleriumAPI::WidgetDesc desc{};
			desc.pluginName = kDemoPlugin.data();
			desc.widgetKey = kDemoKey.data();
			desc.displayLabel = "Arcane Resonance (SDK Demo)";
			desc.visualKind = EleriumAPI::WidgetVisualKind::ProgressBar;
			desc.initialValue = 65.0f;
			desc.maxValue = 100.0f;
			desc.fillStart = { 0.42f, 0.72f, 1.00f, 1.0f };
			desc.fillEnd = { 0.78f, 0.36f, 0.96f, 1.0f };
			desc.showValueNumbers = true;
			desc.showPercent = true;
			desc.autoSpawnInPreset = true;
			RegisterWidget(desc);
		} else {
			UnregisterWidget(kDemoPlugin.data(), kDemoKey.data());
		}
	}

	void EleriumApiServer::TickDemoWidget(float a_dt)
	{
		if (!demoActive_.load(std::memory_order_acquire)) return;
		demoPhase_ += a_dt * 1.4f;
		const float val = 50.0f + 45.0f * std::sinf(demoPhase_);
		SetWidgetValue(kDemoPlugin.data(), kDemoKey.data(), val, 100.0f, nullptr);
	}

	void EleriumApiServer::FireDemoEvent()
	{
		EleriumAPI::NotificationDesc nd{};
		nd.text = "SDK Event: Arcane Charge Surge";
		nd.count = 1;
		nd.iconId = static_cast<std::uint8_t>(HUD::IconId::BuffUp);
		nd.durationSec = 4.0f;
		PushNotification(nd);

		EleriumAPI::DamageNumberDesc dd{};
		dd.amount = 240.0f;
		dd.damageKind = static_cast<std::uint8_t>(Game::DamageKind::Magic);
		dd.isCrit = true;
		dd.targetFormId = 0;
		SpawnFloatingDamage(dd);
	}
}

extern "C" __declspec(dllexport) void* Elerium_RequestPluginAPI(std::uint32_t a_version)
{
	if (a_version == static_cast<std::uint32_t>(EleriumAPI::InterfaceVersion::V1)) {
		return static_cast<EleriumAPI::IVersion1*>(Elerium::API::EleriumApiServer::GetSingleton());
	}
	if (a_version == static_cast<std::uint32_t>(EleriumAPI::InterfaceVersion::V2)) {
		return static_cast<EleriumAPI::IVersion2*>(Elerium::API::EleriumApiServer::GetSingleton());
	}
	return nullptr;
}
