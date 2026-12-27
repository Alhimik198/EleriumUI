#include "UI/MenuSkin.h"
#include "UI/Themes.h"
#include "Core/Config.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/SkinManager.h"
#include "UI/Localization.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"
#include "UI/WheelCombo.h"

namespace Elerium::UI
{
	namespace
	{
		MenuSkin g_skin{};
		MenuSkin g_tweenSkin{};  // the Tab menu's own (when [Inventory] tween_skin is set)

		struct FieldInfo
		{
			const char* group;
			const char* name;
			char        type;  // 'C' 'F' 'B'
			std::size_t offset;
			float       lo, hi;
			const char* ru;
			const char* en;
		};

		const std::vector<FieldInfo>& Fields()
		{
			static const std::vector<FieldInfo> f = [] {
				std::vector<FieldInfo> v;
#define ELUI_MS_C(g, n, r, gg, b, a, ru, en) v.push_back({ #g, #n, 'C', offsetof(MenuSkin, n), 0.0f, 1.0f, ru, en });
#define ELUI_MS_F(g, n, val, lo, hi, ru, en) v.push_back({ #g, #n, 'F', offsetof(MenuSkin, n), lo, hi, ru, en });
#define ELUI_MS_B(g, n, val, ru, en) v.push_back({ #g, #n, 'B', offsetof(MenuSkin, n), 0.0f, 1.0f, ru, en });
				ELUI_MENU_SKIN_FIELDS(ELUI_MS_C, ELUI_MS_F, ELUI_MS_B)
#undef ELUI_MS_C
#undef ELUI_MS_F
#undef ELUI_MS_B
				return v;
			}();
			return f;
		}

		template <class T>
		T& At(MenuSkin& a_s, const FieldInfo& a_f) { return *reinterpret_cast<T*>(reinterpret_cast<std::byte*>(&a_s) + a_f.offset); }

		const char* GroupName(std::string_view a_g)
		{
			if (a_g == "panel") return Tr("Panel", "Панель");
			if (a_g == "text") return Tr("Text", "Текст");
			if (a_g == "marks") return Tr("Item marks", "Метки предметов");
			if (a_g == "cells") return Tr("Bag cells", "Ячейки сумки");
			if (a_g == "slots") return Tr("Equipment and quick slots", "Слоты экипировки и быстрые");
			if (a_g == "tabs") return Tr("Tabs and selection", "Вкладки и выделение");
			if (a_g == "shape") return Tr("Shape", "Форма");
			if (a_g == "sizes") return Tr("Sizes", "Размеры");
			if (a_g == "parts") return Tr("Parts of the window", "Части окна");
			if (a_g == "tween") return Tr("The Tab menu", "Меню Tab");
			return "?";
		}

		nlohmann::json ToJson(const MenuSkin& a_s)
		{
			nlohmann::json j;
			j["name"] = a_s.name;
			j["author"] = a_s.author;
			auto& s = const_cast<MenuSkin&>(a_s);
			for (const auto& f : Fields()) {
				auto& g = j[f.group];
				if (f.type == 'C') {
					const auto& c = At<ImVec4>(s, f);
					g[f.name] = { std::round(c.x * 1000) / 1000, std::round(c.y * 1000) / 1000, std::round(c.z * 1000) / 1000, std::round(c.w * 1000) / 1000 };
				} else if (f.type == 'F') {
					g[f.name] = std::round(At<float>(s, f) * 1000) / 1000;
				} else {
					g[f.name] = At<bool>(s, f);
				}
			}
			return j;
		}

		// missing fields keep the values a_s already has (the built-in base), so old files stay valid
		void FromJson(const nlohmann::json& a_j, MenuSkin& a_s)
		{
			if (a_j.contains("name") && a_j["name"].is_string()) a_s.name = a_j["name"].get<std::string>();
			if (a_j.contains("author") && a_j["author"].is_string()) a_s.author = a_j["author"].get<std::string>();
			for (const auto& f : Fields()) {
				if (!a_j.contains(f.group) || !a_j[f.group].is_object() || !a_j[f.group].contains(f.name)) continue;
				const auto& v = a_j[f.group][f.name];
				if (f.type == 'C' && v.is_array() && v.size() >= 3) {
					auto& c = At<ImVec4>(a_s, f);
					c.x = std::clamp(v[0].get<float>(), 0.0f, 1.0f);
					c.y = std::clamp(v[1].get<float>(), 0.0f, 1.0f);
					c.z = std::clamp(v[2].get<float>(), 0.0f, 1.0f);
					c.w = v.size() >= 4 ? std::clamp(v[3].get<float>(), 0.0f, 1.0f) : 1.0f;
				} else if (f.type == 'F' && v.is_number()) {
					At<float>(a_s, f) = std::clamp(v.get<float>(), f.lo, f.hi);
				} else if (f.type == 'B' && v.is_boolean()) {
					At<bool>(a_s, f) = v.get<bool>();
				}
			}
		}

