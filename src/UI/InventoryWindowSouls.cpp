#include "InventoryWindowShared.h"
#include "API/SoulCollectorAPI.h"

// The "Soul Bestiary" panel tab: Soul Collector's bestiary through its header-only API
// (include/API/SoulCollectorAPI.h, Soul Collector's own header). No Soul Collector, or one older than
// API v1: the tab is not shown and nothing here runs.

namespace Elerium::UI
{
	namespace
	{
		struct SoulsState
		{
			std::vector<SoulCollectorAPI::EntryInfo> entries;  // discovery order
			std::uint32_t                            count{ 0xFFFFFFFFu };
			float                                    sinceRead{ 0.0f };
			std::string                              selected;  // EntryInfo::key
			std::string                              category;  // "" all, else a category id
			std::string                              group;     // people only: "" all
			bool                                     uniqueOnly{ false };
		};
		SoulsState& SS()
		{
			static SoulsState s;
			return s;
		}

		std::atomic<std::uint32_t> g_soulsNew{ 0 };      // entries caught since the tab was last looked at
		std::atomic<bool>          g_soulsDirty{ true };

		void OnNewSoulEntry(const char*, void*)
		{
			g_soulsNew.fetch_add(1, std::memory_order_acq_rel);
			g_soulsDirty.store(true, std::memory_order_release);
		}

		const SoulCollectorAPI::Interface* SoulsApi()
		{
			// looked up once the game runs (Soul Collector is loaded long before any inventory opens)
			static const SoulCollectorAPI::Interface* api = []() {
				const auto* a = SoulCollectorAPI::Get();
				if (a) {
					a->AddNewEntryListener(&OnNewSoulEntry, nullptr);
					logger::info("[Souls] Soul Collector API v{}: the Soul Bestiary tab is on.", a->version);
				}
				return a;
			}();
			return api;
		}

		constexpr const char* kCategories[] = { "animals", "predators", "undead", "daedra", "dragons", "dwarven", "people", "other" };

		const char* CollectionLabel(const SoulCollectorAPI::Interface* a_api, const std::string& a_id)
		{
			const char* l = a_api->GetCollectionLabel ? a_api->GetCollectionLabel(a_id.c_str()) : nullptr;
			return l && *l ? l : a_id.c_str();
		}
	}

	bool InventoryWindow::SoulsAvailable()
	{
		return SoulsApi() != nullptr;
	}

