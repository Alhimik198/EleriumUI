// EleriumAPI::IVersion2: what other plugins can do with the Elerium windows and HUD.
// Providers are called on the render thread from a cache (once a second per form at most);
// events are queued to the main thread. Every entry point is noexcept and checks its input.

#include "API/EleriumApiServer.h"
#include "Core/MainTask.h"
#include "Game/Loadouts.h"
#include "Game/QuickSlots.h"
#include "HUD/IconRenderer.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "Utils/FormUtils.h"

namespace Elerium::API
{
	namespace
	{
		constexpr std::uint64_t kCacheMs = 1000;

		std::string Name(const char* a_s) { return a_s ? FormUtils::Trim(a_s) : std::string{}; }
		std::string Low(const char* a_s) { return FormUtils::ToLower(Name(a_s)); }
		ImVec4      V4(const EleriumAPI::ColorRGBA& a_c) { return ImVec4(a_c.r, a_c.g, a_c.b, a_c.a); }
	}

	void EmitUiEvent(EleriumAPI::UiEventType a_type, std::uint32_t a_formId, std::int32_t a_index, std::int32_t a_value)
	{
		EleriumAPI::UiEvent e{};
		e.type = a_type;
		e.formId = a_formId;
		e.index = a_index;
		e.value = a_value;
		EleriumApiServer::GetSingleton()->Emit(e);
	}

	// ---------------------------------------------------------------- providers