		// one group's fields from a_from to a_to (the Tab menu's look is the "tween" group only)
		void CopyGroup(const MenuSkin& a_from, MenuSkin& a_to, std::string_view a_group)
		{
			auto& from = const_cast<MenuSkin&>(a_from);
			for (const auto& f : Fields()) {
				if (f.group != a_group) continue;
				if (f.type == 'C') At<ImVec4>(a_to, f) = At<ImVec4>(from, f);
				else if (f.type == 'F') At<float>(a_to, f) = At<float>(from, f);
				else At<bool>(a_to, f) = At<bool>(from, f);
			}
		}

		ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }
		ImVec4 Grey(const ImVec4& a, float t, const ImVec4& tint)
		{
			const float l = a.x * 0.30f + a.y * 0.59f + a.z * 0.11f;
			return Mix(a, ImVec4(l * tint.x, l * tint.y, l * tint.z, a.w), t);
		}
	}

	MenuSkin& MS() { return g_skin; }
	MenuSkin& TS() { return MenuSkinManager::GetSingleton()->TweenSkinName().empty() ? g_skin : g_tweenSkin; }

	namespace
	{
		ImVec4 Between(const ImVec4& a_a, const ImVec4& a_b, float a_t) { return { a_a.x + (a_b.x - a_a.x) * a_t, a_a.y + (a_b.y - a_a.y) * a_t, a_a.z + (a_b.z - a_a.z) * a_t, 1.0f }; }

		std::array<ImVec4*, 13> ThemeColours()
		{
			return { &Theme::kText, &Theme::kMuted, &Theme::kAccent, &Theme::kAccentHover, &Theme::kAccentActive, &Theme::kGood, &Theme::kBad, &Theme::kWarn, &Theme::kAmber,
				&Theme::kSelect, &Theme::kSelectHover, &Theme::kFrameBg, &Theme::kFrameHover };
		}
	}

	bool SkinIsLight()
	{
		const auto& c = MS().panelBg;
		return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z > 0.45f;
	}

	ImU32 SkinDark(int a_r, int a_g, int a_b, int a_a)
	{
		if (!SkinIsLight()) return IM_COL32(a_r, a_g, a_b, a_a);
		return SkinCol(ImVec4(MS().emptyTop.x, MS().emptyTop.y, MS().emptyTop.z, static_cast<float>(a_a) / 255.0f));
	}

	ImVec4 SkinInk(const ImVec4& a_c)
	{
		if (!SkinIsLight()) return a_c;
		ImVec4 c = a_c;
		for (int i = 0; i < 40 && 0.2126f * c.x * c.x + 0.7152f * c.y * c.y + 0.0722f * c.z * c.z > 0.085f; ++i) {
			c.x *= 0.94f;
			c.y *= 0.94f;
			c.z *= 0.94f;
		}
		return c;
	}

	SkinScope::SkinScope(bool a_light) : on_(a_light || !SkinIsLight())
	{
		if (!on_) return;
		const auto& s = MS();
		auto&       c = ImGui::GetStyle().Colors;
		for (const auto* t : ThemeColours()) theme_.push_back(*t);
		style_.assign(std::begin(c), std::end(c));
		if (!SkinIsLight()) {
			// the general colours suit a dark skin; what is chosen has the skin's own (it was wine red on all of them)
			Theme::kSelect = ImVec4(s.select.x, s.select.y, s.select.z, 1.0f);
			Theme::kSelectHover = Between(s.select, ImVec4(1, 1, 1, 1), 0.10f);
			for (const auto i : { ImGuiCol_Header, ImGuiCol_HeaderActive, ImGuiCol_TabSelected }) c[i] = Theme::kSelect;
			for (const auto i : { ImGuiCol_HeaderHovered, ImGuiCol_TabHovered }) c[i] = Theme::kSelectHover;
			c[ImGuiCol_TitleBgActive] = Between(s.select, ImVec4(0, 0, 0, 1), 0.60f);
			return;
		}
		Theme::kText = s.label;
		Theme::kMuted = Between(s.label, s.panelBg, 0.28f);
		Theme::kAccent = Theme::kAccentHover = Theme::kAccentActive = s.gold;
		Theme::kGood = s.good;
		Theme::kBad = s.bad;
		Theme::kWarn = Theme::kAmber = s.quest;
		Theme::kSelect = Theme::kSelectHover = s.select;
		Theme::kFrameBg = s.emptyTop;
		Theme::kFrameHover = s.emptyTopHover;
		const auto set = [&](std::initializer_list<ImGuiCol> a_which, const ImVec4& a_v) {
			for (const auto i : a_which) c[i] = a_v;
		};
		set({ ImGuiCol_Text }, s.label);
		set({ ImGuiCol_TextDisabled }, Theme::kMuted);
		set({ ImGuiCol_WindowBg }, s.panelBg);
		set({ ImGuiCol_ChildBg }, s.paneBg);
		set({ ImGuiCol_PopupBg }, s.popupTop);
		set({ ImGuiCol_TitleBg, ImGuiCol_TitleBgActive, ImGuiCol_TitleBgCollapsed, ImGuiCol_MenuBarBg }, s.tabIdleTop);
		set({ ImGuiCol_FrameBg }, s.emptyTop);
		set({ ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive }, s.emptyTopHover);
		set({ ImGuiCol_Button, ImGuiCol_Tab }, s.tabIdleTop);
		set({ ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive, ImGuiCol_TabHovered, ImGuiCol_TabSelected }, s.select);
		set({ ImGuiCol_CheckMark, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive, ImGuiCol_NavCursor, ImGuiCol_DragDropTarget }, s.gold);
		set({ ImGuiCol_Border, ImGuiCol_Separator }, ImVec4(s.frame.x, s.frame.y, s.frame.z, 0.55f));
		set({ ImGuiCol_ScrollbarBg }, ImVec4(s.paneBg.x, s.paneBg.y, s.paneBg.z, 0.5f));
		set({ ImGuiCol_ScrollbarGrab, ImGuiCol_ScrollbarGrabHovered, ImGuiCol_ScrollbarGrabActive }, ImVec4(s.frame.x, s.frame.y, s.frame.z, 0.75f));
		set({ ImGuiCol_TextSelectedBg }, ImVec4(s.gold.x, s.gold.y, s.gold.z, 0.30f));
	}

	SkinScope::~SkinScope()
	{
		if (!on_) return;
		const auto t = ThemeColours();
		for (std::size_t i = 0; i < t.size(); ++i) *t[i] = theme_[i];
		std::ranges::copy(style_, ImGui::GetStyle().Colors);
	}

	MenuSkinManager* MenuSkinManager::GetSingleton()
	{
		static MenuSkinManager instance;
		return &instance;
	}

	std::filesystem::path MenuSkinManager::Dir() { return UserFiles::ModRoot() / "MenuSkins"; }

	bool MenuSkinManager::IsBuiltIn(std::string_view a_name)
	{
		const auto n = FormUtils::ToLower(a_name);
		return n == "hearth" || n == "stone" || n == "minimal" || n == "slate";
	}

	MenuSkin MenuSkinManager::BuiltIn(std::string_view a_name)
	{
		MenuSkin s{};  // Hearth
		const auto n = FormUtils::ToLower(a_name);
		if (n == "stone") {
			// cold grey stone, steel frames, the accent a pale silver-gold
			s.name = "Stone";
			auto& f = Fields();
			for (const auto& fi : f) {
				if (fi.type != 'C') continue;
				const std::string_view g = fi.group;
				if (g == "text" || g == "marks") continue;
				auto& c = At<ImVec4>(s, fi);
				c = Grey(c, 0.85f, ImVec4(0.95f, 1.0f, 1.08f, 1));
			}
			s.gold = { 0.86f, 0.82f, 0.70f, 1.0f };
			s.tabTop = { 0.30f, 0.33f, 0.38f, 1.0f };
			s.tabBottom = { 0.15f, 0.17f, 0.20f, 1.0f };
			s.tabEdge = { 0.70f, 0.74f, 0.80f, 1.0f };
			s.select = { 0.28f, 0.32f, 0.38f, 1.0f };
			s.slotTop = { 0.22f, 0.24f, 0.28f, 1.0f };
			s.slotTopHover = { 0.28f, 0.31f, 0.36f, 1.0f };
			s.slotBottom = { 0.08f, 0.09f, 0.11f, 1.0f };
			s.slotEdge = { 0.62f, 0.66f, 0.72f, 1.0f };
			s.cellRounding = 1.0f;
			s.slotRounding = 1.5f;
		} else if (n == "minimal") {
			// flat, thin, no glow: the items speak
			s.name = "Minimal";
			s.gradient = 0.0f;
			s.innerShadow = 0.0f;
			s.glow = 0.45f;
			s.cellRounding = 0.0f;
			s.slotRounding = 0.0f;
			s.panelRounding = 0.0f;
			s.borderWidth = 1.0f;
			s.panelBg = { 0.035f, 0.035f, 0.035f, 1.0f };
			s.paneBg = { 0.0f, 0.0f, 0.0f, 0.35f };
			s.frame = { 0.30f, 0.30f, 0.30f, 1.0f };
			s.cellTop = { 0.085f, 0.085f, 0.085f, 1.0f };
			s.cellTopHover = { 0.14f, 0.14f, 0.14f, 1.0f };
			s.cellEdge = { 0.17f, 0.17f, 0.17f, 1.0f };
			s.cellEdgeHover = { 0.60f, 0.60f, 0.60f, 1.0f };
			s.emptyTop = s.cellTop;
			s.emptyTopHover = s.cellTopHover;
			s.emptyEdge = s.cellEdge;
			s.slotTop = { 0.16f, 0.16f, 0.16f, 1.0f };
			s.slotTopHover = { 0.22f, 0.22f, 0.22f, 1.0f };
			s.slotEdge = { 0.55f, 0.55f, 0.55f, 1.0f };
			s.tabTop = s.tabBottom = { 0.20f, 0.20f, 0.20f, 1.0f };
			s.tabEdge = { 0.85f, 0.85f, 0.85f, 1.0f };
			s.tabIdleTop = s.tabIdleBottom = { 0.07f, 0.07f, 0.07f, 1.0f };
			s.select = { 0.25f, 0.25f, 0.25f, 1.0f };
			s.gold = { 0.92f, 0.92f, 0.92f, 1.0f };
			s.title = { 0.97f, 0.97f, 0.97f, 1.0f };
		} else if (n == "slate") {
			// the old cyan Studio look
			s.name = "Slate";
			for (const auto& fi : Fields()) {
				if (fi.type != 'C') continue;
				const std::string_view g = fi.group;
				if (g == "text" || g == "marks") continue;
				auto& c = At<ImVec4>(s, fi);
				c = Grey(c, 0.9f, ImVec4(0.85f, 1.05f, 1.35f, 1));
			}
			s.gold = { 0.22f, 0.80f, 0.96f, 1.0f };
			s.tabTop = { 0.14f, 0.52f, 0.68f, 1.0f };
			s.tabBottom = { 0.07f, 0.28f, 0.40f, 1.0f };
			s.tabEdge = { 0.34f, 0.87f, 1.0f, 1.0f };
			s.select = { 0.14f, 0.52f, 0.68f, 1.0f };
			s.slotTop = { 0.10f, 0.26f, 0.36f, 1.0f };
			s.slotTopHover = { 0.14f, 0.34f, 0.46f, 1.0f };
			s.slotBottom = { 0.03f, 0.08f, 0.12f, 1.0f };
			s.slotEdge = { 0.34f, 0.80f, 0.96f, 1.0f };
			s.questTop = { 0.10f, 0.40f, 0.50f, 1.0f };
			s.questBottom = { 0.04f, 0.16f, 0.22f, 1.0f };
			s.questEdge = { 0.40f, 0.90f, 1.0f, 1.0f };
			s.cellRounding = 4.0f;
			s.slotRounding = 5.0f;
			s.panelRounding = 8.0f;
		}
		if (n == "stone" || n == "minimal" || n == "slate") DeriveTween(s);
		if (n == "minimal") {
			s.tweenPlateTip = 0.0f;
			s.tweenShowOrnaments = false;
			s.tweenShowEmblem = false;
		}
		return s;
	}

	void MenuSkinManager::Init()
	{
		std::error_code ec;
		std::filesystem::create_directories(Dir(), ec);
		for (const char* n : { "Hearth", "Stone", "Minimal", "Slate" }) {
			const auto p = Dir() / (std::string(n) + ".json");
			if (std::filesystem::exists(p, ec)) continue;
			std::ofstream out(p, std::ios::binary | std::ios::trunc);
			out << ToJson(BuiltIn(n)).dump(2);
		}
		const auto want = Core::ConfigManager::GetSingleton()->Get().menuSkin;
		if (!Load(want.empty() ? "Hearth" : want)) Load("Hearth");
		const auto tween = Core::ConfigManager::GetSingleton()->Get().tweenSkin;
		if (!tween.empty() && !LoadTween(tween)) LoadTween({});  // gone: the windows' one
	}

	std::vector<std::string> MenuSkinManager::List() const
	{
		if (cacheValid_) return cache_;
		cache_ = UserFiles::Names("MenuSkins");
		cacheValid_ = true;
		return cache_;
	}

	bool MenuSkinManager::Peek(std::string_view a_name, MenuSkin& a_out)
	{
		return Read(FormUtils::SanitizeFilename(std::string(a_name)), a_out);
	}

	bool MenuSkinManager::Read(const std::string& a_name, MenuSkin& a_out)
	{
		const std::string& name = a_name;
		MenuSkin          s = BuiltIn(name);  // a built-in base under the file: fields a file lacks keep sane values
		s.name = name;
		const auto        p = UserFiles::Find(UserFiles::Json("MenuSkins", name));
		std::error_code   ec;
		bool              tweenInFile = IsBuiltIn(name);
		if (std::filesystem::exists(p, ec)) {
			try {
				std::ifstream in(p, std::ios::binary);
				const auto    j = nlohmann::json::parse(in, nullptr, true, true);
				tweenInFile = j.contains("tween");
				FromJson(j, s);
			} catch (const std::exception& e) {
				logger::warn("[MenuSkin] '{}' not read: {}", name, e.what());
				if (!IsBuiltIn(name)) return false;
			}
		} else if (!IsBuiltIn(name)) {
			return false;
		}
		s.name = name;
		if (!tweenInFile) DeriveTween(s);  // an older / user skin: the Tab menu follows its colours
		a_out = std::move(s);
		return true;
	}

	bool MenuSkinManager::LoadTween(std::string_view a_name)
	{
		const std::string name = a_name.empty() ? std::string{} : FormUtils::SanitizeFilename(std::string(a_name));
		if (!name.empty()) {
			MenuSkin s;
			if (!Read(name, s)) return false;
			g_tweenSkin = std::move(s);
		}
		tweenName_ = name;
		if (Core::ConfigManager::GetSingleton()->Get().tweenSkin != name) Core::ConfigManager::GetSingleton()->Update([name](Core::PluginConfig& c) { c.tweenSkin = name; });
		logger::info("[MenuSkin] the Tab menu's skin: '{}'.", name.empty() ? "the windows' one" : name);
		return true;
	}

	bool MenuSkinManager::Load(std::string_view a_name)
	{
		const std::string name = FormUtils::SanitizeFilename(std::string(a_name));
		MenuSkin          s;
		if (!Read(name, s)) return false;
		g_skin = s;
		if (Core::ConfigManager::GetSingleton()->Get().menuSkin != name) Core::ConfigManager::GetSingleton()->Update([name](Core::PluginConfig& c) { c.menuSkin = name; });
		logger::info("[MenuSkin] window skin '{}'.", name);
		return true;
	}

	bool MenuSkinManager::Parse(const nlohmann::json& a_j, MenuSkin& a_out)
	{
		if (!a_j.is_object()) return false;
		try {
			MenuSkin s;
			FromJson(a_j, s);
			if (!a_j.contains("tween")) DeriveTween(s);
			a_out = std::move(s);
			return true;
		} catch (const nlohmann::json::exception&) {
			return false;
		}
	}

	nlohmann::json MenuSkinManager::AsJson(const MenuSkin& a_s) { return ToJson(a_s); }
	nlohmann::json MenuSkinManager::InUse() const { return ToJson(g_skin); }

	bool MenuSkinManager::Put(std::string_view a_name, const nlohmann::json& a_file)
	{
		const std::string name = FormUtils::SanitizeFilename(std::string(a_name));
		MenuSkin          want;
		const bool        told = Parse(a_file, want);
		const bool        there = Load(name);
		want.name = name;
		if (there && (!told || ToJson(g_skin) == ToJson(want))) return true;
		if (!told || name.empty()) return there;
		g_skin = std::move(want);
		std::string m;
		return Save(there && !Themes::IsCopy(name) ? Themes::CopyName("MenuSkins", name) : name, m);  // changed by hand since: that stays
	}

	namespace
	{
		float Lum(const ImVec4& a_c)
		{
			const auto f = [](float x) { return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f); };
			return 0.2126f * f(a_c.x) + 0.7152f * f(a_c.y) + 0.0722f * f(a_c.z);
		}
		float Contrast(const ImVec4& a_a, const ImVec4& a_b)
		{
			const float a = Lum(a_a), b = Lum(a_b);
			return (std::max(a, b) + 0.05f) / (std::min(a, b) + 0.05f);
		}
		// a word's colour moved towards white or black until it reads on a_back
		ImVec4 Reads(ImVec4 a_c, const ImVec4& a_back, float a_need)
		{
			const ImVec4 to = Lum(a_back) > 0.18f ? ImVec4(0, 0, 0, 1) : ImVec4(1, 1, 1, 1);
			a_c.w = 1.0f;
			// on the right side of it too: black on a dark grey fails where the panel is darker still
			const auto wrong = [&]() { return to.x > 0.5f ? Lum(a_c) < Lum(a_back) : Lum(a_c) > Lum(a_back); };
			for (int i = 0; i < 50 && (wrong() || Contrast(a_c, a_back) < a_need); ++i) a_c = Mix(a_c, to, 0.06f);
			return a_c;
		}
		// a background moved towards a_base until a_word reads on it
		ImVec4 Under(ImVec4 a_c, const ImVec4& a_base, const ImVec4& a_word, float a_need)
		{
			for (int i = 0; i < 50 && Contrast(a_c, a_word) < a_need; ++i) a_c = Mix(a_c, a_base, 0.08f);
			return a_c;
		}
	}

	void MenuSkinManager::Recolour(MenuSkin& a_s, const ImVec4& a_accent, const ImVec4& a_back)
	{
		auto&        s = a_s;
		ImVec4       bg(a_back.x, a_back.y, a_back.z, 1.0f);
		// neither white nor black reads on a middle grey: a little darker or lighter then
		for (const bool down = Lum(bg) < 0.20f; Lum(bg) > 0.12f && Lum(bg) < 0.30f;) bg = Mix(bg, down ? ImVec4(0, 0, 0, 1) : ImVec4(1, 1, 1, 1), 0.04f);
		const ImVec4 ac(a_accent.x, a_accent.y, a_accent.z, 1.0f), black(0, 0, 0, 1), white(1, 1, 1, 1);
		const bool   light = Lum(bg) > 0.18f;
		const ImVec4 up = light ? black : white;
		const auto   alpha = [](ImVec4 c, float a) { c.w = a; return c; };
		s.panelBg = bg;
		s.paneBg = alpha(Mix(bg, black, light ? 0.05f : 0.35f), 0.90f);
		s.popupTop = alpha(Mix(bg, up, 0.04f), 0.99f);
		s.popupBottom = alpha(Mix(bg, black, light ? 0.06f : 0.25f), 0.99f);
		s.stageTop = Mix(bg, up, 0.06f);
		s.stageBottom = Mix(bg, black, light ? 0.18f : 0.25f);
		s.worldDim = alpha(Mix(bg, black, 0.35f), s.worldDim.w);
		s.worldDimFar = alpha(Mix(bg, black, 0.20f), s.worldDimFar.w);
		// words, on the darkest (lightest) thing they may lie on
		const ImVec4 hard = light ? s.popupBottom : s.popupTop;
		s.title = Reads(Mix(bg, up, 0.94f), hard, 7.0f);
		s.label = Reads(Mix(bg, up, 0.84f), hard, 5.5f);
		s.desc = Reads(Mix(bg, up, 0.74f), hard, 4.8f);
		s.effect = Reads(Mix(Mix(bg, up, 0.80f), ImVec4(0.45f, 0.62f, 1.0f, 1), 0.18f), hard, 4.8f);
		s.gold = Reads(ac, hard, 3.6f);
		s.good = Reads(ImVec4(0.45f, 0.85f, 0.50f, 1), hard, 3.4f);
		s.bad = Reads(ImVec4(0.95f, 0.36f, 0.32f, 1), hard, 3.4f);
		s.magicka = Reads(ImVec4(0.35f, 0.58f, 1.0f, 1), hard, 3.4f);
		s.enchanted = Reads(ImVec4(0.36f, 0.62f, 1.0f, 1), hard, 3.0f);
		s.quest = Reads(ImVec4(1.0f, 0.78f, 0.30f, 1), hard, 3.0f);
		s.stolen = s.bad;
		s.worn = s.good;
		s.canDrop = s.gold;
		s.frame = Mix(bg, s.gold, 0.55f);
		s.cellTop = Mix(bg, up, light ? 0.05f : 0.07f);
		s.cellTopHover = Mix(bg, up, light ? 0.10f : 0.13f);
		s.cellBottom = Mix(bg, black, light ? 0.10f : 0.30f);
		s.cellEdge = Mix(bg, s.frame, 0.45f);
		s.cellEdgeHover = Mix(s.frame, s.gold, 0.4f);
		s.questTop = Mix(bg, s.quest, 0.42f);
		s.questBottom = Mix(bg, s.quest, 0.18f);
		s.questEdge = s.quest;
		s.magicTop = Mix(bg, s.enchanted, 0.36f);
		s.magicBottom = Mix(bg, s.enchanted, 0.14f);
		s.magicEdge = s.enchanted;
		s.slotTop = Mix(bg, ac, 0.28f);
		s.slotTopHover = Mix(bg, ac, 0.38f);
		s.slotBottom = Mix(bg, ac, 0.12f);
		s.slotEdge = Mix(s.frame, s.gold, 0.4f);
		s.emptyTop = Under(s.cellTop, bg, s.label, 4.6f);
		s.emptyTopHover = s.cellTopHover;
		s.emptyBottom = Under(s.cellBottom, bg, s.label, 4.6f);
		s.emptyEdge = s.cellEdge;
		s.spellTop = s.magicTop;
		s.spellBottom = s.magicBottom;
		s.spellEdge = s.magicEdge;
		s.quickBg = alpha(bg, 0.88f);
		s.quickEdge = alpha(s.frame, 0.80f);
		s.spellCellTop = Mix(s.cellTop, s.enchanted, 0.06f);
		s.spellCellBottom = Mix(s.cellBottom, s.enchanted, 0.04f);
		s.tabTop = Mix(bg, ac, 0.42f);
		s.tabBottom = Mix(bg, ac, 0.22f);
		s.tabEdge = s.gold;
		s.tabText = Reads(s.title, s.tabTop, 5.2f);
		{
			const ImVec4 away = Lum(s.tabText) > Lum(s.tabTop) ? black : white;
			s.tabTop = Under(s.tabTop, away, s.tabText, 4.6f);
			s.tabBottom = Under(s.tabBottom, away, s.tabText, 4.6f);
		}
		s.tabIdleTop = Mix(bg, up, 0.06f);
		s.tabIdleBottom = Mix(bg, black, light ? 0.04f : 0.15f);
		s.tabIdleText = s.desc;
		s.select = Under(Mix(bg, ac, 0.40f), bg, s.label, 4.8f);
		DeriveTween(s);
		// the plates of the Tab menu, lighter and darker than the panel
		s.tweenText = Reads(s.tweenText, s.tweenPlateTop, 5.0f);
		s.tweenPlateBottom = alpha(Under(alpha(s.tweenPlateBottom, 1.0f), bg, s.tweenText, 5.6f), 0.92f);
	}

	void MenuSkinManager::RecolourInUse(const ImVec4& a_accent, const ImVec4& a_back)
	{
		Recolour(g_skin, a_accent, a_back);
		std::string name = g_skin.name;
		if (!Themes::IsCopy(name)) name = Themes::CopyName("MenuSkins", name);
		std::string m;
		Save(name, m);
	}

	bool MenuSkinManager::Save(std::string_view a_name, std::string& a_msg)
	{
		const std::string name = FormUtils::SanitizeFilename(std::string(a_name));
		if (name.empty()) {
			a_msg = Tr("Give the skin a name.", "Дайте скину имя.");
			return false;
		}
		g_skin.name = name;
		FormUtils::WriteTextFileAtomicAsync(UserFiles::Own(UserFiles::Json("MenuSkins", name)), ToJson(g_skin).dump(2));
		cacheValid_ = false;
		Core::ConfigManager::GetSingleton()->Update([name](Core::PluginConfig& c) { c.menuSkin = name; });
		if (!tweenName_.empty() && FormUtils::ToLower(tweenName_) == FormUtils::ToLower(name)) CopyGroup(g_skin, g_tweenSkin, "tween");  // the same file
		a_msg = std::format("{} {}.json", Tr("Saved", "Сохранено:"), name);
		return true;
	}

	void MenuSkinManager::ResetToBuiltIn() { ResetToBuiltIn(g_skin); }
	void MenuSkinManager::TakeFromHudSkin() { TakeFromHudSkin(g_skin); }

	void MenuSkinManager::ResetToBuiltIn(MenuSkin& a_s)
	{
		const std::string name = a_s.name;
		a_s = BuiltIn(IsBuiltIn(name) ? name : "Hearth");
		a_s.name = name;
	}

	void MenuSkinManager::TakeFromHudSkin(MenuSkin& a_s)
	{
		HUD::SkinPack pack;
		const auto    preset = HUD::HudLayoutEngine::GetSingleton()->GetPresetCopy();
		if (!HUD::SkinManager::GetSingleton()->LoadSkin(preset.activeSkin, pack)) return;
		const ImVec4 accent = pack.accentStart.w > 0.01f ? pack.accentStart : Mix(pack.borderColor, pack.textColor, 0.5f);
		auto&        s = a_s;
		s.gold = ImVec4(accent.x, accent.y, accent.z, 1.0f);
		s.frame = ImVec4(pack.borderColor.x, pack.borderColor.y, pack.borderColor.z, 1.0f);
		s.cellEdgeHover = s.frame;
		s.slotEdge = Mix(s.frame, s.gold, 0.4f);
		s.questEdge = s.gold;
		s.questTop = Mix(ImVec4(0.06f, 0.06f, 0.06f, 1), s.gold, 0.45f);
		s.questBottom = Mix(ImVec4(0.02f, 0.02f, 0.02f, 1), s.gold, 0.18f);
		s.tabEdge = s.gold;
		s.tabTop = Mix(ImVec4(0.08f, 0.08f, 0.08f, 1), s.gold, 0.35f);
		s.tabBottom = Mix(ImVec4(0.03f, 0.03f, 0.03f, 1), s.gold, 0.15f);
		s.select = s.tabTop;
		s.title = ImVec4(pack.textColor.x, pack.textColor.y, pack.textColor.z, 1.0f);
		const ImVec4 bg = pack.bgColor;
		s.panelBg = ImVec4(bg.x, bg.y, bg.z, 1.0f);
		s.cellTop = Mix(s.panelBg, ImVec4(1, 1, 1, 1), 0.07f);
		s.cellTopHover = Mix(s.panelBg, ImVec4(1, 1, 1, 1), 0.13f);
		s.cellBottom = Mix(s.panelBg, ImVec4(0, 0, 0, 1), 0.3f);
		s.cellEdge = Mix(s.panelBg, s.frame, 0.45f);
		DeriveTween(s);
	}

	void MenuSkinManager::DeriveTween(MenuSkin& a_s)
	{
		auto& s = a_s;
		auto  alpha = [](ImVec4 a_c, float a_a) { a_c.w = a_a; return a_c; };
		s.tweenHeaderBg = alpha(s.panelBg, 0.88f);
		s.tweenHeaderEdge = alpha(s.frame, 0.90f);
		s.tweenPlateTop = alpha(Mix(s.panelBg, ImVec4(1, 1, 1, 1), 0.06f), 0.92f);
		s.tweenPlateBottom = alpha(Mix(s.panelBg, ImVec4(0, 0, 0, 1), 0.40f), 0.92f);
		s.tweenPlateEdge = alpha(Mix(s.frame, s.label, 0.2f), 0.85f);
		s.tweenPlateEdgeActive = alpha(s.gold, 1.0f);
		s.tweenText = alpha(s.label, 1.0f);
		s.tweenTextActive = alpha(s.title, 1.0f);
		s.tweenOption = alpha(s.desc, 0.55f);
		s.tweenOptionActive = alpha(s.title, 1.0f);
		s.tweenSelectBg = alpha(s.gold, 0.16f);
		s.tweenEmblem = alpha(Mix(s.frame, s.label, 0.3f), 0.55f);
		s.tweenEmblemActive = alpha(s.gold, 1.0f);
		s.tweenXpFill = alpha(Mix(s.magicka, ImVec4(1, 1, 1, 1), 0.35f), 1.0f);
		s.tweenXpFillEnd = alpha(s.magicka, 1.0f);
		s.tweenXpBg = alpha(s.paneBg, 0.90f);
		s.tweenPlateTip = std::clamp(18.0f - s.panelRounding * 0.5f, 0.0f, 40.0f);
		s.tweenGlow = std::clamp(s.glow, 0.0f, 2.5f);
	}

	void MenuSkinManager::DrawEditor(std::string_view a_onlyGroup)
	{
		auto& s = g_skin;
		// pick / save
		{
			const auto list = List();
			ImGui::SetNextItemWidth(200);
			if (UI::BeginComboW(Tr("Skin", "Скин"), s.name.c_str())) {
				for (const auto& n : list) {
					if (UI::ComboItem(n.c_str(), n == s.name)) Load(n);
				}
				UI::EndComboW();
			}
			static std::string saveName;
			static std::string msg;
			if (saveName.empty()) saveName = s.name;
			ImGui::SetNextItemWidth(200);
			ImGui::InputText("##msname", &saveName);
			ImGui::SameLine();
			if (ImGui::Button(Tr("Save as", "Сохранить как"))) Save(saveName, msg);
			ImGui::SameLine();
			if (ImGui::Button(Tr("Reset", "Сбросить"))) ResetToBuiltIn();
			ImGui::SameLine();
			if (ImGui::Button(Tr("Colours of the HUD skin", "Цвета HUD-скина"))) TakeFromHudSkin();
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Accent, frames, text and background from the HUD's current skin.", "Акцент, рамки, текст и фон из текущего скина HUD."));
			if (!msg.empty()) ImGui::TextColored(Theme::kMuted, "%s", msg.c_str());
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Changes show at once; \"Save as\" keeps them.", "Изменения видны сразу; «Сохранить как» сохраняет их."));
		}
		DrawFields(s, a_onlyGroup);
	}

	void MenuSkinManager::DrawTweenEditor()
	{
		const auto list = List();
		const bool own = !tweenName_.empty();
		{
			const std::string same = std::format("{} ({})", Tr("As the windows", "Как у окон"), g_skin.name);
			ImGui::SetNextItemWidth(260);
			if (UI::BeginComboW(Tr("Skin of the Tab menu", "Скин меню Tab"), own ? tweenName_.c_str() : same.c_str())) {
				if (UI::ComboItem(same.c_str(), !own)) LoadTween({});
				ImGui::Separator();
				for (const auto& n : list) {
					if (UI::ComboItem(n.c_str(), own && n == tweenName_)) LoadTween(n);
				}
				UI::EndComboW();
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", Tr("Only the skin's \"The Tab menu\" group is used: the inventory keeps its own skin.",
					"Берётся только группа «Меню Tab» этого скина: у инвентаря остаётся свой скин."));
			}
		}
		if (!own) {
			// the windows' skin: edited, saved and reset as in the window skin editor
			ImGui::TextColored(Theme::kMuted, Tr("Edits the windows' skin \"%s\".", "Правится скин окон «%s»."), g_skin.name.c_str());
			DrawEditor("tween");
			return;
		}
		// its own skin: only its "tween" group is changed, saved and reset
		static std::string saveName, msg, forSkin;
		if (forSkin != tweenName_) {
			forSkin = tweenName_;
			saveName = tweenName_;
			msg.clear();
		}
		ImGui::SetNextItemWidth(200);
		ImGui::InputText("##tsname", &saveName);
		ImGui::SameLine();
		if (ImGui::Button(Tr("Save as", "Сохранить как"))) {
			const std::string name = FormUtils::SanitizeFilename(saveName);
			if (name.empty()) {
				msg = Tr("Give the skin a name.", "Дайте скину имя.");
			} else {
				// the file keeps its other groups (its windows' look); only the Tab menu's part is written
				MenuSkin file;
				if (!Read(name, file)) file = g_tweenSkin;
				CopyGroup(g_tweenSkin, file, "tween");
				file.name = name;
				FormUtils::WriteTextFileAtomicAsync(UserFiles::Own(UserFiles::Json("MenuSkins", name)), ToJson(file).dump(2));
				cacheValid_ = false;
				if (FormUtils::ToLower(name) == FormUtils::ToLower(g_skin.name)) CopyGroup(g_tweenSkin, g_skin, "tween");
				g_tweenSkin = file;
				tweenName_ = name;
				forSkin = name;
				Core::ConfigManager::GetSingleton()->Update([name](Core::PluginConfig& c) { c.tweenSkin = name; });
				msg = std::format("{} {}.json", Tr("Saved", "Сохранено:"), name);
			}
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Reset", "Сбросить"))) {
			MenuSkin base;
			if (!Read(tweenName_, base)) base = BuiltIn("Hearth");  // as in its file
			CopyGroup(base, g_tweenSkin, "tween");
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Colours of the HUD skin", "Цвета HUD-скина"))) {
			MenuSkin tmp = g_tweenSkin;
			TakeFromHudSkin(tmp);
			CopyGroup(tmp, g_tweenSkin, "tween");
		}
		if (!msg.empty()) ImGui::TextColored(Theme::kMuted, "%s", msg.c_str());
		ImGui::TextColored(Theme::kMuted, "%s", Tr("Changes show at once; \"Save as\" writes the Tab menu's part into the skin file.",
			"Изменения видны сразу; «Сохранить как» записывает в файл скина только часть меню Tab."));
		DrawFields(g_tweenSkin, "tween");
	}

	void MenuSkinManager::DrawFields(MenuSkin& a_s, std::string_view a_onlyGroup)
	{
		auto& s = a_s;
		const bool ru = std::string_view(Tr("en", "ru")) == "ru";
		std::string_view group;
		bool             open = false;
		for (const auto& f : Fields()) {
			if (!a_onlyGroup.empty() && f.group != a_onlyGroup) continue;
			if (f.group != group) {
				group = f.group;
				open = a_onlyGroup.empty() ? ImGui::CollapsingHeader(GroupName(group)) : true;
			}
			if (!open) continue;
			ImGui::PushID(f.name);
			const char* label = ru ? f.ru : f.en;
			if (f.type == 'C') {
				ImGui::ColorEdit4(label, &At<ImVec4>(s, f).x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
			} else if (f.type == 'F') {
				ImGui::SetNextItemWidth(180);
				ImGui::SliderFloat(label, &At<float>(s, f), f.lo, f.hi, "%.2f");
			} else {
				ImGui::Checkbox(label, &At<bool>(s, f));
			}
			ImGui::PopID();
		}
	}
}