	void InventoryWindow::RenderSoulsPane(float a_width, float a_height)
	{
		const auto* api = SoulsApi();
		if (!api) return;
		auto& s = SS();
		g_soulsNew.store(0, std::memory_order_release);  // looked at

		// the list: read again when an entry is added (the listener), the count changes, or now and then
		// (counts of known entries go up without a new entry)
		s.sinceRead += ImGui::GetIO().DeltaTime;
		const std::uint32_t n = api->GetEntryCount();
		if (n != s.count || s.sinceRead > 2.0f || g_soulsDirty.exchange(false, std::memory_order_acq_rel)) {
			s.entries.clear();
			s.entries.reserve(n);
			for (std::uint32_t i = 0; i < n; ++i) {
				SoulCollectorAPI::EntryInfo e{};
				if (api->GetEntry(i, &e)) {
					e.key[sizeof(e.key) - 1] = e.name[sizeof(e.name) - 1] = e.race[sizeof(e.race) - 1] = '\0';
					e.category[sizeof(e.category) - 1] = e.group[sizeof(e.group) - 1] = e.location[sizeof(e.location) - 1] = '\0';
					s.entries.push_back(e);
				}
			}
			s.count = n;
			s.sinceRead = 0.0f;
		}

		ImGui::BeginChild("##invsouls", ImVec2(a_width, a_height), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
		const float w = ImGui::GetContentRegionAvail().x;
		const float sp = ImGui::GetStyle().ItemSpacing.y;

		if (s.entries.empty()) {
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
			ImGui::TextColored(Theme::kMuted, "%s", Tr("No souls caught yet. Every soul trapped in a gem is written here.",
				"Пока не поймано ни одной души. Сюда записывается каждая душа, пойманная в камень."));
			ImGui::PopTextWrapPos();
		}

		// --- filters: the collection (only those with entries), people's groups, unique only
		std::array<int, std::size(kCategories)> perCat{};
		std::vector<std::string>                groups;
		for (const auto& e : s.entries) {
			for (std::size_t c = 0; c < std::size(kCategories); ++c) {
				if (std::strcmp(e.category, kCategories[c]) == 0) ++perCat[c];
			}
			if (std::strcmp(e.category, "people") == 0 && e.group[0] && std::find(groups.begin(), groups.end(), e.group) == groups.end()) groups.emplace_back(e.group);
		}
		if (!s.entries.empty()) {
			char preview[160];
			if (s.category.empty()) std::snprintf(preview, sizeof(preview), "%s  (%zu)", Tr("All", "Все"), s.entries.size());
			else std::snprintf(preview, sizeof(preview), "%s", CollectionLabel(api, s.category));
			const bool people = s.category == "people" && !groups.empty();
			const float comboW = people ? std::floor((w - 8.0f) * 0.5f) : w;
			ImGui::SetNextItemWidth(comboW);
			if (ImGui::BeginCombo("##soulcat", preview)) {
				char lbl[160];
				std::snprintf(lbl, sizeof(lbl), "%s  (%zu)", Tr("All", "Все"), s.entries.size());
				if (ImGui::Selectable(lbl, s.category.empty())) s.category.clear(), s.group.clear();
				for (std::size_t c = 0; c < std::size(kCategories); ++c) {
					if (!perCat[c]) continue;
					std::snprintf(lbl, sizeof(lbl), "%s  (%d)##%s", CollectionLabel(api, kCategories[c]), perCat[c], kCategories[c]);
					if (ImGui::Selectable(lbl, s.category == kCategories[c])) s.category = kCategories[c], s.group.clear();
				}
				ImGui::EndCombo();
			}
			if (people) {
				ImGui::SameLine(0.0f, 8.0f);
				ImGui::SetNextItemWidth(w - comboW - 8.0f);
				if (ImGui::BeginCombo("##soulgrp", s.group.empty() ? Tr("All", "Все") : CollectionLabel(api, s.group))) {
					if (ImGui::Selectable(Tr("All", "Все"), s.group.empty())) s.group.clear();
					for (const auto& g : groups) {
						if (ImGui::Selectable(CollectionLabel(api, g), s.group == g)) s.group = g;
					}
					ImGui::EndCombo();
				}
			}
			ImGui::Checkbox(Tr("Unique only", "Только уникальные"), &s.uniqueOnly);
		}

		// --- the list, the card of the chosen one, the buttons
		const float lineH = ImGui::GetTextLineHeightWithSpacing();
		const float btnH = ImGui::GetFrameHeight();
		const float cardH = lineH * 5.0f + 14.0f;
		const float footH = btnH * 2.0f + sp * 2.0f + 4.0f;
		const float listH = std::max(lineH * 3.0f, ImGui::GetContentRegionAvail().y - cardH - footH - sp * 2.0f);
		const SoulCollectorAPI::EntryInfo* sel = nullptr;
		if (!s.entries.empty()) {
			ImGui::BeginChild("##soullist", ImVec2(w, listH), ImGuiChildFlags_Borders);
			const float lw = ImGui::GetContentRegionAvail().x;
			for (const auto& e : s.entries) {
				if (!s.category.empty() && s.category != e.category) continue;
				if (!s.group.empty() && s.group != e.group) continue;
				if (s.uniqueOnly && !e.unique) continue;
				const bool on = s.selected == e.key;
				ImGui::PushID(e.key);
				if (ImGui::Selectable("##soul", on, ImGuiSelectableFlags_None, ImVec2(lw, 0.0f))) s.selected = e.key;
				const ImVec2 r0 = ImGui::GetItemRectMin();
				auto*        dl = ImGui::GetWindowDrawList();
				dl->AddText(r0, e.unique ? Col(kGoldText) : ImGui::GetColorU32(ImGuiCol_Text), e.name);
				char cnt[24];
				std::snprintf(cnt, sizeof(cnt), "x%u", e.count);
				const float cw = ImGui::CalcTextSize(cnt).x;
				dl->AddText(ImVec2(r0.x + lw - cw - 4.0f, r0.y), Col(Theme::kMuted), cnt);
				ImGui::PopID();
			}
			ImGui::EndChild();
			for (const auto& e : s.entries) {
				if (s.selected == e.key) sel = &e;
			}
		}

		if (sel) {
			ImGui::BeginChild("##soulcard", ImVec2(w, cardH), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
			ImGui::TextColored(sel->unique ? kGoldText : Theme::kText, "%s", sel->name);
			if (sel->unique) {
				ImGui::SameLine();
				ImGui::TextColored(kGoldText, "(%s)", Tr("unique", "уникальный"));
			}
			ImGui::TextColored(Theme::kMuted, "%s, %s %u, %s", sel->race, Tr("level", "уровень"), static_cast<unsigned>(sel->level),
				sel->isNPC ? Tr("character", "персонаж") : Tr("creature", "существо"));
			ImGui::TextColored(Theme::kMuted, "%s: %u", Tr("Souls caught", "Поймано душ"), sel->count);
			ImGui::TextColored(Theme::kMuted, "%s: %d", Tr("First caught on day", "Впервые поймана в день"), static_cast<int>(std::floor(sel->firstDay)) + 1);
			if (sel->location[0]) ImGui::TextColored(Theme::kMuted, "%s: %s", Tr("Where", "Где"), sel->location);
			ImGui::EndChild();
		} else if (!s.entries.empty()) {
			ImGui::Dummy(ImVec2(w, cardH));
		}

		const float half = std::floor((w - 8.0f) * 0.5f);
		ImGui::BeginDisabled(!sel);
		if (ImGui::Button(Tr("Summon exhibit", "Призвать экспонат"), ImVec2(half, 0.0f)) && sel) api->SummonExhibit(sel->key);
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("%s", Tr("Calls the chosen soul to your side; Soul Collector says so when you have too many out.",
				"Призывает выбранную душу к вам; Soul Collector сообщит, если призванных слишком много."));
		}
		ImGui::SameLine(0.0f, 8.0f);
		const std::uint32_t active = api->GetActiveSummonCount();
		char dismiss[96];
		std::snprintf(dismiss, sizeof(dismiss), "%s  (%u)###souldismiss", Tr("Dismiss all", "Отпустить всех"), active);
		ImGui::BeginDisabled(active == 0);
		if (ImGui::Button(dismiss, ImVec2(w - half - 8.0f, 0.0f))) ImGui::OpenPopup("##soulsdismiss");
		ImGui::EndDisabled();
		if (ImGui::Button(Tr("Open full bestiary", "Открыть весь бестиарий"), ImVec2(w, 0.0f))) api->OpenBestiary();

		if (ImGui::BeginPopupModal("##soulsdismiss", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
			ImGui::PushTextWrapPos(420.0f);
			ImGui::TextUnformatted(Tr("Dismiss every summoned soul? Allies called from soul gems leave too, and they are gone for good. Exhibits pinned in the Hall of Souls stay.",
				"Отпустить все призванные души? Союзники, вызванные из камней душ, тоже уйдут, и уйдут навсегда. Экспонаты, закреплённые в Зале душ, останутся."));
			ImGui::PopTextWrapPos();
			ImGui::Spacing();
			if (ImGui::Button(Tr("Dismiss all", "Отпустить всех"), ImVec2(160.0f * Big(), 0))) {
				api->DismissAll();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button(Tr("Cancel", "Отмена"), ImVec2(120.0f * Big(), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
		ImGui::EndChild();
	}

	std::uint32_t InventoryWindow::SoulsNewCount()
	{
		return SoulsApi() ? g_soulsNew.load(std::memory_order_acquire) : 0;
	}
}
