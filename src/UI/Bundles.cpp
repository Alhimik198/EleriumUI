#include "UI/Bundles.h"
#include "Core/Config.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/IconRenderer.h"
#include "HUD/SkinManager.h"
#include "HUD/TextureManager.h"
#include "UI/Localization.h"
#include "UI/MenuSkin.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "UI/WheelCombo.h"

namespace Elerium::UI
{
	namespace
	{
		std::filesystem::path Root() { return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI"; }

		std::string Str(const nlohmann::json& a_j, const char* a_k)
		{
			return a_j.contains(a_k) && a_j[a_k].is_string() ? a_j[a_k].get<std::string>() : std::string{};
		}
		void Lang(const nlohmann::json& a_j, const char* a_k, std::string& a_en, std::string& a_ru)
		{
			if (!a_j.contains(a_k)) return;
			const auto& v = a_j[a_k];
			if (v.is_string()) a_en = a_ru = v.get<std::string>();
			else if (v.is_object()) {
				a_en = Str(v, "en");
				a_ru = Str(v, "ru");
				if (a_ru.empty()) a_ru = a_en;
				if (a_en.empty()) a_en = a_ru;
			}
		}
		bool Exists(const std::filesystem::path& a_p)
		{
			std::error_code ec;
			return std::filesystem::exists(a_p, ec);
		}
		bool Ru() { return std::string_view(Tr("en", "ru")) == "ru"; }
	}

	BundleManager* BundleManager::GetSingleton()
	{
		static BundleManager instance;
		return &instance;
	}

	const std::vector<BundleInfo>& BundleManager::List(bool a_rescan)
	{
		if (scanned_ && !a_rescan) return list_;
		// begun at start: long done by now, as a rule
		Found f = reading_.valid() ? reading_.get() : Found{};
		if (scanned_ || a_rescan || f.bundles.empty()) f = Read();
		scanned_ = true;
		list_ = std::move(f.bundles);
		packs_ = std::move(f.packs);
		return list_;
	}

	void BundleManager::Preload()
	{
		std::promise<Found> p;
		reading_ = p.get_future();
		std::thread([p = std::move(p)]() mutable {
			Found f;
			try {
				f = Read();
			} catch (const std::exception& e) {
				logger::warn("[Bundles] read ahead: {}", e.what());
			}
			p.set_value(std::move(f));
			try {
				// the lists Studio shows first: it asked every preset's file whether it is a ready-made one
				auto* engine = HUD::HudLayoutEngine::GetSingleton();
				for (const auto& n : engine->ListPresets()) (void)engine->IsStockPreset(n);
				(void)HUD::SkinManager::GetSingleton()->ListSkins();
				(void)AvailableLanguages();
			} catch (const std::exception& e) {
				logger::warn("[Bundles] lists read ahead: {}", e.what());
			}
		}).detach();
	}