	bool EleriumApiServer::RegisterItemTooltipProvider(const char* a_pluginName, EleriumAPI::ItemTooltipFn a_fn, void* a_user) noexcept
	{
		try {
			const auto plugin = Name(a_pluginName);
			if (plugin.empty() || !a_fn) return false;
			std::scoped_lock lk(provMtx_);
			tooltipProviders_.push_back({ plugin, a_fn, a_user });
			tooltipCache_.clear();
			logger::info("[EleriumAPI] '{}' adds tooltip lines.", plugin);
			return true;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::RegisterItemBadgeProvider(const char* a_pluginName, EleriumAPI::ItemBadgeFn a_fn, void* a_user) noexcept
	{
		try {
			const auto plugin = Name(a_pluginName);
			if (plugin.empty() || !a_fn) return false;
			std::scoped_lock lk(provMtx_);
			badgeProviders_.push_back({ plugin, a_fn, a_user });
			badgeCache_.clear();
			hasBadges_.store(true, std::memory_order_release);
			logger::info("[EleriumAPI] '{}' adds marks on item cells.", plugin);
			return true;
		} catch (...) {
			return false;
		}
	}

	void EleriumApiServer::UnregisterProviders(const char* a_pluginName) noexcept
	{
		try {
			const auto plugin = Low(a_pluginName);
			std::scoped_lock lk(provMtx_);
			auto same = [&](const auto& a_p) { return FormUtils::ToLower(a_p.plugin) == plugin; };
			std::erase_if(tooltipProviders_, same);
			std::erase_if(badgeProviders_, same);
			std::erase_if(listeners_, same);
			tooltipCache_.clear();
			badgeCache_.clear();
			hasBadges_.store(!badgeProviders_.empty(), std::memory_order_release);
		} catch (...) {
		}
	}

	void EleriumApiServer::InvalidateItemCache(std::uint32_t a_formId) noexcept
	{
		try {
			std::scoped_lock lk(provMtx_);
			if (a_formId == 0) {
				tooltipCache_.clear();
				badgeCache_.clear();
			} else {
				tooltipCache_.erase(a_formId);
				badgeCache_.erase(a_formId);
			}
		} catch (...) {
		}
	}

	std::vector<ApiTooltipLine> EleriumApiServer::TooltipLines(std::uint32_t a_formId)
	{
		const std::uint64_t now = ::GetTickCount64();
		std::vector<TooltipProvider> provs;
		{
			std::scoped_lock lk(provMtx_);
			if (tooltipProviders_.empty() || a_formId == 0) return {};
			if (const auto it = tooltipCache_.find(a_formId); it != tooltipCache_.end() && now - it->second.at < kCacheMs) return it->second.value;
			provs = tooltipProviders_;
		}
		std::vector<ApiTooltipLine> out;
		for (const auto& p : provs) {
			EleriumAPI::TooltipLine lines[8]{};
			const std::uint32_t n = std::min<std::uint32_t>(p.fn(a_formId, lines, 8, p.user), 8);
			for (std::uint32_t i = 0; i < n; ++i) {
				lines[i].text[sizeof(lines[i].text) - 1] = '\0';
				if (lines[i].text[0]) out.push_back({ lines[i].text, V4(lines[i].color) });
			}
		}
		std::scoped_lock lk(provMtx_);
		tooltipCache_[a_formId] = { out, now };
		if (tooltipCache_.size() > 4096) tooltipCache_.clear();
		return out;
	}

	std::vector<EleriumAPI::ItemBadge> EleriumApiServer::Badges(std::uint32_t a_formId)
	{
		const std::uint64_t now = ::GetTickCount64();
		std::vector<BadgeProvider> provs;
		{
			std::scoped_lock lk(provMtx_);
			if (badgeProviders_.empty() || a_formId == 0) return {};
			if (const auto it = badgeCache_.find(a_formId); it != badgeCache_.end() && now - it->second.at < kCacheMs) return it->second.value;
			provs = badgeProviders_;
		}
		std::vector<EleriumAPI::ItemBadge> out;
		for (const auto& p : provs) {
			EleriumAPI::ItemBadge b{};
			if (p.fn(a_formId, &b, p.user)) {
				b.text[sizeof(b.text) - 1] = '\0';
				out.push_back(b);
			}
		}
		std::scoped_lock lk(provMtx_);
		badgeCache_[a_formId] = { out, now };
		if (badgeCache_.size() > 8192) badgeCache_.clear();
		return out;
	}

	// ---------------------------------------------------------------- icons

	bool EleriumApiServer::SetEffectIcon(std::uint32_t a_effectFormId, std::uint8_t a_iconId) noexcept
	{
		try {
			if (!a_effectFormId || a_iconId == 0 || a_iconId >= static_cast<std::uint8_t>(HUD::IconId::COUNT)) return false;
			HUD::SetRuntimeEffectIcon(a_effectFormId, static_cast<HUD::IconId>(a_iconId));
			return true;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::SetEffectIconByKey(std::uint32_t a_effectFormId, const char* a_iconKey) noexcept
	{
		try {
			if (!a_effectFormId || !a_iconKey) return false;
			const auto icon = HUD::IconFromKeyName(a_iconKey);
			if (icon == HUD::IconId::None) return false;
			HUD::SetRuntimeEffectIcon(a_effectFormId, icon);
			return true;
		} catch (...) {
			return false;
		}
	}

	// ---------------------------------------------------------------- events

	bool EleriumApiServer::RegisterEventCallback(const char* a_pluginName, EleriumAPI::UiEventFn a_fn, void* a_user) noexcept
	{
		try {
			const auto plugin = Name(a_pluginName);
			if (plugin.empty() || !a_fn) return false;
			std::scoped_lock lk(provMtx_);
			listeners_.push_back({ plugin, a_fn, a_user });
			logger::info("[EleriumAPI] '{}' listens to window events.", plugin);
			return true;
		} catch (...) {
			return false;
		}
	}

	void EleriumApiServer::Emit(const EleriumAPI::UiEvent& a_event)
	{
		{
			std::scoped_lock lk(provMtx_);
			if (listeners_.empty()) return;
		}
		Core::QueueMainTask([a_event]() {
			auto*                      self = EleriumApiServer::GetSingleton();
			std::vector<EventListener> ls;
			{
				std::scoped_lock lk(self->provMtx_);
				ls = self->listeners_;
			}
			for (const auto& l : ls) l.fn(a_event, l.user);
		});
	}

	// ---------------------------------------------------------------- state

	bool EleriumApiServer::IsMenuOpen() const noexcept { return UI::InventoryMenu::IsOpen(); }

	EleriumAPI::MenuPage EleriumApiServer::GetMenuPage() const noexcept
	{
		if (!UI::InventoryMenu::IsOpen()) return EleriumAPI::MenuPage::Closed;
		switch (UI::InventoryWindow::GetSingleton()->GetPage()) {
		case UI::InventoryWindow::Page::Magic: return EleriumAPI::MenuPage::Magic;
		case UI::InventoryWindow::Page::Craft: return EleriumAPI::MenuPage::Craft;
		case UI::InventoryWindow::Page::Favorites: return EleriumAPI::MenuPage::Favorites;
		default: return EleriumAPI::MenuPage::Items;
		}
	}

	// ---------------------------------------------------------------- HUD

	void EleriumApiServer::RequestHudHidden(const char* a_pluginName, const char* a_reason, bool a_hidden) noexcept
	{
		try {
			const auto key = Low(a_pluginName) + "::" + Low(a_reason);
			std::scoped_lock lk(hudMtx_);
			if (a_hidden) hudReasons_.insert(key);
			else hudReasons_.erase(key);
			hudHiddenCount_.store(static_cast<int>(hudReasons_.size()), std::memory_order_release);
		} catch (...) {
		}
	}

	bool EleriumApiServer::IsHudHidden() const noexcept { return HudHiddenByApi(); }

	std::vector<std::string> EleriumApiServer::HudHideReasons() const
	{
		std::scoped_lock lk(hudMtx_);
		return { hudReasons_.begin(), hudReasons_.end() };
	}

	void EleriumApiServer::RequestWidgetHidden(const char* a_pluginName, const char* a_widgetId, bool a_hidden) noexcept
	{
		try {
			const auto id = Low(a_widgetId);
			const auto plugin = Low(a_pluginName);
			if (id.empty()) return;
			std::scoped_lock lk(hudMtx_);
			auto& who = widgetHiders_[id];
			if (a_hidden) who.insert(plugin);
			else who.erase(plugin);
			if (who.empty()) {
				widgetHiders_.erase(id);
				hiddenWidgets_.erase(id);
			} else {
				hiddenWidgets_.insert(id);
			}
		} catch (...) {
		}
	}

	bool EleriumApiServer::IsWidgetHiddenByApi(std::string_view a_widgetId) const
	{
		std::scoped_lock lk(hudMtx_);
		if (hiddenWidgets_.empty()) return false;
		return hiddenWidgets_.contains(FormUtils::ToLower(a_widgetId));
	}

	// ---------------------------------------------------------------- quick slots / profiles

	std::int32_t  EleriumApiServer::GetQuickSlotCount() const noexcept { return Game::QuickSlots::kCount; }

	std::uint32_t EleriumApiServer::GetQuickSlot(std::int32_t a_index) const noexcept
	{
		if (a_index < 0 || a_index >= Game::QuickSlots::kCount) return 0;
		return Game::QuickSlots::GetSingleton()->Slot(a_index);
	}

	bool EleriumApiServer::SetQuickSlot(std::int32_t a_index, std::uint32_t a_formId) noexcept
	{
		try {
			if (a_index < 0 || a_index >= Game::QuickSlots::kCount) return false;
			auto* qs = Game::QuickSlots::GetSingleton();
			if (a_formId) {
				const auto* f = RE::TESForm::LookupByID(a_formId);
				if (!f || !qs->Accepts(f)) return false;
			}
			qs->Set(a_index, a_formId);
			return true;
		} catch (...) {
			return false;
		}
	}

	void EleriumApiServer::UseQuickSlot(std::int32_t a_index) noexcept
	{
		if (a_index < 0 || a_index >= Game::QuickSlots::kCount) return;
		Game::QuickSlots::GetSingleton()->RequestUse(a_index);
	}

	std::int32_t EleriumApiServer::GetActiveLoadout(std::int32_t a_row) const noexcept
	{
		if (a_row < 0 || a_row > 1) return -1;
		return Game::Loadouts::GetSingleton()->Active(static_cast<Game::LoadoutRow>(a_row));
	}

	void EleriumApiServer::SelectLoadout(std::int32_t a_row, std::int32_t a_index) noexcept
	{
		if (a_row < 0 || a_row > 1 || a_index < 0 || a_index >= Game::Loadouts::Profiles(static_cast<Game::LoadoutRow>(a_row))) return;
		Game::Loadouts::GetSingleton()->RequestSelect(static_cast<Game::LoadoutRow>(a_row), a_index);
	}

	// ---------------------------------------------------------------- compass

	bool EleriumApiServer::SetCompassMarker(const EleriumAPI::CompassMarkerDesc& a_desc) noexcept
	{
		try {
			const auto plugin = Name(a_desc.pluginName);
			const auto key = Low(a_desc.markerKey);
			if (plugin.empty() || key.empty()) return false;
			ApiCompassMarker m;
			m.plugin = plugin;
			m.label = a_desc.label ? a_desc.label : "";
			m.refFormId = a_desc.refFormId;
			m.x = a_desc.x;
			m.y = a_desc.y;
			m.z = a_desc.z;
			m.iconId = a_desc.iconId < static_cast<std::uint8_t>(HUD::IconId::COUNT) ? a_desc.iconId : 0;
			m.color = V4(a_desc.color);
			std::scoped_lock lk(hudMtx_);
			markers_[FormUtils::ToLower(plugin) + "::" + key] = std::move(m);
			return true;
		} catch (...) {
			return false;
		}
	}

	bool EleriumApiServer::RemoveCompassMarker(const char* a_pluginName, const char* a_markerKey) noexcept
	{
		try {
			std::scoped_lock lk(hudMtx_);
			return markers_.erase(Low(a_pluginName) + "::" + Low(a_markerKey)) > 0;
		} catch (...) {
			return false;
		}
	}

	std::vector<ApiCompassMarker> EleriumApiServer::CompassMarkers() const
	{
		std::scoped_lock lk(hudMtx_);
		std::vector<ApiCompassMarker> out;
		out.reserve(markers_.size());
		for (const auto& [k, m] : markers_) out.push_back(m);
		return out;
	}
}
