#include "UI/Themes.h"
#include <regex>
#include "Core/Config.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/SkinManager.h"
#include "HUD/TextureManager.h"
#include "UI/Bundles.h"
#include "UI/InventoryLayout.h"
#include "UI/Localization.h"
#include "UI/OverlayRenderer.h"
#include "UI/ShareSet.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"

namespace Elerium::UI
{
	namespace
	{
		constexpr std::size_t kKept = 12;

		ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) { return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t }; }
		ImU32  Col(ImVec4 a_c, float a_a = 1.0f)
		{
			a_c.w *= a_a;
			return ImGui::ColorConvertFloat4ToU32(a_c);
		}

		std::string Str(const nlohmann::json& a_j, const char* a_k)
		{
			const auto it = a_j.is_object() ? a_j.find(a_k) : a_j.end();
			return it != a_j.end() && it->is_string() ? it->get<std::string>() : std::string{};
		}

		void BarsOf(const HUD::HudPreset& a_p, Themes::Look& a_t)
		{
			for (const auto& w : a_p.widgets) {
				const int i = w.kind == HUD::WidgetKind::HealthBar ? 0 : w.kind == HUD::WidgetKind::MagickaBar ? 1 : w.kind == HUD::WidgetKind::StaminaBar ? 2 : -1;
				if (i < 0) continue;
				a_t.bars[static_cast<std::size_t>(i)] = w.style.fillColorStart;
				a_t.hudBack = w.style.bgColor;
				a_t.hudEdge = w.style.borderColor;
			}
		}

		const char* PartName(int a_i)
		{
			switch (a_i) {
			case 0: return Tr("Places of the HUD's widgets", "Расположение HUD");
			case 1: return Tr("Colours of the HUD", "Цвета HUD");
			case 2: return Tr("Windows", "Окна");
			default: return Tr("Icons", "Значки");
			}
		}
	}

	Themes* Themes::GetSingleton()
	{
		static Themes instance;
		return &instance;
	}

	// ------------------------------------------------------------------ the list
	const std::vector<Themes::Look>& Themes::List(bool a_rescan)
	{
		if (scanned_ && !a_rescan) return list_;
		scanned_ = true;
		list_.clear();
		for (const auto& e : ShareSet::GetSingleton()->Files(true)) {
			Look t;
			t.id = "my:" + e.name;
			t.name = e.name;
			t.note = e.date;
			t.mine = true;
			t.file = e.file;
			Json j;
			if (ShareSet::Read(e.file, j)) {
				if (const auto s = j.find("menuSkin"); s != j.end() && s->is_object() && s->contains("file")) MenuSkinManager::Parse((*s)["file"], t.skin);
				if (const auto p = j.find("hudPreset"); p != j.end() && p->is_object() && p->contains("file")) {
					try {
						BarsOf(HUD::PresetFromJson((*p)["file"], t.name), t);
					} catch (const Json::exception&) {
						// shown without its bars; Apply tells what is wrong
					}
				}
			}
			list_.push_back(std::move(t));
		}
		for (const auto& b : BundleManager::GetSingleton()->List(a_rescan)) {
			Look t;
			t.id = b.id;
			t.name = Tr(b.nameEn.c_str(), b.nameRu.c_str());
			t.note = Tr(b.descEn.c_str(), b.descRu.c_str());
			t.preview = b.preview;
			list_.push_back(std::move(t));
		}
		return list_;
	}

	// ------------------------------------------------------------------ what was before
	Themes::Json Themes::Now(const std::string& a_what) const
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		const auto preset = HUD::HudLayoutEngine::GetSingleton()->GetPresetCopy();
		auto*      ms = MenuSkinManager::GetSingleton();
		return Json{
			{ "what", a_what },
			{ "when", FormUtils::FormatTimestampNow() },
			// a ready-made one is always as its file is
			{ "preset", { { "name", preset.name }, { "stock", preset.stock }, { "file", preset.stock ? Json{} : HUD::PresetToJson(preset) } } },
			{ "skin", { { "name", cfg.menuSkin }, { "file", ms->InUse() } } },
			{ "tween", cfg.tweenSkin },
			{ "layout", cfg.inventoryLayout },
			{ "icons", cfg.iconPack },
			{ "bundle", cfg.activeBundle },
			{ "style", cfg.uiTheme },
			{ "opacity", cfg.inventoryPanelOpacity },
			{ "text", cfg.inventoryFontScale }
		};
	}

	void Themes::Read()
	{
		if (std::exchange(read_, true)) return;
		std::ifstream in(UserFiles::Own("theme_history.json"), std::ios::binary);
		const auto    j = in.is_open() ? Json::parse(in, nullptr, false, true) : Json{};
		const auto    take = [&](const char* a_k, std::vector<Json>& a_to) {
			const auto it = j.is_object() ? j.find(a_k) : j.end();
			if (it == j.end() || !it->is_array()) return;
			for (const auto& e : *it) {
				if (e.is_object() && a_to.size() < kKept) a_to.push_back(e);
			}
		};
		take("before", before_);
		take("after", after_);
		if (const auto it = j.is_object() ? j.find("made") : j.end(); it != j.end() && it->is_object()) {
			for (const auto& [k, v] : it->items()) {
				if (!v.is_array()) continue;
				for (const auto& p : v) {
					if (p.is_string()) made_[k].push_back(p.get<std::string>());
				}
			}
		}
	}

	void Themes::Write() const
	{
		FormUtils::WriteTextFileAtomicAsync(UserFiles::Own("theme_history.json"), Json{ { "before", before_ }, { "after", after_ }, { "made", made_ } }.dump(-1, ' ', false, Json::error_handler_t::replace));
	}

	void Themes::Remember(const std::string& a_what)
	{
		Read();
		before_.push_back(Now(a_what));
		if (before_.size() > kKept) before_.erase(before_.begin() + 1);
		after_.clear();
		Write();
	}

	std::string Themes::BackTo() const
	{
		const_cast<Themes*>(this)->Read();
		return before_.empty() ? std::string{} : Str(before_.back(), "what");
	}

	std::string Themes::AgainTo() const
	{
		const_cast<Themes*>(this)->Read();
		return after_.empty() ? std::string{} : Str(after_.back(), "what");
	}

	bool Themes::IsCopy(std::string_view a_name)
	{
		static const std::regex re(R"( \((theme|тема)( [0-9]+)?\)$)");
		return std::regex_search(a_name.begin(), a_name.end(), re);
	}

	namespace
	{
		std::string Print(nlohmann::json a_j)
		{
			// whose it is and other mods' elements aside
			for (const char* k : { "name", "author", "savedAt", "basedOn", "stock", "vanillaHud" }) a_j.erase(k);
			std::uint64_t h = 14695981039346656037ull;
			for (const unsigned char c : a_j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace)) h = (h ^ c) * 1099511628211ull;
			return std::format("{:016x}", h);
		}
	}

	bool Themes::KnownCopy(const std::string& a_key, const Json& a_body)
	{
		Read();
		const auto it = made_.find(a_key);
		return it != made_.end() && std::ranges::find(it->second, Print(a_body)) != it->second.end();
	}

	bool Themes::OnlyOurs()
	{
		const auto preset = HUD::HudLayoutEngine::GetSingleton()->GetPresetCopy();
		const auto skin = Core::ConfigManager::GetSingleton()->Get().menuSkin;
		return (!IsCopy(preset.name) || KnownCopy("Presets/" + preset.name, HUD::PresetToJson(preset))) &&
		       (!IsCopy(skin) || KnownCopy("MenuSkins/" + skin, MenuSkinManager::GetSingleton()->InUse()));
	}

	void Themes::Mark()
	{
		const auto put = [&](const std::string& a_key, const Json& a_body) {
			auto&      all = made_[a_key];
			const auto p = Print(a_body);
			if (std::ranges::find(all, p) != all.end()) return;
			all.push_back(p);
			if (all.size() > 40) all.erase(all.begin());
		};
		const auto preset = HUD::HudLayoutEngine::GetSingleton()->GetPresetCopy();
		const auto skin = Core::ConfigManager::GetSingleton()->Get().menuSkin;
		if (IsCopy(preset.name)) put("Presets/" + preset.name, HUD::PresetToJson(preset));
		if (IsCopy(skin)) put("MenuSkins/" + skin, MenuSkinManager::GetSingleton()->InUse());
		Write();
	}

	std::string Themes::CopyName(std::string_view a_sub, std::string_view a_base)
	{
		static const std::regex own(R"( \((mine|моя)( [0-9]+)?\)$)");  // "Name (mine)" becomes "Name (theme)"
		const auto              base = std::regex_replace(std::string(a_base), own, "");
		for (int i = 1;; ++i) {
			const auto name = std::format("{} ({}{})", base, Tr("theme", "тема"), i > 1 ? std::format(" {}", i) : std::string{});
			if (i > 999 || !UserFiles::Exists(UserFiles::Json(a_sub, name))) return name;
			// one of ours, untouched: used again, or every try-out would leave one more
			Json body;
			if (a_sub == "Presets") {
				HUD::HudPreset p;
				std::string    m;
				if (HUD::HudLayoutEngine::GetSingleton()->PeekPreset(name, p, m)) body = HUD::PresetToJson(p);
			} else {
				MenuSkin s;
				if (MenuSkinManager::Peek(name, s)) body = MenuSkinManager::AsJson(s);
			}
			if (!body.is_null() && GetSingleton()->KnownCopy(std::format("{}/{}", a_sub, name), body)) return name;
		}
	}

	bool Themes::OwnPresetAside(std::string& a_msg)
	{
		auto*      engine = HUD::HudLayoutEngine::GetSingleton();
		const auto now = engine->GetPresetCopy();
		if (!now.stock && IsCopy(now.name)) return true;
		return engine->SavePreset(CopyName("Presets", now.name), a_msg);
	}

	bool Themes::PutOn(const Json& a_j)
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto* cm = Core::ConfigManager::GetSingleton();
		auto* ms = MenuSkinManager::GetSingleton();
		bool  ok = true;
		std::string m;
		if (const auto p = a_j.find("preset"); p != a_j.end() && p->is_object()) {
			const auto name = Str(*p, "name");
			const bool stock = p->value("stock", false);
			const auto file = p->find("file");
			try {
				if (stock) {
					ok &= engine->LoadPreset(name, m);  // a ready-made one is as it was
				} else if (file != p->end() && file->is_object()) {
					auto was = HUD::PresetFromJson(*file, name);
					was.stock = false;
					// its file may be gone: written first, so that there is something to load
					if (!UserFiles::Exists(UserFiles::Json("Presets", name))) {
						FormUtils::WriteTextFileAtomic(UserFiles::Own(UserFiles::Json("Presets", name)), HUD::PresetToJson(was).dump(2));
						engine->InvalidatePresetList();
					}
					const bool there = FormUtils::IEquals(engine->GetPresetCopy().name, name) || engine->LoadPreset(name, m);
					ok &= there;
					const auto same = [&](HUD::HudPreset& a_was, const HUD::HudPreset& a_now) {
						// other mods' elements are the player's choice, whatever the theme
						a_was.vanillaHud.hiddenExternal = a_now.vanillaHud.hiddenExternal;
						a_was.vanillaHud.movedExternal = a_now.vanillaHud.movedExternal;
						a_was.name = a_now.name;
						a_was.savedAt = a_now.savedAt;
						return HUD::PresetToJson(a_was) == HUD::PresetToJson(a_now);
					};
					// as a rule it is as it was, and nothing is written; changed by hand since: that stays, this is a copy
					if (there && !same(was, engine->GetPresetCopy())) {
						ok &= OwnPresetAside(m);
						engine->WithPresetWrite([&](HUD::HudPreset& now) {
							if (!same(was, now)) now = was;
						});
					}
				}
			} catch (const Json::exception& e) {
				logger::warn("[Themes] the kept preset '{}': {}", name, e.what());
				ok = false;
			}
		}
		if (const auto s = a_j.find("skin"); s != a_j.end() && s->is_object()) ok &= ms->Put(Str(*s, "name"), s->contains("file") ? (*s)["file"] : Json{});
		if (!ms->LoadTween(Str(a_j, "tween"))) ms->LoadTween({});
		BundleManager::SetIconPack(Str(a_j, "icons"));
		cm->Update([&](Core::PluginConfig& c) {
			c.inventoryLayout = Str(a_j, "layout");
			c.activeBundle = Str(a_j, "bundle");
			if (const auto v = a_j.find("style"); v != a_j.end() && v->is_number_integer()) c.uiTheme = v->get<int>() == 1 ? 1 : 0;
			if (const auto v = a_j.find("opacity"); v != a_j.end() && v->is_number()) c.inventoryPanelOpacity = std::clamp(v->get<float>(), 0.3f, 1.0f);
			if (const auto v = a_j.find("text"); v != a_j.end() && v->is_number()) c.inventoryFontScale = std::clamp(v->get<float>(), 0.8f, 1.3f);
		});
		InventoryLayouts::GetSingleton()->Invalidate();
		OverlayRenderer::GetSingleton()->RequestThemeApply();
		return ok;
	}

	bool Themes::Swap(std::vector<Json>& a_from, std::vector<Json>& a_to, std::string& a_msg)
	{
		Read();
		if (a_from.empty()) {
			a_msg = Tr("Nothing to bring back.", "Возвращать нечего.");
			return false;
		}
		const Json was = std::move(a_from.back());
		a_from.pop_back();
		const auto what = Str(was, "what");
		a_to.push_back(Now(what));  // so that this can be taken back too
		if (a_to.size() > kKept) a_to.erase(a_to.begin() + (&a_to == &before_ ? 1 : 0));
		const bool ok = PutOn(was);
		Write();
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
		editing_ = tuned_ = false;
		a_msg = ok ? std::string(Tr("Brought back.", "Возвращено.")) : std::string(Tr("Brought back in part: some files are gone.", "Возвращено частично: части файлов уже нет."));
		logger::info("[Themes] back over '{}': {}.", what, ok ? "all" : "in part");
		return ok;
	}

	bool Themes::First(std::string& a_msg)
	{
		Read();
		if (before_.size() > 1) before_.erase(before_.begin() + 1, before_.end());
		return Swap(before_, after_, a_msg);
	}

	bool Themes::Back(std::string& a_msg) { return Swap(before_, after_, a_msg); }
	bool Themes::Again(std::string& a_msg) { return Swap(after_, before_, a_msg); }

	// ------------------------------------------------------------------ putting one on
	bool Themes::Apply(const std::string& a_id, int a_parts, std::string& a_msg)
	{
		const auto& list = List();
		const auto  it = std::ranges::find(list, a_id, &Look::id);
		if (it == list.end()) {
			a_msg = Tr("There is no such theme.", "Такой темы нет.");
			return false;
		}
		a_parts &= kAll;
		if (!a_parts) {
			a_msg = Tr("Tick what to change first.", "Сначала отметьте, что менять.");
			return false;
		}
		const Look t = *it;
		const bool ours = OnlyOurs();
		Remember(t.name);
		editing_ = tuned_ = false;
		auto*      engine = HUD::HudLayoutEngine::GetSingleton();
		const auto colours = HUD::SkinManager::SkinOf(engine->GetPresetCopy());
		bool       ok = true;
		if ((a_parts & kColours) && !(a_parts & kLayout) && !OwnPresetAside(a_msg)) return false;
		if (t.mine) {
			ok = ShareSet::GetSingleton()->Import(t.file, a_msg, a_parts);
		} else {
			const auto& bundles = BundleManager::GetSingleton()->List();
			const auto  b = std::ranges::find(bundles, t.id, &BundleInfo::id);
			if (b == bundles.end()) return false;
			ok = BundleManager::GetSingleton()->Apply(*b, a_msg, a_parts);
			if (a_parts & kWindows) MenuSkinManager::GetSingleton()->LoadTween({});  // the Tab menu goes with the windows
		}
		// its places, but the colours there were
		if ((a_parts & kLayout) && !(a_parts & kColours) && OwnPresetAside(a_msg)) {
			engine->WithPresetWrite([&](HUD::HudPreset& p) { HUD::SkinManager::GetSingleton()->ApplySkinToPreset(p, colours); });
		}
		if (ours) Mark();  // changes by hand in a copy: that one is the player's now
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
		return ok;
	}

	bool Themes::SaveMine(std::string_view a_name, std::string& a_msg)
	{
		const bool ok = ShareSet::GetSingleton()->Export(a_name, a_msg);
		if (ok) scanned_ = false;
		return ok;
	}

	bool Themes::EraseMine(const std::string& a_id, std::string& a_msg)
	{
		const auto& list = List();
		const auto  it = std::ranges::find(list, a_id, &Look::id);
		if (it == list.end() || !it->mine) return false;
		std::error_code ec;
		const bool      ok = std::filesystem::remove(it->file, ec) && !ec;
		a_msg = ok ? std::format("{} {}", Tr("Deleted:", "Удалено:"), it->name) : std::string(Tr("The file could not be deleted.", "Не удалось удалить файл."));
		scanned_ = false;
		ShareSet::GetSingleton()->Rescan();
		return ok;
	}

	// ------------------------------------------------------------------ the simple choice of colours
	Themes::Tune Themes::Current()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		Tune       t;
		t.accent = MS().gold;
		t.back = MS().panelBg;
		t.accent.w = t.back.w = 1.0f;
		t.opacity = cfg.inventoryPanelOpacity;
		t.text = cfg.inventoryFontScale;
		return t;
	}

	void Themes::Set(const Tune& a_t)
	{
		const bool ours = OnlyOurs();
		const auto was = Current();
		const auto differs = [](const ImVec4& a, const ImVec4& b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y) + std::abs(a.z - b.z) > 0.004f; };
		const bool colours = differs(was.accent, a_t.accent) || differs(was.back, a_t.back);
		if (colours) {
			auto* ms = MenuSkinManager::GetSingleton();
			ms->RecolourInUse(a_t.accent, a_t.back);
			ms->LoadTween({});
		}
		const float ratio = std::clamp(a_t.text / std::max(0.1f, was.text), 0.5f, 2.0f);
		const bool  words = std::abs(ratio - 1.0f) > 0.004f, seen = std::abs(a_t.opacity - was.opacity) > 0.004f;
		std::string m;
		if ((colours || words || seen) && OwnPresetAside(m)) {
			HUD::HudLayoutEngine::GetSingleton()->WithPresetWrite([&](HUD::HudPreset& p) {
				const ImVec4 edge = Mix(a_t.back, MS().gold, 0.6f);
				for (auto& w : p.widgets) {
					auto& s = w.style;
					if (words) s.fontScale = std::clamp(s.fontScale * ratio, 0.5f, 2.5f);
					if (seen) s.bgColor.w = std::clamp(a_t.opacity * 0.9f, 0.0f, 1.0f);
					if (!colours) continue;
					s.borderColor = { edge.x, edge.y, edge.z, s.borderColor.w };
					s.bgColor = { a_t.back.x, a_t.back.y, a_t.back.z, s.bgColor.w };
					using K = HUD::WidgetKind;
					// what has no colour of its own meaning; health stays red
					if (w.kind == K::CompassStrip || w.kind == K::StealthIndicator || w.kind == K::ActiveEffectsList || w.kind == K::EquipmentSummary || w.kind == K::EquipSlotWidget ||
						w.kind == K::QuickSlotBar || w.kind == K::NotificationFeed || w.kind == K::EventBanner || w.kind == K::PlayerInfoClock || w.kind == K::XpProgressBar) {
						s.fillColorStart = { a_t.accent.x, a_t.accent.y, a_t.accent.z, s.fillColorStart.w };
						const auto end = Mix(a_t.accent, { 0, 0, 0, 1 }, 0.35f);
						s.fillColorEnd = { end.x, end.y, end.z, s.fillColorEnd.w };
					}
					// words lie on the plate: light on dark, dark on light
					const float l = 0.2126f * s.bgColor.x + 0.7152f * s.bgColor.y + 0.0722f * s.bgColor.z;
					const bool  plate = w.kind == K::PlayerInfoClock || w.kind == K::ActiveEffectsList || w.kind == K::NotificationFeed || w.kind == K::EventBanner;
					if (plate) s.textColor = l > 0.45f ? MS().title : ImVec4(0.95f, 0.93f, 0.89f, s.textColor.w);
				}
				if (colours) {
					auto& eb = p.worldHud.enemyBars;
					eb.borderColor = { edge.x, edge.y, edge.z, eb.borderColor.w };
				}
			});
		}
		Core::ConfigManager::GetSingleton()->Update([&](Core::PluginConfig& c) {
			c.inventoryPanelOpacity = std::clamp(a_t.opacity, 0.3f, 1.0f);
			c.inventoryFontScale = std::clamp(a_t.text, 0.8f, 1.3f);
			c.activeBundle.clear();  // no longer that theme
		});
		if (ours) Mark();
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
	}

	// ------------------------------------------------------------------ drawing
	Themes::Look Themes::InUse()
	{
		Look t;
		t.skin = MS();
		if (const auto pub = HUD::HudLayoutEngine::GetSingleton()->GetPublished()) BarsOf(pub->preset, t);
		return t;
	}

	void Themes::DrawSample(ImDrawList* a_dl, ImVec2 a_min, ImVec2 a_max, const Look& a_look, float a_opacity, float a_text)
	{
		const auto& s = a_look.skin;
		const float w = a_max.x - a_min.x, h = a_max.y - a_min.y;
		const float u = w / 320.0f;  // everything in shares of its width
		const float fs = std::max(7.0f, 13.0f * u * a_text);
		auto*       font = ImGui::GetFont();
		a_dl->PushClipRect(a_min, a_max, true);
		// something behind it, so that the opacity shows
		a_dl->AddRectFilledMultiColor(a_min, a_max, IM_COL32(86, 104, 118, 255), IM_COL32(120, 132, 128, 255), IM_COL32(62, 70, 60, 255), IM_COL32(48, 56, 58, 255));
		const ImVec2 p0(a_min.x + 10.0f * u, a_min.y + 8.0f * u), p1(a_max.x - 10.0f * u, a_min.y + h * 0.74f);
		a_dl->AddRectFilled(p0, p1, Col(s.panelBg, a_opacity), s.panelRounding * u);
		a_dl->AddRect(p0, p1, Col(s.frame, 0.85f), s.panelRounding * u, 0, std::max(1.0f, s.borderWidth * u));
		const auto text = [&](float x, float y, float size, const ImVec4& c, const char* t) { a_dl->AddText(font, size, ImVec2(std::round(x), std::round(y)), Col(c), t); };
		float y = p0.y + 7.0f * u;
		text(p0.x + 9.0f * u, y, fs * 1.15f, s.gold, Tr("Inventory", "Инвентарь"));
		// tabs
		float x = p1.x - 9.0f * u;
		for (int i = 1; i >= 0; --i) {
			const char*  t = i == 0 ? Tr("Weapons", "Оружие") : Tr("Armor", "Броня");
			const float  tw = font->CalcTextSizeA(fs * 0.9f, FLT_MAX, 0.0f, t).x + 12.0f * u;
			const ImVec2 a(x - tw, y - 1.0f * u), b(x, y + fs * 0.9f + 5.0f * u);
			a_dl->AddRectFilledMultiColor(a, b, Col(i ? s.tabIdleTop : s.tabTop), Col(i ? s.tabIdleTop : s.tabTop), Col(i ? s.tabIdleBottom : s.tabBottom), Col(i ? s.tabIdleBottom : s.tabBottom));
			a_dl->AddRect(a, b, Col(i ? s.frame : s.tabEdge, i ? 0.5f : 0.95f));
			text(a.x + 6.0f * u, y + 1.5f * u, fs * 0.9f, i ? s.tabIdleText : s.tabText, t);
			x -= tw + 4.0f * u;
		}
		y += fs * 1.15f + 9.0f * u;
		// cells, one filled, one enchanted
		const float cell = 30.0f * u;
		for (int i = 0; i < 5; ++i) {
			const ImVec2 a(p0.x + 9.0f * u + static_cast<float>(i) * (cell + 4.0f * u), y), b(a.x + cell, a.y + cell);
			const auto&  top = i == 0 ? s.slotTop : i == 1 ? s.magicTop : s.cellTop;
			const auto&  bot = i == 0 ? s.slotBottom : i == 1 ? s.magicBottom : s.cellBottom;
			a_dl->AddRectFilledMultiColor(a, b, Col(top), Col(top), Col(bot), Col(bot));
			a_dl->AddRect(a, b, Col(i == 0 ? s.slotEdge : i == 1 ? s.magicEdge : s.cellEdge), s.cellRounding * u);
		}
		// a card beside them
		const float tx = p0.x + 9.0f * u + 5.0f * (cell + 4.0f * u) + 6.0f * u;
		text(tx, y - 1.0f * u, fs, s.title, Tr("Steel sword", "Стальной меч"));
		text(tx, y + fs + 1.0f * u, fs * 0.9f, s.label, Tr("Damage 24", "Урон 24"));
		y += std::max(cell, fs * 2.1f) + 6.0f * u;
		// a chosen row and one that is not
		const float rh = fs + 6.0f * u;
		if (y + rh < p1.y) {
			a_dl->AddRectFilled(ImVec2(p0.x + 9.0f * u, y), ImVec2(p1.x - 9.0f * u, y + rh), Col(s.select, 0.85f), 2.0f * u);
			text(p0.x + 14.0f * u, y + 3.0f * u, fs, s.label, Tr("Chosen row", "Выбранная строка"));
			const char* good = Tr("enough", "хватает");
			text(p1.x - 14.0f * u - font->CalcTextSizeA(fs, FLT_MAX, 0.0f, good).x, y + 3.0f * u, fs, s.good, good);
		}
		y += rh + 2.0f * u;
		if (y + rh < p1.y) text(p0.x + 14.0f * u, y + 3.0f * u, fs, s.desc, Tr("Description of the item", "Описание предмета"));
		// the HUD's bars
		float by = p1.y + 8.0f * u;
		for (std::size_t i = 0; i < 3; ++i) {
			const ImVec2 a(p0.x, by), b(p0.x + (150.0f - 22.0f * static_cast<float>(i)) * u, by + 7.0f * u);
			a_dl->AddRectFilled(a, b, Col(a_look.hudBack));
			a_dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * (0.8f - 0.15f * static_cast<float>(i)), b.y), Col(a_look.bars[i]));
			a_dl->AddRect(a, b, Col(a_look.hudEdge));
			by += 11.0f * u;
		}
		a_dl->PopClipRect();
	}

	void Themes::DrawTiles(bool a_brief)
	{
		auto*       cm = Core::ConfigManager::GetSingleton();
		const auto  cfg = cm->Get();
		const float u = ImGui::GetFontSize() / 17.5f;
		int         parts = cfg.themeParts & kAll;
		if (!a_brief) ImGui::TextColored(Theme::kMuted, "%s", Tr("A click on a picture changes what is ticked:", "Нажатие на картинку меняет то, что отмечено:"));
		const float room = ImGui::GetContentRegionAvail().x;
		float       used = 0.0f;
		for (int i = 0; i < 4; ++i) {
			const float w = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(PartName(i)).x + 14.0f * u;
			if (i && used + w < room) ImGui::SameLine(0.0f, 14.0f * u);
			else used = 0.0f;
			used += w;
			bool on = (parts & (1 << i)) != 0;
			if (ImGui::Checkbox(PartName(i), &on)) {
				parts = on ? parts | (1 << i) : parts & ~(1 << i);
				cm->Update([parts](Core::PluginConfig& c) { c.themeParts = parts; });
			}
			if (i == 0 && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("On: the theme's own places and set of widgets instead of yours.", "Вкл: места и набор виджетов из темы вместо ваших."));
		}

		const float  gap = ImGui::GetStyle().ItemSpacing.x;
		const float  avail = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
		const int    cols = std::max(2, static_cast<int>((avail + gap) / (170.0f * u + gap)));
		const float  w = std::floor((avail - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
		const ImVec2 pic(w, std::floor(w * 9.0f / 16.0f));
		const float  tile = pic.y + ImGui::GetTextLineHeight() + 6.0f;
		const float  rows = a_brief ? 2.3f : 1.55f;
		std::string  chosen;
		if (ImGui::BeginChild("##themes", ImVec2(0.0f, (tile + ImGui::GetStyle().ItemSpacing.y) * rows), ImGuiChildFlags_ResizeY)) {
			int i = 0;
			for (const auto& t : List()) {
				if (i++ % cols) ImGui::SameLine();
				ImGui::PushID(t.id.c_str());
				const ImVec2 p = ImGui::GetCursorScreenPos(), q(p.x + pic.x, p.y + pic.y);
				if (ImGui::InvisibleButton("##tile", ImVec2(w, tile))) chosen = t.id;
				const bool hov = ImGui::IsItemHovered(), on = cfg.activeBundle == t.id;
				auto*      dl = ImGui::GetWindowDrawList();
				dl->AddRectFilled(p, q, IM_COL32(12, 11, 10, 220), 3.0f);
				if (!t.preview.empty()) {
					if (const auto tex = HUD::TextureManager::GetSingleton()->GetIfReady(t.preview); tex.srv) dl->AddImage(tex.texId, p, q);
				} else {
					DrawSample(dl, p, q, t, 1.0f, 1.0f);
				}
				ImVec4 edge = on || hov ? Theme::kAccent : Theme::kMuted;
				edge.w = on ? 1.0f : hov ? 0.8f : 0.3f;
				dl->AddRect(p, q, Col(edge), 3.0f, 0, on ? 2.5f : 1.0f);
				const std::string name = t.mine ? "★ " + t.name : t.name;
				dl->PushClipRect(ImVec2(p.x, q.y), ImVec2(q.x, p.y + tile + 2.0f), true);
				dl->AddText(ImVec2(p.x + 2.0f, q.y + 3.0f), Col(on ? Theme::kAccent : Theme::kText), name.c_str());
				dl->PopClipRect();
				if (hov) {
					ImGui::BeginTooltip();
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
					ImGui::TextUnformatted(name.c_str());
					if (!t.note.empty()) ImGui::TextColored(Theme::kMuted, "%s", t.note.c_str());
					if (t.mine) ImGui::TextColored(Theme::kMuted, "%s", Tr("Right click: delete", "Правый щелчок: удалить"));
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
				if (t.mine && ImGui::BeginPopupContextItem("##mine")) {
					ImGui::Text("%s: %s", Tr("Delete your theme", "Удалить вашу тему"), t.name.c_str());
					if (ImGui::Button(Tr("Delete", "Удалить"))) {
						erase_ = t.id;
						ImGui::CloseCurrentPopup();
					}
					ImGui::SameLine();
					if (ImGui::Button(Tr("Cancel", "Отмена"))) ImGui::CloseCurrentPopup();
					ImGui::EndPopup();
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();
		if (!erase_.empty()) bad_ = !EraseMine(std::exchange(erase_, {}), msg_);
		if (!chosen.empty()) bad_ = !Apply(chosen, parts, msg_);

		const auto back = BackTo(), again = AgainTo();
		ImGui::BeginDisabled(back.empty());
		if (ImGui::Button(Tr("Bring back what was", "Вернуть, как было"))) bad_ = !Back(msg_);
		ImGui::EndDisabled();
		if (!back.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s: %s", Tr("As it was before", "Как было до"), back.c_str());
		if (HasFirst()) {
			ImGui::SameLine();
			if (ImGui::Button(Tr("As it was at first", "Как было в самом начале"))) bad_ = !First(msg_);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("The look before the first theme or change of colours.", "Вид до первой темы и первой смены цветов."));
		}
		if (!again.empty()) {
			ImGui::SameLine();
			if (ImGui::Button(Tr("Put it on again", "Надеть снова"))) bad_ = !Again(msg_);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", again.c_str());
		}
		if (!msg_.empty()) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(bad_ ? Theme::kAmber : Theme::kGood, "%s", msg_.c_str());
			ImGui::PopTextWrapPos();
		}
	}

	void Themes::DrawPage()
	{
		const float u = ImGui::GetFontSize() / 17.5f;
		DrawTiles(false);

		ImGui::SeparatorText(Tr("My themes", "Мои темы"));
		ImGui::SetNextItemWidth(220.0f * u);
		ImGui::InputTextWithHint("##mytheme", Tr("Name...", "Название..."), &name_);
		ImGui::SameLine();
		const auto clean = FormUtils::Trim(name_);
		const bool taken = std::ranges::any_of(List(), [&](const Look& t) { return t.mine && FormUtils::IEquals(t.name, clean); });
		ImGui::BeginDisabled(clean.empty());
		if (ImGui::Button(taken ? Tr("Replace", "Заменить") : Tr("Save the look I have now", "Сохранить текущий вид"))) {
			bad_ = !SaveMine(clean, msg_);
			if (!bad_) name_.clear();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button(Tr("Read the folder again", "Перечитать папку"))) List(true);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Themes are .elerium files in Sets, in your folder: one from a friend goes there too.", "Темы - это файлы .elerium в папке Sets среди ваших файлов: туда же кладут тему от друга."));

		ImGui::SeparatorText(Tr("Colours in a few strokes", "Цвета в пару движений"));
		if (!editing_) edit_ = Current();
		bool done = false, active = false;
		const auto field = [&]() {
			done |= ImGui::IsItemDeactivatedAfterEdit();
			active |= ImGui::IsItemActive();
		};
		const float left = std::min(260.0f * u, ImGui::GetContentRegionAvail().x * 0.45f);
		ImGui::BeginGroup();
		ImGui::PushItemWidth(left * 0.55f);
		constexpr ImGuiColorEditFlags kPick = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoAlpha;
		bool changed = ImGui::ColorEdit3(Tr("Main colour", "Основной цвет"), &edit_.accent.x, kPick);
		field();
		changed |= ImGui::ColorEdit3(Tr("Background", "Фон"), &edit_.back.x, kPick);
		field();
		float pct = edit_.opacity * 100.0f;
		if (ImGui::SliderFloat(Tr("Opacity", "Непрозрачность"), &pct, 30.0f, 100.0f, "%.0f %%")) {
			edit_.opacity = pct * 0.01f;
			changed = true;
		}
		field();
		float txt = edit_.text * 100.0f;
		if (ImGui::SliderFloat(Tr("Text size", "Размер текста"), &txt, 80.0f, 130.0f, "%.0f %%")) {
			edit_.text = std::round(txt) * 0.01f;
			changed = true;
		}
		field();
		ImGui::PopItemWidth();
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + left);
		ImGui::TextColored(Theme::kMuted, "%s", Tr("For the windows and the HUD together. Health, magicka and stamina keep their colours. Ready-made skins and presets are not touched: you get copies.",
			"Для окон и HUD сразу. Здоровье, магия и запас сил сохраняют свои цвета. Готовые скины и пресеты не меняются: у вас появятся копии."));
		ImGui::PopTextWrapPos();
		ImGui::EndGroup();
		editing_ |= changed;
		// a colour's own window stays open between strokes: the change is taken when nothing is held
		if (editing_ && !active && (done || !ImGui::IsAnyItemActive())) {
			if (!std::exchange(tuned_, true)) Remember(Tr("the change of colours", "смены цветов"));
			Set(edit_);
			editing_ = false;
		}

		ImGui::SameLine(0.0f, 16.0f * u);
		auto look = InUse();
		if (editing_) MenuSkinManager::Recolour(look.skin, edit_.accent, edit_.back);
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const float  sw = std::max(160.0f, std::min(ImGui::GetContentRegionAvail().x, 420.0f * u)), sh = std::floor(sw * 0.62f);
		DrawSample(ImGui::GetWindowDrawList(), p, ImVec2(p.x + sw, p.y + sh), look, edit_.opacity, edit_.text);
		ImGui::Dummy(ImVec2(sw, sh));
	}
}
