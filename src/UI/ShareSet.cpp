#include "UI/ShareSet.h"
#include "Core/Config.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/SkinManager.h"
#include "UI/Bundles.h"
#include "UI/InventoryLayout.h"
#include "UI/Localization.h"
#include "UI/MenuSkin.h"
#include "UI/OverlayRenderer.h"
#include "UI/Theme.h"
#include "UI/Themes.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"

namespace Elerium::UI
{
	namespace
	{
		using Json = nlohmann::json;
		constexpr std::uintmax_t kMaxFile = 16u * 1024u * 1024u;
		constexpr const char*    kExt = ".elerium";

		bool ReadJson(const std::filesystem::path& a_p, Json& a_out)
		{
			std::error_code ec;
			const auto      size = std::filesystem::file_size(a_p, ec);
			if (ec || size > kMaxFile) return false;
			std::ifstream     in(a_p, std::ios::binary);
			const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			a_out = Json::parse(raw, nullptr, false, true);
			return a_out.is_object();
		}

		std::string Str(const Json& a_j, const char* a_k)
		{
			const auto it = a_j.find(a_k);
			return it != a_j.end() && it->is_string() ? it->get<std::string>() : std::string{};
		}

		// Pictures are named relative to the Textures / Icons folders. A path of the author's own disk means
		// nothing elsewhere (and tells their folder names), a network one would make the game call another computer:
		// both are dropped, on the way out and on the way in.
		int DropOutsidePaths(Json& a_j, int a_depth = 0)
		{
			int n = 0;
			if (a_depth > 64) {
				a_j = nullptr;
				return 1;
			}
			if (a_j.is_string()) {
				const auto s = a_j.get<std::string>();
				bool       out = !s.empty() && (s[0] == '/' || s[0] == '\\' || (s.size() > 2 && s[1] == ':' && (s[2] == '/' || s[2] == '\\')));
				for (std::size_t i = 0; !out && i < s.size();) {
					auto e = s.find_first_of("/\\", i);
					if (e == std::string::npos) e = s.size();
					out = s.compare(i, e - i, "..") == 0;
					i = e + 1;
				}
				if (out) {
					a_j = "";
					++n;
				}
			} else if (a_j.is_structured()) {
				for (auto& v : a_j) n += DropOutsidePaths(v, a_depth + 1);
			}
			return n;
		}

		// the same but for what says who and when
		Json Body(Json a_j)
		{
			if (a_j.is_object()) {
				for (const char* k : { "name", "author", "savedAt", "stock", "basedOn", "description" }) a_j.erase(k);
			}
			return a_j;
		}

		std::string CleanName(std::string_view a_s) { return FormUtils::SanitizeFilename(FormUtils::TruncateUtf8(a_s, 80, "")); }

		// Puts a part of the set among the player's files: under its own name when that is free or holds the same
		// thing, else "Name 2"... Returns the name it has now; empty: not written.
		std::string Place(const char* a_sub, const std::string& a_name, Json a_body, Json (*a_asRead)(Json) = nullptr)
		{
			const std::string base = CleanName(a_name);
			if (base.empty() || !a_body.is_object()) return {};
			for (int i = 1; i < 1000; ++i) {
				const std::string name = i == 1 ? base : std::format("{} {}", base, i);
				const auto        rel = UserFiles::Json(a_sub, name);
				if (UserFiles::Exists(rel)) {
					Json have;
					if (ReadJson(UserFiles::Find(rel), have) && Body(a_asRead ? a_asRead(std::move(have)) : std::move(have)) == Body(a_body)) return name;
					continue;
				}
				if (a_body.contains("name")) a_body["name"] = name;
				return FormUtils::WriteTextFileAtomic(UserFiles::Own(rel), a_body.dump(2, ' ', false, Json::error_handler_t::replace)) ? name : std::string{};
			}
			return {};
		}
	}

	ShareSet* ShareSet::GetSingleton()
	{
		static ShareSet instance;
		return &instance;
	}