	BundleManager::Found BundleManager::Read()
	{
		Found out;
		auto& list_ = out.bundles;
		out.packs = IconPacks();
		std::error_code ec;
		for (const auto& d : std::filesystem::directory_iterator(Root() / "Bundles", ec)) {
			if (!d.is_directory()) continue;
			const auto file = d.path() / "bundle.json";
			if (!Exists(file)) continue;
			try {
				std::ifstream in(file, std::ios::binary);
				const auto    j = nlohmann::json::parse(in, nullptr, true, true);
				if (Str(j, "format") != "EleriumBundle") continue;
				BundleInfo b;
				b.id = Str(j, "id");
				if (b.id.empty()) b.id = FormUtils::PathToUtf8(d.path().filename());
				Lang(j, "name", b.nameEn, b.nameRu);
				Lang(j, "description", b.descEn, b.descRu);
				if (b.nameEn.empty()) b.nameEn = b.nameRu = b.id;
				b.author = Str(j, "author");
				if (j.contains("tags") && j["tags"].is_array()) {
					for (const auto& t : j["tags"]) {
						if (t.is_string()) b.tags.push_back(t.get<std::string>());
					}
				}
				b.hudPreset = Str(j, "hudPreset");
				b.hudSkin = Str(j, "hudSkin");
				b.menuSkin = Str(j, "menuSkin");
				b.iconPack = Str(j, "iconPack");
				b.compassSet = Str(j, "compassSet");
				if (Exists(d.path() / "preview.png")) b.preview = std::format("SKSE/Plugins/EleriumUI/Bundles/{}/preview.png", FormUtils::PathToUtf8(d.path().filename()));
				auto need = [&](const std::string& a_name, const std::filesystem::path& a_p) {
					if (!a_name.empty() && !Exists(a_p)) b.missing.push_back(FormUtils::PathToUtf8(a_p.lexically_relative(Root())));
				};
				need(b.hudPreset, Root() / "Presets" / (b.hudPreset + ".json"));
				need(b.hudSkin, Root() / "Skins" / (b.hudSkin + ".json"));
				need(b.menuSkin, Root() / "MenuSkins" / (b.menuSkin + ".json"));
				need(b.iconPack, Root() / "IconPacks" / b.iconPack);
				list_.push_back(std::move(b));
			} catch (const std::exception& e) {
				logger::warn("[Bundles] {} not read: {}", FormUtils::PathToUtf8(file), e.what());
			}
		}
		std::ranges::sort(list_, [](const BundleInfo& a, const BundleInfo& b) { return a.id < b.id; });
		logger::info("[Bundles] {} bundle(s).", list_.size());
		return out;
	}

	std::vector<std::string> BundleManager::IconPacks()
	{
		std::vector<std::string> out;
		std::error_code          ec;
		for (const auto& d : std::filesystem::directory_iterator(Root() / "IconPacks", ec)) {
			if (d.is_directory()) out.push_back(FormUtils::PathToUtf8(d.path().filename()));
		}
		std::ranges::sort(out);
		return out;
	}

	void BundleManager::SetIconPack(std::string_view a_pack)
	{
		const std::string pack = FormUtils::SanitizeFilename(std::string(a_pack));
		HUD::TextureManager::GetSingleton()->SetIconPack(pack);
		Core::ConfigManager::GetSingleton()->Update([pack](Core::PluginConfig& c) { c.iconPack = pack; });
	}

	bool BundleManager::Apply(const BundleInfo& a_b, std::string& a_msg)
	{
		std::string parts;
		bool        ok = true;
		if (!a_b.hudPreset.empty()) {
			std::string m;
			if (auto* engine = HUD::HudLayoutEngine::GetSingleton(); engine->LoadPreset(a_b.hudPreset, m)) {
				parts += Tr("HUD ", "HUD ");
				// a bundle may pair the preset with another HUD skin or compass marker set than its own
				const std::string skinNow = engine->GetPresetCopy().activeSkin;
				if (!a_b.compassSet.empty()) {
					engine->WithPresetWrite([&](HUD::HudPreset& p) {
						for (auto& w : p.widgets) {
							if (w.kind == HUD::WidgetKind::CompassStrip) w.compassOpts.markerSet = a_b.compassSet;
						}
					}, false);
				}
				if (!a_b.hudSkin.empty() && !FormUtils::IEquals(skinNow, a_b.hudSkin)) {
					std::string sm;
					if (!engine->ApplySkinPack(a_b.hudSkin, sm)) logger::warn("[Bundles] '{}': skin: {}", a_b.id, sm);
				}
			} else {
				ok = false;
				logger::warn("[Bundles] '{}': preset: {}", a_b.id, m);
			}
		}
		if (!a_b.menuSkin.empty()) {
			if (MenuSkinManager::GetSingleton()->Load(a_b.menuSkin)) parts += Tr("windows ", "окна ");
			else ok = false;
		}
		if (!a_b.iconPack.empty() && Exists(Root() / "IconPacks" / a_b.iconPack)) {
			SetIconPack(a_b.iconPack);
			parts += Tr("icons ", "значки ");
		}
		Core::ConfigManager::GetSingleton()->Update([id = a_b.id](Core::PluginConfig& c) { c.activeBundle = id; });
		a_msg = std::format("{} '{}': {}", ok ? Tr("Applied", "Применён") : Tr("Applied in part", "Применён частично"), Ru() ? a_b.nameRu : a_b.nameEn, parts);
		logger::info("[Bundles] applied '{}' ({}).", a_b.id, parts);
		return ok;
	}

	std::string BundleManager::Current()
	{
		const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		const auto& list = List();
		const auto  it = std::ranges::find(list, cfg.activeBundle, &BundleInfo::id);
		if (cfg.activeBundle.empty() || it == list.end()) return {};
		if (!it->menuSkin.empty() && !FormUtils::IEquals(it->menuSkin, cfg.menuSkin)) return {};
		if (!it->hudPreset.empty()) {
			const auto pub = HUD::HudLayoutEngine::GetSingleton()->GetPublished();
			if (!pub || (!FormUtils::IEquals(pub->preset.name, it->hudPreset) && !FormUtils::IEquals(pub->preset.basedOn, it->hudPreset))) return {};
		}
		return it->id;
	}

	void BundleManager::DrawTiles()
	{
		const auto& list = List();
		const auto  active = Current();
		const bool  ru = Ru();
		const float gap = ImGui::GetStyle().ItemSpacing.x;
		const float avail = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
		const int   cols = std::max(2, static_cast<int>((avail + gap) / (150.0f * ImGui::GetFontSize() / 17.5f + gap)));
		const float w = std::floor((avail - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
		const ImVec2 pic(w, std::floor(w * 9.0f / 16.0f));
		const float  text = ImGui::GetTextLineHeight();
		const float  tile = pic.y + text + 6.0f;
		const BundleInfo* chosen = nullptr;
		if (ImGui::BeginChild("##tiles", ImVec2(0.0f, (tile + ImGui::GetStyle().ItemSpacing.y) * 2.3f), ImGuiChildFlags_ResizeY)) {
			int i = 0;
			for (const auto& b : list) {
				if (i++ % cols) ImGui::SameLine();
				ImGui::PushID(b.id.c_str());
				const ImVec2 p = ImGui::GetCursorScreenPos();
				if (ImGui::InvisibleButton("##tile", ImVec2(w, tile))) chosen = &b;
				const bool hov = ImGui::IsItemHovered(), on = b.id == active;
				auto*      dl = ImGui::GetWindowDrawList();
				const ImVec2 q(p.x + pic.x, p.y + pic.y);
				dl->AddRectFilled(p, q, IM_COL32(12, 11, 10, 220), 3.0f);
				if (const auto tex = b.preview.empty() ? HUD::CachedTexture{} : HUD::TextureManager::GetSingleton()->GetIfReady(b.preview); tex.srv) dl->AddImage(tex.texId, p, q);
				ImVec4 edge = on || hov ? Theme::kAccent : Theme::kMuted;
				edge.w = on ? 1.0f : hov ? 0.8f : 0.3f;
				dl->AddRect(p, q, ImGui::ColorConvertFloat4ToU32(edge), 3.0f, 0, on ? 2.5f : 1.0f);
				const char* name = ru ? b.nameRu.c_str() : b.nameEn.c_str();
				dl->PushClipRect(ImVec2(p.x, q.y), ImVec2(q.x, p.y + tile + 2.0f), true);
				dl->AddText(ImVec2(p.x + 2.0f, q.y + 3.0f), ImGui::ColorConvertFloat4ToU32(on ? Theme::kAccent : Theme::kText), name);
				dl->PopClipRect();
				if (hov) {
					ImGui::BeginTooltip();
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
					ImGui::TextUnformatted(name);
					ImGui::TextColored(Theme::kMuted, "%s", ru ? b.descRu.c_str() : b.descEn.c_str());
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();
		if (chosen) Apply(*chosen, msg_);
		if (!msg_.empty()) ImGui::TextColored(Theme::kGood, "%s", msg_.c_str());
	}

	void BundleManager::DrawPanel()
	{
		const auto& list = List();
		const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		const float unit = ImGui::GetFontSize() / 17.5f;
		if (ImGui::Button(Tr("Rescan", "Обновить список"))) List(true);
		ImGui::SameLine();
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(Theme::kMuted, "%s", Tr("A bundle sets the HUD preset, the window skin and the icons at once.", "Набор сразу ставит пресет HUD, скин окон и значки."));
		ImGui::PopTextWrapPos();
		if (!msg_.empty()) ImGui::TextColored(Theme::kAccent, "%s", msg_.c_str());
		// the icon pack on its own
		{
			const auto& packs = packs_;
			ImGui::SetNextItemWidth(200.0f * unit);
			if (UI::BeginComboW(Tr("Icon pack", "Пак значков"), cfg.iconPack.empty() ? Tr("(Icons folder as it is)", "(папка Icons как есть)") : cfg.iconPack.c_str())) {
				if (UI::ComboItem(Tr("(Icons folder as it is)", "(папка Icons как есть)"), cfg.iconPack.empty())) SetIconPack("");
				for (const auto& p : packs) {
					if (UI::ComboItem(p.c_str(), p == cfg.iconPack)) SetIconPack(p);
				}
				UI::EndComboW();
			}
		}
		ImGui::Separator();
		const bool ru = Ru();
		const auto current = Current();
		ImGui::BeginChild("##bundles", ImVec2(0, 330.0f * unit), ImGuiChildFlags_ResizeY);
		for (const auto& b : list) {
			ImGui::PushID(b.id.c_str());
			const bool active = b.id == current;
			ImGui::BeginGroup();
			if (!b.preview.empty()) {
				const auto tex = HUD::TextureManager::GetSingleton()->GetIfReady(b.preview);
				if (tex.srv) {
					ImGui::Image(tex.texId, ImVec2(160.0f * unit, 90.0f * unit));
					ImGui::SameLine();
				}
			}
			ImGui::BeginGroup();
			ImGui::TextColored(active ? Theme::kAccent : Theme::kText, "%s%s", ru ? b.nameRu.c_str() : b.nameEn.c_str(), active ? Tr("  (current)", "  (текущий)") : "");
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(120.0f, ImGui::GetContentRegionAvail().x - 10));
			ImGui::TextColored(Theme::kMuted, "%s", ru ? b.descRu.c_str() : b.descEn.c_str());
			ImGui::PopTextWrapPos();
			std::string tags;
			for (const auto& t : b.tags) tags += (tags.empty() ? "" : ", ") + t;
			if (!tags.empty() || !b.author.empty()) ImGui::TextColored(Theme::kMuted, "%s%s%s", tags.c_str(), tags.empty() || b.author.empty() ? "" : "  ·  ", b.author.c_str());
			for (const auto& m : b.missing) ImGui::TextColored(Theme::kBad, "%s %s", Tr("missing:", "нет файла:"), m.c_str());
			if (ImGui::Button(Tr("Apply", "Применить"))) Apply(b, msg_);
			ImGui::EndGroup();
			ImGui::EndGroup();
			ImGui::Separator();
			ImGui::PopID();
		}
		if (list.empty()) ImGui::TextColored(Theme::kMuted, "%s", Tr("No bundles in Data/SKSE/Plugins/EleriumUI/Bundles.", "Нет наборов в Data/SKSE/Plugins/EleriumUI/Bundles."));
		ImGui::EndChild();
	}
}