	bool ShareSet::Export(std::string_view a_name, std::string& a_msg)
	{
		const std::string name = CleanName(a_name);
		if (name.empty()) {
			a_msg = Tr("Give the set a name.", "Дайте набору имя.");
			return false;
		}
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		auto       preset = HUD::HudLayoutEngine::GetSingleton()->GetPresetCopy();
		Json       j;
		j["format"] = "EleriumSet";
		j["version"] = 1;
		j["name"] = name;
		j["made"] = FormUtils::FormatTimestampNow();
		j["mod"] = ELERIUM_VERSION_STRING;
		if (preset.stock) preset.basedOn = preset.name;
		preset.stock = false;
		j["hudPreset"] = { { "name", preset.name }, { "file", HUD::PresetToJson(preset) } };
		auto part = [&](const char* a_key, const char* a_sub, const std::string& a_part) {
			Json f;
			if (!a_part.empty() && ReadJson(UserFiles::Find(UserFiles::Json(a_sub, a_part)), f)) j[a_key] = { { "name", a_part }, { "file", std::move(f) } };
		};
		part("hudSkin", "Skins", preset.activeSkin);
		part("menuSkin", "MenuSkins", cfg.menuSkin);
		part("tweenSkin", "MenuSkins", cfg.tweenSkin);
		part("inventoryLayout", "InventoryLayouts", cfg.inventoryLayout);
		j["iconPack"] = cfg.iconPack;
		j["windowStyle"] = cfg.uiTheme;
		const int  dropped = DropOutsidePaths(j);
		const auto file = UserFiles::Own(std::filesystem::path("Sets") / FormUtils::Utf8ToPath(name + kExt));
		if (!FormUtils::WriteTextFileAtomic(file, j.dump(1, ' ', false, Json::error_handler_t::replace))) {
			a_msg = Tr("The file could not be written.", "Не удалось записать файл.");
			return false;
		}
		scanned_ = false;
		a_msg = std::format("{} {}{}", Tr("Saved:", "Сохранено:"), name, kExt);
		if (dropped) a_msg += std::string("\n") + Tr("Pictures from outside the mod's folders are not in it.", "Картинки не из папок мода в него не вошли.");
		logger::info("[Sets] saved '{}'.", name);
		return true;
	}

	const std::vector<ShareSet::Entry>& ShareSet::Files(bool a_rescan)
	{
		if (a_rescan || !scanned_) Scan();
		return list_;
	}

	bool ShareSet::Read(const std::filesystem::path& a_file, nlohmann::json& a_out) { return ReadJson(a_file, a_out) && Str(a_out, "format") == "EleriumSet"; }

	bool ShareSet::Import(const std::filesystem::path& a_file, std::string& a_msg, int a_parts)
	{
		const bool layout = a_parts & Themes::kLayout, colours = a_parts & Themes::kColours, windows = a_parts & Themes::kWindows, icons = a_parts & Themes::kIcons;
		Json j;
		if (!ReadJson(a_file, j) || Str(j, "format") != "EleriumSet") {
			a_msg = Tr("This is not a set of Elerium UI.", "Это не набор Elerium UI.");
			return false;
		}
		if (const auto v = j.find("version"); v == j.end() || !v->is_number_integer() || v->get<int>() > 1) {
			a_msg = Tr("The set was made by a newer version of Elerium UI.", "Набор сделан более новой версией Elerium UI.");
			return false;
		}
		DropOutsidePaths(j);
		auto*       engine = HUD::HudLayoutEngine::GetSingleton();
		auto*       cm = Core::ConfigManager::GetSingleton();
		std::string failed;
		auto        fail = [&](const char* a_what) { failed += (failed.empty() ? "" : ", ") + std::string(a_what); };
		// a part's file, when the set has it
		auto body = [&](const char* a_key, std::string& a_name) -> Json {
			const auto it = j.find(a_key);
			if (it == j.end() || !it->is_object() || !it->contains("file") || !(*it)["file"].is_object()) return nullptr;
			a_name = Str(*it, "name");
			return (*it)["file"];
		};

		// --- the HUD: read as a preset first, so that nothing broken gets a file. The skin's colours are in the
		// preset already; its file goes along to be chosen for other presets.
		std::string name;
		if (Json f = body("hudSkin", name); (layout || colours) && f.is_object() && !Place("Skins", name, std::move(f)).empty()) HUD::SkinManager::GetSingleton()->InvalidateSkinList();
		if (Json f = body("hudPreset", name); colours && !layout && f.is_object()) {
			// its colours only, on the widgets there are
			try {
				const auto skin_ = HUD::SkinManager::SkinOf(HUD::PresetFromJson(f, CleanName(name)));
				engine->WithPresetWrite([&](HUD::HudPreset& p) { HUD::SkinManager::GetSingleton()->ApplySkinToPreset(p, skin_); });
			} catch (const Json::exception& e) {
				logger::warn("[Sets] the preset of '{}': {}", FormUtils::PathToUtf8(a_file.filename()), e.what());
				fail(Tr("the HUD's colours", "цвета HUD"));
			}
		}
		if (Json f = body("hudPreset", name); layout && f.is_object()) {
			bool ok = false;
			try {
				auto p = HUD::PresetFromJson(f, CleanName(name));
				p.stock = false;
				if (!p.widgets.empty()) {
					engine->FlushPresetIfDirty();
					// a ready-made preset as it came: that one, not a copy of it
					const auto placed = Place("Presets", name, HUD::PresetToJson(p), [](Json f) {
						try {
							return HUD::PresetToJson(HUD::PresetFromJson(f));  // a file may leave out what is as by default
						} catch (const Json::exception&) {
							return Json{};
						}
					});
					engine->InvalidatePresetList();
					std::string m;
					ok = !placed.empty() && engine->LoadPreset(placed, m);
				}
			} catch (const Json::exception& e) {
				logger::warn("[Sets] the preset of '{}': {}", FormUtils::PathToUtf8(a_file.filename()), e.what());
			}
			if (!ok) fail(Tr("the HUD preset", "пресет HUD"));
		}

		// --- the windows
		auto* ms = MenuSkinManager::GetSingleton();
		auto  skin = [&](const char* a_key) -> std::string {
			std::string n;
			Json        f = body(a_key, n);
			if (!f.is_object()) return {};
			const auto placed = Place("MenuSkins", n, std::move(f));
			ms->InvalidateList();
			MenuSkin probe;
			return !placed.empty() && MenuSkinManager::Peek(placed, probe) ? placed : std::string{};
		};
		if (windows && j.contains("menuSkin")) {
			if (const auto n = skin("menuSkin"); n.empty() || !ms->Load(n)) fail(Tr("the window skin", "скин окон"));
		}
		if (!windows) {
			// they stay
		} else if (j.contains("tweenSkin")) {
			if (const auto n = skin("tweenSkin"); n.empty() || !ms->LoadTween(n)) fail(Tr("the Tab menu's skin", "скин меню Tab"));
		} else {
			ms->LoadTween({});
		}
		if (!layout) {
			// the inventory's blocks stay where they are too
		} else if (Json f = body("inventoryLayout", name); f.is_object()) {
			const auto placed = Place("InventoryLayouts", name, std::move(f));
			bool       ok = false;
			InvLayout  probe;
			try {
				ok = !placed.empty() && InventoryLayouts::GetSingleton()->Read(placed, probe);
			} catch (const std::exception&) {
			}
			if (ok) {
				cm->Update([placed](Core::PluginConfig& c) { c.inventoryLayout = placed; });
				InventoryLayouts::GetSingleton()->Invalidate();
			} else {
				fail(Tr("the inventory layout", "макет инвентаря"));
			}
		} else {
			cm->Update([](Core::PluginConfig& c) { c.inventoryLayout.clear(); });
		}
		if (const auto pack = FormUtils::SanitizeFilename(Str(j, "iconPack")); !icons || !j.contains("iconPack")) {
			// says nothing of it: the icons stay
		} else if (pack.empty()) {
			BundleManager::SetIconPack("");
		} else if (const auto packs = BundleManager::IconPacks(); std::ranges::find(packs, pack) != packs.end()) {
			BundleManager::SetIconPack(pack);
		} else {
			fail(std::format("{} '{}'", Tr("the icon pack", "пакет значков"), pack).c_str());
		}
		const int style = j.contains("windowStyle") && j["windowStyle"].is_number_integer() && j["windowStyle"].get<int>() == 1 ? 1 : 0;
		cm->Update([&](Core::PluginConfig& c) {
			if (windows) c.uiTheme = style;
			c.activeBundle = "my:" + FormUtils::PathToUtf8(a_file.stem());
		});
		OverlayRenderer::GetSingleton()->RequestThemeApply();
		cm->FlushIfDirty();
		const auto title = FormUtils::PathToUtf8(a_file.stem());
		a_msg = failed.empty() ? std::format("{} {}", Tr("In use:", "Используется:"), title)
		                       : std::format("{} {}. {} {}", Tr("In use in part:", "Используется частично:"), title, Tr("Not there or damaged:", "Нет или повреждено:"), failed);
		logger::info("[Sets] took '{}'{}{}.", title, failed.empty() ? "" : "; not taken: ", failed);
		return failed.empty();
	}

	void ShareSet::Scan()
	{
		scanned_ = true;
		list_.clear();
		std::vector<std::filesystem::path> dirs{ UserFiles::Own("Sets") };
		if (UserFiles::Root() != UserFiles::ModRoot()) dirs.push_back(UserFiles::ModRoot() / "Sets");
		for (const auto& dir : dirs) {
			std::error_code ec;
			for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end && list_.size() < 200; it.increment(ec)) {
				if (!FormUtils::IEquals(FormUtils::PathToUtf8(it->path().extension()), kExt)) continue;
				Json j;
				if (!ReadJson(it->path(), j) || Str(j, "format") != "EleriumSet") continue;
				Entry e;
				e.file = it->path();
				e.name = FormUtils::PathToUtf8(it->path().stem());
				e.date = FormUtils::TruncateUtf8(Str(j, "made"), 40);
				if (const auto p = j.find("hudPreset"); p != j.end() && p->is_object()) e.preset = FormUtils::TruncateUtf8(Str(*p, "name"), 80);
				list_.push_back(std::move(e));
			}
		}
		std::ranges::sort(list_, {}, [](const Entry& e) { return FormUtils::ToLower(e.name); });
	}

	void ShareSet::DrawPanel()
	{
		const float u = ImGui::GetFontSize() / 17.5f;
		if (!scanned_) Scan();
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(Theme::kMuted, "%s", Tr("The HUD, the skins and the inventory layout you use now, in one file: to keep, to move or to share.",
			"HUD, скины и макет инвентаря, которые сейчас у вас, одним файлом: сохранить, перенести или поделиться."));
		ImGui::PopTextWrapPos();
		ImGui::SetNextItemWidth(200.0f * u);
		ImGui::InputTextWithHint("##setname", Tr("Name of the set...", "Имя набора..."), &name_);
		ImGui::SameLine();
		const bool taken = std::ranges::any_of(list_, [&](const Entry& e) { return FormUtils::IEquals(e.name, CleanName(name_)); });
		ImGui::BeginDisabled(name_.empty());
		if (ImGui::Button(taken ? Tr("Replace the file", "Заменить файл") : Tr("Save to a file", "Сохранить в файл"))) bad_ = !Export(name_, msg_);
		ImGui::EndDisabled();
		if (ImGui::Button(Tr("Open the folder", "Открыть папку"))) UserFiles::OpenFolder(UserFiles::Own("Sets"));
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s", Tr("Put a .elerium file you were given here, then Refresh.", "Положите сюда полученный файл .elerium и нажмите «Обновить»."));
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Refresh", "Обновить"))) scanned_ = false;
		if (!msg_.empty()) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(bad_ ? Theme::kAmber : Theme::kGood, "%s", msg_.c_str());
			ImGui::PopTextWrapPos();
		}
		for (std::size_t i = 0; i < list_.size(); ++i) {
			const auto& e = list_[i];
			ImGui::PushID(static_cast<int>(i));
			const bool use = ImGui::SmallButton(Tr("Use", "Применить"));
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", Tr("Your own presets and skins stay: what has a taken name comes in under a new one.",
					"Ваши пресеты и скины останутся: если имя занято, новое добавится под другим именем."));
			}
			ImGui::SameLine();
			ImGui::TextUnformatted(e.name.c_str());
			if (!e.preset.empty() || !e.date.empty()) {
				ImGui::SameLine();
				ImGui::TextColored(Theme::kMuted, "%s  %s", e.preset.c_str(), e.date.c_str());
			}
			ImGui::PopID();
			if (use) {
				const auto file = e.file;
				Themes::GetSingleton()->Remember(e.name);
				bad_ = !Import(file, msg_);
				break;
			}
		}
		if (list_.empty()) ImGui::TextColored(Theme::kMuted, "%s", Tr("No sets yet.", "Наборов пока нет."));
	}
}
