#include "UI/TweenWindow.h"
#include <imgui_internal.h>
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "HUD/HudLayoutEngine.h"
#include "UI/InventoryMenu.h"
#include "UI/Clock.h"
#include "UI/Localization.h"
#include "UI/MenuSkin.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "UI/WheelCombo.h"

// The vanilla actions (the wait key through the menu-open handler, the journal's address, the skills'
// delegate sequence) and the option-file format come from jpsteel's skyrim-tweenmenu (GPL-3).

namespace Elerium::UI
{
	namespace
	{
		std::uint64_t NowMs() { return GetTickCount64(); }

		RE::GPtr<RE::IMenu> VanillaTween()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMenu(RE::TweenMenu::MENU_NAME) : RE::GPtr<RE::IMenu>{};
		}
		bool VanillaTweenOpen()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui && ui->IsMenuOpen(RE::TweenMenu::MENU_NAME);
		}

		// a GameDelegate call of the hidden vanilla tween movie (args[0] is the response id)
		bool TweenDelegate(const char* a_method, double a_arg)
		{
			auto menu = VanillaTween();
			if (!menu || !menu->fxDelegate || !menu->uiMovie) return false;
			RE::GFxValue args[2]{ RE::GFxValue(0.0), RE::GFxValue(a_arg) };
			menu->fxDelegate->Callback(menu->uiMovie.get(), a_method, args, 2);
			return true;
		}

		void CloseVanillaTween()
		{
			if (VanillaTweenOpen()) RE::TweenMenu::CloseTweenMenu();
		}

		void OpenQuestsJournal(bool a_scrollSpeedIncrease)
		{
			using func_t = void (*)(bool);
			static REL::Relocation<func_t> func{ RELOCATION_ID(52428, 53327) };
			func(a_scrollSpeedIncrease);
		}

		void SendModEvent(const std::string& a_name)
		{
			SKSE::ModCallbackEvent ev{ RE::BSFixedString(a_name), RE::BSFixedString(), 0.0f, nullptr };
			if (auto* src = SKSE::GetModCallbackEventSource()) src->SendEvent(&ev);
		}

		// the vanilla Wait menu, exactly as its key opens it (the menu needs the game's own setup)
		void TriggerVanillaWait(std::uint32_t a_dik)
		{
			auto* menuControls = RE::MenuControls::GetSingleton();
			auto* userEvents = RE::UserEvents::GetSingleton();
			if (!menuControls || !menuControls->menuOpenHandler || !userEvents) {
				logger::warn("[TweenWindow] no menu-open handler for Wait.");
				return;
			}
			auto* event = RE::ButtonEvent::Create(RE::INPUT_DEVICE::kKeyboard, userEvents->wait, a_dik, 1.0f, 0.0f);
			if (!event) return;
			if (menuControls->menuOpenHandler->CanProcess(event)) menuControls->menuOpenHandler->ProcessButton(event);
			event->~ButtonEvent();
			RE::free(event);
		}

		// upper case for Latin and Cyrillic (UTF-8); anything else as it is
		std::string Upper(std::string_view a_s)
		{
			std::string o;
			o.reserve(a_s.size());
			for (std::size_t i = 0; i < a_s.size(); ++i) {
				const auto c = static_cast<unsigned char>(a_s[i]);
				if (c >= 'a' && c <= 'z') {
					o.push_back(static_cast<char>(c - 32));
				} else if (c == 0xD0 && i + 1 < a_s.size()) {
					const auto d = static_cast<unsigned char>(a_s[i + 1]);
					o.push_back(static_cast<char>(0xD0));
					o.push_back(static_cast<char>(d >= 0xB0 && d <= 0xBF ? d - 0x20 : d));  // а-п
					++i;
				} else if (c == 0xD1 && i + 1 < a_s.size()) {
					const auto d = static_cast<unsigned char>(a_s[i + 1]);
					if (d >= 0x80 && d <= 0x8F) {  // р-я
						o.push_back(static_cast<char>(0xD0));
						o.push_back(static_cast<char>(d + 0x20));
					} else if (d == 0x91) {  // ё
						o.push_back(static_cast<char>(0xD0));
						o.push_back(static_cast<char>(0x81));
					} else {
						o.push_back(static_cast<char>(c));
						o.push_back(static_cast<char>(d));
					}
					++i;
				} else {
					o.push_back(static_cast<char>(c));
				}
			}
			return o;
		}

		std::string Translated(const std::string& a_s)
		{
			if (a_s.empty() || a_s[0] != '$') return a_s;
			std::string out;
			if (SKSE::Translation::Translate(a_s, out) && !out.empty()) return out;
			return a_s.substr(1);
		}

		int CategoryOf(std::string_view a_s)
		{
			const auto s = FormUtils::ToLower(a_s);
			if (s == "top") return 0;
			if (s == "left") return 1;
			if (s == "right") return 2;
			return 3;
		}

		ImU32 Col(const ImVec4& a_c, float a_a) { return SkinCol(a_c, a_a); }

		ImVec2 Measure(ImFont* a_f, float a_size, const std::string& a_s) { return a_f->CalcTextSizeA(a_size, FLT_MAX, 0.0f, a_s.c_str()); }

		void Text(ImDrawList* a_dl, ImFont* a_f, float a_size, ImVec2 a_pos, ImU32 a_col, const std::string& a_s, float a_shadow)
		{
			a_pos = ImVec2(std::floor(a_pos.x), std::floor(a_pos.y));
			if (a_shadow > 0.0f) a_dl->AddText(a_f, a_size, ImVec2(a_pos.x + 1, a_pos.y + 1.5f), IM_COL32(0, 0, 0, static_cast<int>(200 * a_shadow)), a_s.c_str());
			a_dl->AddText(a_f, a_size, a_pos, a_col, a_s.c_str());
		}

		// a soft band: transparent at the ends, a_col in the middle (horizontal)
		void Band(ImDrawList* a_dl, ImVec2 a_p0, ImVec2 a_p1, ImU32 a_col, bool a_fadeLeft = true, bool a_fadeRight = true)
		{
			const float mx = (a_p0.x + a_p1.x) * 0.5f;
			const ImU32 clear = a_col & ~IM_COL32_A_MASK;
			a_dl->AddRectFilledMultiColor(a_p0, ImVec2(mx, a_p1.y), a_fadeLeft ? clear : a_col, a_col, a_col, a_fadeLeft ? clear : a_col);
			a_dl->AddRectFilledMultiColor(ImVec2(mx, a_p0.y), a_p1, a_col, a_fadeRight ? clear : a_col, a_fadeRight ? clear : a_col, a_col);
		}

		std::array<ImVec2, 6> Hex(ImVec2 a_c, float a_w, float a_h, float a_tip, float a_grow)
		{
			const float x0 = a_c.x - a_w * 0.5f - a_grow, x1 = a_c.x + a_w * 0.5f + a_grow;
			const float y0 = a_c.y - a_h * 0.5f - a_grow, y1 = a_c.y + a_h * 0.5f + a_grow;
			const float t = std::min(a_tip, a_h * 0.5f);
			return { ImVec2(x0 + t, y0), ImVec2(x1 - t, y0), ImVec2(x1, a_c.y), ImVec2(x1 - t, y1), ImVec2(x0 + t, y1), ImVec2(x0, a_c.y) };
		}

		// a plate: a long hexagon with a gradient, a double edge, knots at the ends and a glow when chosen
		void Plate(ImDrawList* a_dl, const MenuSkin& a_sk, ImVec2 a_c, float a_w, float a_h, float a_k, bool a_active, float a_alpha, ImFont* a_font,
			float a_fontPx, const std::string& a_label)
		{
			const float tip = a_sk.tweenPlateTip * a_k;
			const ImVec4 edge = a_active ? a_sk.tweenPlateEdgeActive : a_sk.tweenPlateEdge;
			if (a_active && a_sk.tweenGlow > 0.01f) {
				for (int i = 4; i >= 1; --i) {
					const auto g = Hex(a_c, a_w, a_h, tip, static_cast<float>(i) * 2.2f * a_k);
					a_dl->AddPolyline(g.data(), 6, Col(a_sk.tweenPlateEdgeActive, a_alpha * 0.10f * a_sk.tweenGlow * (5 - i) / 4.0f), ImDrawFlags_Closed, 2.4f * a_k);
				}
			}
			const auto p = Hex(a_c, a_w, a_h, tip, 0.0f);
			const int  v0 = a_dl->VtxBuffer.Size;
			a_dl->AddConvexPolyFilled(p.data(), 6, Col(a_sk.tweenPlateTop, a_alpha));
			const int v1 = a_dl->VtxBuffer.Size;
			ImGui::ShadeVertsLinearColorGradientKeepAlpha(a_dl, v0, v1, ImVec2(a_c.x, a_c.y - a_h * 0.5f), ImVec2(a_c.x, a_c.y + a_h * 0.5f),
				Col(a_sk.tweenPlateTop, 1.0f), Col(a_sk.tweenPlateBottom, 1.0f));
			if (a_active) Band(a_dl, ImVec2(a_c.x - a_w * 0.36f, a_c.y - a_h * 0.5f + 2 * a_k), ImVec2(a_c.x + a_w * 0.36f, a_c.y + a_h * 0.5f - 2 * a_k), Col(a_sk.tweenSelectBg, a_alpha));
			a_dl->AddPolyline(p.data(), 6, Col(edge, a_alpha), ImDrawFlags_Closed, std::max(1.0f, 1.6f * a_k));
			const auto in = Hex(a_c, a_w, a_h, tip, -3.5f * a_k);
			a_dl->AddPolyline(in.data(), 6, Col(edge, a_alpha * 0.35f), ImDrawFlags_Closed, 1.0f);
			if (a_sk.tweenShowOrnaments) {
				for (int side = -1; side <= 1; side += 2) {
					const float x = a_c.x + side * a_w * 0.5f;  // the tip
					const float s = static_cast<float>(side);
					const ImU32 c = Col(edge, a_alpha * 0.9f);
					const float th = std::max(1.0f, 1.3f * a_k);
					a_dl->AddLine(ImVec2(x + s * 5 * a_k, a_c.y - 6 * a_k), ImVec2(x + s * 11 * a_k, a_c.y), c, th);
					a_dl->AddLine(ImVec2(x + s * 11 * a_k, a_c.y), ImVec2(x + s * 5 * a_k, a_c.y + 6 * a_k), c, th);
					const ImVec2 d(x + s * 17 * a_k, a_c.y);
					const float  r = 3.4f * a_k;
					a_dl->AddQuadFilled(ImVec2(d.x, d.y - r), ImVec2(d.x + r, d.y), ImVec2(d.x, d.y + r), ImVec2(d.x - r, d.y), c);
					a_dl->AddLine(ImVec2(x + s * 22 * a_k, a_c.y), ImVec2(x + s * 36 * a_k, a_c.y), Col(edge, a_alpha * 0.45f), 1.0f);
				}
			}
			const ImVec2 ts = Measure(a_font, a_fontPx, a_label);
			Text(a_dl, a_font, a_fontPx, ImVec2(a_c.x - ts.x * 0.5f, a_c.y - ts.y * 0.5f), Col(a_active ? a_sk.tweenTextActive : a_sk.tweenText, a_alpha), a_label, a_alpha);
		}

		// a double chevron pointing from the centre to a side
		void Chevron(ImDrawList* a_dl, ImVec2 a_c, ImVec2 a_dir, float a_k, ImU32 a_col)
		{
			const ImVec2 n(-a_dir.y, a_dir.x);
			for (int i = 0; i < 2; ++i) {
				const float  r = (20.0f + 9.0f * static_cast<float>(i)) * a_k;
				const ImVec2 tip(a_c.x + a_dir.x * r, a_c.y + a_dir.y * r);
				const ImVec2 b(a_c.x + a_dir.x * (r - 7 * a_k), a_c.y + a_dir.y * (r - 7 * a_k));
				const float  hw = (9.0f + 2.0f * static_cast<float>(i)) * a_k;
				const ImVec2 pts[3] = { ImVec2(b.x + n.x * hw, b.y + n.y * hw), tip, ImVec2(b.x - n.x * hw, b.y - n.y * hw) };
				a_dl->AddPolyline(pts, 3, a_col, ImDrawFlags_None, std::max(1.0f, (i == 0 ? 2.0f : 1.3f) * a_k));
			}
		}
	}

	void TweenWindow::DrawPlate(ImDrawList* a_dl, ImVec2 a_c, float a_w, float a_h, float a_k, bool a_active, float a_alpha, float a_fontPx, const std::string& a_label)
	{
		Plate(a_dl, TS(), a_c, a_w, a_h, a_k, a_active, a_alpha, ImGui::GetFont(), a_fontPx, a_label);
	}

	std::string TweenWindow::Styled(const std::string& a_s) { return TS().tweenUppercase ? Upper(a_s) : a_s; }

	void TweenWindow::PaintText(ImDrawList* a_dl, float a_px, ImVec2 a_pos, ImU32 a_col, const std::string& a_s, float a_shadow)
	{
		Text(a_dl, ImGui::GetFont(), a_px, a_pos, a_col, a_s, a_shadow);
	}

	void TweenWindow::DrawBand(ImDrawList* a_dl, ImVec2 a_p0, ImVec2 a_p1, ImU32 a_col) { Band(a_dl, a_p0, a_p1, a_col); }

	TweenWindow* TweenWindow::GetSingleton()
	{
		static TweenWindow s;
		return &s;
	}

	const char* TweenWindow::DefaultCategoryName(int a_cat)
	{
		switch (a_cat) {
		case 0: return Tr("Character", "Персонаж");
		case 1: return Tr("Inventory", "Инвентарь");
		case 2: return Tr("Journal", "Журнал");
		default: return Tr("World", "Мир");
		}
	}

	std::string TweenWindow::CategoryName(const HUD::TweenLayout& a_layout, int a_cat)
	{
		const auto& n = a_layout.names[static_cast<std::size_t>(std::clamp(a_cat, 0, 3))];
		return n.empty() ? std::string(DefaultCategoryName(a_cat)) : n;
	}

	void TweenWindow::LoadOptionFiles()
	{
		if (filesLoaded_) return;
		filesLoaded_ = true;
		// the option files of jpsteel's TweenMenu (and of the mods that add to it)
		std::error_code ec;
		const std::filesystem::path dir = "Data/interface/tweenoptions";
		if (!std::filesystem::is_directory(dir, ec)) return;
		for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
			if (!e.is_regular_file() || FormUtils::ToLower(FormUtils::PathToUtf8(e.path().extension())) != ".json") continue;
			try {
				std::ifstream  in(e.path(), std::ios::binary);
				const auto     j = nlohmann::json::parse(in, nullptr, true, true);
				if (!j.is_object() || !j.contains("menuName")) continue;
				FileOption o;
				o.id = "json:" + FormUtils::ToLower(FormUtils::PathToUtf8(e.path().stem()));
				o.label = Translated(j.value("menuName", std::string{}));
				o.category = CategoryOf(j.value("category", std::string("bottom")));
				o.priority = j.value("priority", 0);
				if (j.contains("skseName") && j["skseName"].is_string() && !j["skseName"].get<std::string>().empty()) {
					o.target = j["skseName"].get<std::string>();
					// the ones the built-ins already are
					static constexpr std::string_view kBuiltIn[] = { "StatsMenu", "InventoryMenu", "MagicMenu", "MapMenu", "Journal Menu", "Sleep/Wait Menu", "TweenMenu" };
					if (std::ranges::find(kBuiltIn, std::string_view(o.target)) != std::end(kBuiltIn)) continue;
					o.kind = o.target == "CustomSkills" ? Kind::CustomSkills : Kind::Menu;
				} else if (j.contains("papyrus_event") && j["papyrus_event"].is_string()) {
					o.target = j["papyrus_event"].get<std::string>();
					o.kind = Kind::ModEvent;
				} else {
					continue;
				}
				if (o.label.empty()) o.label = o.target;
				files_.push_back(std::move(o));
			} catch (const std::exception& ex) {
				logger::warn("[TweenWindow] '{}' not read: {}", FormUtils::PathToUtf8(e.path().filename()), ex.what());
			}
		}
		std::ranges::stable_sort(files_, [](const FileOption& a, const FileOption& b) { return a.priority > b.priority; });
		logger::info("[TweenWindow] {} option file(s) from Data/interface/tweenoptions.", files_.size());
	}

	std::vector<TweenWindow::Entry> TweenWindow::Entries(const HUD::TweenLayout& a_layout)
	{
		LoadOptionFiles();
		std::vector<Entry> v;
		auto add = [&](const char* a_id, std::string a_label, std::string a_target, Kind a_kind, int a_cat) {
			Entry e;
			e.id = a_id;
			e.label = std::move(a_label);
			e.target = std::move(a_target);
			e.kind = a_kind;
			e.category = a_cat;
			e.order = static_cast<int>(v.size());
			v.push_back(std::move(e));
		};
		add("skills", header_.levelUp ? Tr("Level up", "Новый уровень") : Tr("Skills", "Навыки"), "StatsMenu", Kind::Skills, 0);
		add("inventory", Tr("Items", "Предметы"), std::string(RE::InventoryMenu::MENU_NAME), Kind::Menu, 1);
		add("magic", Tr("Magic", "Магия"), std::string(RE::MagicMenu::MENU_NAME), Kind::Menu, 1);
		add("quests", Tr("Quests", "Задания"), std::string(RE::JournalMenu::MENU_NAME), Kind::Journal, 2);
		add("map", Tr("Map", "Карта"), std::string(RE::MapMenu::MENU_NAME), Kind::Menu, 3);
		add("wait", Tr("Wait", "Ожидание"), std::string(RE::SleepWaitMenu::MENU_NAME), Kind::Wait, 3);
		int i = 0;
		for (const auto& f : files_) {
			Entry e;
			e.id = f.id;
			e.label = f.label;
			e.target = f.target;
			e.kind = f.kind;
			e.category = f.category;
			e.order = 100 + i++;
			e.builtIn = false;
			v.push_back(std::move(e));
		}
		for (auto& e : v) {
			for (const auto& o : a_layout.entries) {
				if (o.id != e.id) continue;
				e.category = std::clamp(o.category, 0, 3);
				e.order = o.order;
				e.hidden = o.hidden;
				break;
			}
		}
		std::ranges::stable_sort(v, [](const Entry& a, const Entry& b) { return a.category != b.category ? a.category < b.category : a.order < b.order; });
		return v;
	}

	void TweenWindow::UpdateHeader()
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		if (!p) return;
		Header h;
		h.level = p->GetLevel();
		if (auto* sk = p->GetInfoRuntimeData().skills; sk && sk->data) {
			h.xp = sk->data->xp;
			h.threshold = std::max(1.0f, sk->data->levelThreshold);
		}
		h.levelUp = h.xp >= h.threshold;
		char buf[0x200]{};
		if (auto* cal = RE::Calendar::GetSingleton()) {
			cal->GetTimeDateString(buf, sizeof(buf), true);
			h.date = Clock::InDate(buf, cal->GetHour(), Clock::Use12h());
		}
		h.gold = p->GetGoldAmount();
		if (auto* av = p->AsActorValueOwner()) {
			h.weight = p->GetWeightInContainer();  // the actor value stands still while the game is paused
			h.weightMax = av->GetActorValue(RE::ActorValue::kCarryWeight);
		}
		h.valid = true;
		header_ = std::move(h);
	}

	void TweenWindow::OnOpen()
	{
		UpdateHeader();
		entries_ = Entries(HUD::HudLayoutEngine::GetSingleton()->GetTweenLayout());
		cat_ = -1;
		shownFor_ = 0.0f;
		action_.reset();
		closing_ = false;
		RE::PlaySound("UIMenuOK");
	}

	void TweenWindow::SetVanillaVisible(bool a_visible)
	{
		auto menu = VanillaTween();
		if (menu && menu->uiMovie) menu->uiMovie->SetVisible(a_visible);
		hiddenByUs_ = !a_visible && menu;
	}

	void TweenWindow::Choose(const Entry& a_e)
	{
		action_ = a_e;
		RE::PlaySound(a_e.kind == Kind::Skills || a_e.kind == Kind::CustomSkills ? "UISkillsForward" : "UIMenuOK");
		InventoryMenu::RequestClose();
	}

	void TweenWindow::OnClosed()
	{
		if (!action_) {
			// closed by Esc / Tab: the vanilla tween goes too
			quietUntil_ = NowMs() + 800;
			closing_ = true;
			RE::PlaySound("UIMenuCancel");
			CloseVanillaTween();
			return;
		}
		const Entry e = *action_;
		action_.reset();
		quietUntil_ = NowMs() + 1500;
		RunAction(e);
	}

	void TweenWindow::RunAction(const Entry& a_e)
	{
		auto* self = GetSingleton();
		logger::info("[TweenWindow] '{}' -> {}.", a_e.id, a_e.target);
		switch (a_e.kind) {
		case Kind::Skills:
		case Kind::CustomSkills:
			// the camera goes up to the sky first (as the vanilla tween does), then the menu
			if (!TweenDelegate("HighlightMenu", 5.0)) logger::warn("[TweenWindow] the vanilla tween's delegate is not there.");
			self->skillsCustom_ = a_e.kind == Kind::CustomSkills;
			self->skillsAt_ = NowMs() + 600;
			self->quietUntil_ = self->skillsAt_ + 1500;
			break;
		case Kind::Journal:
			self->closing_ = true;
			CloseVanillaTween();
			OpenQuestsJournal(false);
			break;
		case Kind::Wait:
			{
				std::uint32_t key = RE::ControlMap::kInvalid;
				if (auto* cm = RE::ControlMap::GetSingleton()) key = cm->GetMappedKey("Wait", RE::INPUT_DEVICE::kKeyboard, RE::ControlMap::InputContextID::kGameplay);
				self->waitKey_ = key == RE::ControlMap::kInvalid || key == 0 ? 0x14 : key;  // T
				self->closing_ = true;
				if (VanillaTweenOpen()) {
					RE::TweenMenu::CloseTweenMenu();  // the wait menu opens once it is gone
				} else {
					self->OnVanillaClosed();
				}
			}
			break;
		case Kind::Menu:
			self->closing_ = true;
			CloseVanillaTween();
			if (auto* q = RE::UIMessageQueue::GetSingleton()) q->AddMessage(a_e.target.c_str(), RE::UI_MESSAGE_TYPE::kShow, nullptr);
			break;
		case Kind::ModEvent:
			self->closing_ = true;
			CloseVanillaTween();
			SendModEvent(a_e.target);
			break;
		}
	}

	void TweenWindow::OnVanillaClosed()
	{
		hiddenByUs_ = false;
		closing_ = false;
		quietUntil_ = 0;  // the next Tab menu starts afresh (a fallback set it to "until it closes")
		if (const auto key = std::exchange(waitKey_, 0u); key != 0) {
			Core::QueueMainTask([key]() { TriggerVanillaWait(key); });
		}
	}

	void TweenWindow::Tick()
	{
		const auto now = NowMs();
		if (skillsAt_ != 0 && now >= skillsAt_) {
			skillsAt_ = 0;
			if (std::exchange(skillsCustom_, false)) {
				SendModEvent("MetaSkillMenu_Open");
			} else {
				TweenDelegate("OpenHighlightedMenu", 1.0);
			}
		}
		if (!VanillaTweenOpen()) {
			hiddenByUs_ = false;
			closing_ = false;
			return;
		}
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		// F11 (the vanilla menus for a while) and a gamepad leave the vanilla Tab menu alone
		const bool on = cfg.inventoryEnabled && cfg.replaceTweenMenu && !InventoryMenu::VanillaMenus() && !InventoryMenu::GamepadInUse();
		if (!on) {
			if (hiddenByUs_ && !InventoryMenu::IsOpen()) SetVanillaVisible(true);  // switched off while it was up
			return;
		}
		if (InventoryMenu::IsOpen() || InventoryMenu::TweenQueued() || Busy() || now < quietUntil_) return;
		if (closing_) {
			// ours is gone, the vanilla tween did not close: give it back rather than leave it invisible
			closing_ = false;
			logger::warn("[TweenWindow] the vanilla tween stayed open: shown again.");
			SetVanillaVisible(true);
			quietUntil_ = ~0ull;  // until it closes
			return;
		}
		// back from the skills (or another menu over the tween): ours comes back when the tween is alone
		auto* ui = RE::UI::GetSingleton();
		auto  tween = VanillaTween();
		for (const auto& m : ui->menuStack) {
			if (m && m.get() != tween.get() && m->menuFlags.all(RE::UI_MENU_FLAGS::kPausesGame)) return;
		}
		SetVanillaVisible(false);
		InventoryMenu::RequestOpenTween();
	}

	// ------------------------------------------------------------------------------------ drawing

	void TweenWindow::Render(float a_dt)
	{
		shownFor_ += a_dt;
		const auto   layout = HUD::HudLayoutEngine::GetSingleton()->GetTweenLayout();
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
		ImGui::SetNextWindowSize(disp, ImGuiCond_Always);
		constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
		                                    ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav;
		if (ImGui::Begin("##EleriumTween", nullptr, kFlags)) {
			Draw(ImGui::GetWindowDrawList(), layout, entries_, true, a_dt);
		}
		ImGui::End();
	}

	void TweenWindow::DrawPreview(float a_dt)
	{
		previewT_ += a_dt;
		if (!header_.valid) {
			header_.level = 16;
			header_.xp = 210.0f;
			header_.threshold = 480.0f;
			header_.date = Tr("Tirdas, 3:56 AM, 3rd of Sun's Dusk, 4E 201", "Тирдас, 3:56, 3-й день Начала морозов, 4Э 201");
			header_.gold = 1250;
			header_.weight = 182.0f;
			header_.weightMax = 300.0f;
		}
		const auto layout = HUD::HudLayoutEngine::GetSingleton()->GetTweenLayout();
		const auto entries = Entries(layout);
		const int  keepCat = cat_;
		cat_ = static_cast<int>(previewT_ / 1.6f) % 4;  // each side in turn
		const float keepShown = shownFor_;
		shownFor_ = 10.0f;
		Draw(ImGui::GetBackgroundDrawList(), layout, entries, false, a_dt);
		cat_ = keepCat;
		shownFor_ = keepShown;
	}

	void TweenWindow::Draw(ImDrawList* a_dl, const HUD::TweenLayout& a_layout, const std::vector<Entry>& a_entries, bool a_input, float)
	{
		const auto&  sk = TS();
		const auto&  io = ImGui::GetIO();
		const ImVec2 disp = io.DisplaySize;
		const float  k = disp.y / 1080.0f * std::clamp(a_layout.scale, 0.5f, 2.0f);
		const float  kh = disp.y / 1080.0f;  // the header keeps the screen's scale
		const float  fs = std::clamp(sk.tweenFont, 0.6f, 1.8f);
		const float  alpha = sk.tweenOpenTime > 0.001f ? std::clamp(shownFor_ / sk.tweenOpenTime, 0.0f, 1.0f) : 1.0f;
		ImFont*      font = ImGui::GetFont();
		auto         up = [&](const std::string& a_s) { return sk.tweenUppercase ? Upper(a_s) : a_s; };
		const ImVec2 c(std::floor(disp.x * (0.5f + a_layout.offsetX)), std::floor(disp.y * (0.5f + a_layout.offsetY)));

		// the visible entries of each side
		std::array<std::vector<const Entry*>, 4> lists;
		for (const auto& e : a_entries) {
			if (!e.hidden) lists[static_cast<std::size_t>(std::clamp(e.category, 0, 3))].push_back(&e);
		}
		for (int i = 0; i < 4; ++i) sel_[i] = std::clamp(sel_[i], 0, std::max(0, static_cast<int>(lists[i].size()) - 1));
		if (cat_ >= 0 && lists[static_cast<std::size_t>(cat_)].empty()) cat_ = -1;

		a_dl->AddRectFilled(ImVec2(0, 0), disp, Col(sk.tweenDim, alpha));

		// ---- the header: level, XP, date
		if (sk.tweenShowHeader) {
			const float bw = std::min(disp.x * 0.9f, 1560.0f * kh);
			const float x0 = std::floor((disp.x - bw) * 0.5f), x1 = x0 + bw;
			const float y0 = std::floor(26.0f * kh), y1 = y0 + std::floor(44.0f * kh);
			const float sl = 16.0f * kh;
			const ImVec2 hp[4] = { ImVec2(x0, y0), ImVec2(x1, y0), ImVec2(x1 - sl, y1), ImVec2(x0 + sl, y1) };
			a_dl->AddConvexPolyFilled(hp, 4, Col(sk.tweenHeaderBg, alpha));
			a_dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y0), Col(sk.tweenHeaderEdge, alpha), std::max(1.0f, 1.2f * kh));
			a_dl->AddLine(ImVec2(x0 + sl, y1), ImVec2(x1 - sl, y1), Col(sk.tweenHeaderEdge, alpha * 0.8f), std::max(1.0f, 1.2f * kh));
			a_dl->AddLine(ImVec2(x0 + sl, y1 + 3 * kh), ImVec2(x1 - sl, y1 + 3 * kh), Col(sk.tweenHeaderEdge, alpha * 0.25f), 1.0f);
			const float  cy = (y0 + y1) * 0.5f;
			const float  smallPx = 15.0f * kh * fs, bigPx = 26.0f * kh * fs, datePx = 17.0f * kh * fs;
			float        x = x0 + 44.0f * kh;
			const std::string lvl = up(Tr("Level", "Уровень"));
			const ImVec2 ls = Measure(font, smallPx, lvl);
			Text(a_dl, font, smallPx, ImVec2(x, cy - ls.y * 0.5f), Col(sk.tweenText, alpha), lvl, alpha);
			x += ls.x + 10.0f * kh;
			const std::string num = std::to_string(header_.level);
			const ImVec2 ns = Measure(font, bigPx, num);
			Text(a_dl, font, bigPx, ImVec2(x, cy - ns.y * 0.5f), Col(sk.tweenTextActive, alpha), num, alpha);
			x += ns.x + 22.0f * kh;
			// the XP bar with diamond caps
			const float barW = std::min(400.0f * kh, bw * 0.3f), barH = std::max(3.0f, 7.0f * kh);
			const ImVec2 b0(x + 8 * kh, cy - barH * 0.5f), b1(x + 8 * kh + barW, cy + barH * 0.5f);
			const float  frac = std::clamp(header_.xp / std::max(1.0f, header_.threshold), 0.0f, 1.0f);
			a_dl->AddRectFilled(b0, b1, Col(sk.tweenXpBg, alpha));
			if (frac > 0.0f) a_dl->AddRectFilledMultiColor(b0, ImVec2(b0.x + (b1.x - b0.x) * frac, b1.y), Col(sk.tweenXpFill, alpha), Col(sk.tweenXpFillEnd, alpha), Col(sk.tweenXpFillEnd, alpha), Col(sk.tweenXpFill, alpha));
			a_dl->AddRect(ImVec2(b0.x - 1, b0.y - 1), ImVec2(b1.x + 1, b1.y + 1), Col(sk.tweenHeaderEdge, alpha * 0.7f));
			for (const float dx : { b0.x - 6 * kh, b1.x + 6 * kh }) {
				const float r = 5.0f * kh;
				a_dl->AddQuadFilled(ImVec2(dx, cy - r), ImVec2(dx + r, cy), ImVec2(dx, cy + r), ImVec2(dx - r, cy), Col(sk.tweenHeaderEdge, alpha));
			}
			x = b1.x + 24.0f * kh;
			if (header_.levelUp) {
				const float pulse = 0.65f + 0.35f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f);
				const std::string lu = up(Tr("Level up!", "Новый уровень!"));
				const ImVec2 us = Measure(font, smallPx, lu);
				Text(a_dl, font, smallPx, ImVec2(x, cy - us.y * 0.5f), Col(sk.tweenPlateEdgeActive, alpha * pulse), lu, alpha);
				x += us.x + 24.0f * kh;
			}
			const ImVec2 ds = Measure(font, datePx, header_.date);
			const float  dateX = x1 - 44.0f * kh - ds.x;
			Text(a_dl, font, datePx, ImVec2(dateX, cy - ds.y * 0.5f), Col(sk.tweenText, alpha), header_.date, alpha);
			if (sk.tweenShowGold) {
				const std::string g = std::format("{}  {}     {}  {:.0f}/{:.0f}", Tr("Gold", "Золото"), header_.gold, Tr("Weight", "Вес"), header_.weight, header_.weightMax);
				const ImVec2      gs = Measure(font, smallPx, g);
				const float       gx = std::max(x, (x + dateX - gs.x) * 0.5f);
				if (gx + gs.x < dateX - 10 * kh) Text(a_dl, font, smallPx, ImVec2(gx, cy - gs.y * 0.5f), Col(sk.tweenText, alpha * 0.85f), g, alpha);
			}
		}

		const float plateW = sk.tweenPlateWidth * k, plateH = sk.tweenPlateHeight * k;
		const float platePx = 23.0f * k * fs, optPx = 19.0f * k * fs, optSelPx = 24.0f * k * fs;
		const float lineH = 31.0f * k * fs;
		const float spread = std::clamp(a_layout.spread, 0.5f, 1.8f);

		struct Hit
		{
			ImVec2 p0, p1;
			int    cat, idx;
		};
		std::vector<Hit> hits;
		std::array<std::string, 4> names;
		for (int i = 0; i < 4; ++i) names[static_cast<std::size_t>(i)] = up(CategoryName(a_layout, i));

		// one option row; a_align: 0 centred on a_x, 1 right edge at a_x, 2 left edge at a_x
		auto option = [&](int a_cat, int a_idx, float a_x, float a_y, int a_align) {
			const Entry& e = *lists[static_cast<std::size_t>(a_cat)][static_cast<std::size_t>(a_idx)];
			const bool   catOn = cat_ == a_cat;
			const bool   chosen = catOn && sel_[a_cat] == a_idx;
			if (!sk.tweenShowOptions && !chosen) return;
			const float  px = chosen ? optSelPx : optPx;
			const std::string s = up(e.label);
			const ImVec2 ts = Measure(font, px, s);
			const float  tx = a_align == 0 ? a_x - ts.x * 0.5f : a_align == 1 ? a_x - ts.x : a_x;
			const ImVec2 p0(tx - 16 * k, a_y - lineH * 0.5f), p1(tx + ts.x + 16 * k, a_y + lineH * 0.5f);
			if (chosen) {
				if (a_align == 0) Band(a_dl, ImVec2(a_x - plateW * 0.6f, p0.y + 2 * k), ImVec2(a_x + plateW * 0.6f, p1.y - 2 * k), Col(sk.tweenSelectBg, alpha));
				else Band(a_dl, ImVec2(p0.x - 40 * k, p0.y + 2 * k), ImVec2(p1.x + 40 * k, p1.y - 2 * k), Col(sk.tweenSelectBg, alpha));
			}
			const float a = alpha * (catOn ? 1.0f : 0.45f);
			Text(a_dl, font, px, ImVec2(tx, a_y - ts.y * 0.5f), Col(chosen ? sk.tweenOptionActive : sk.tweenOption, a), s, a);
			hits.push_back({ p0, p1, a_cat, a_idx });
		};

		if (a_layout.style == 1) {
			// ---- a column: each side's plate, its entries under it
			float total = 0.0f;
			for (int i = 0; i < 4; ++i) {
				if (!lists[static_cast<std::size_t>(i)].empty()) total += plateH + 10 * k + lineH * static_cast<float>(lists[static_cast<std::size_t>(i)].size()) + 18 * k;
			}
			float y = c.y - total * 0.5f;
			for (int i = 0; i < 4; ++i) {
				const auto& l = lists[static_cast<std::size_t>(i)];
				if (l.empty()) continue;
				const ImVec2 pc(c.x, y + plateH * 0.5f);
				Plate(a_dl, sk, pc, plateW, plateH, k, cat_ == i, alpha, font, platePx, names[static_cast<std::size_t>(i)]);
				hits.push_back({ ImVec2(pc.x - plateW * 0.5f, pc.y - plateH * 0.5f), ImVec2(pc.x + plateW * 0.5f, pc.y + plateH * 0.5f), i, -1 });
				y += plateH + 10 * k;
				for (int j = 0; j < static_cast<int>(l.size()); ++j) {
					option(i, j, c.x, y + lineH * 0.5f, 0);
					y += lineH;
				}
				y += 18 * k;
			}
		} else {
			// ---- the cross: four plates round the centre, their entries outward
			const float rx = (plateW * 0.5f + 78.0f * k) * spread;
			const float ry = (plateH * 0.5f + 70.0f * k) * spread;
			const ImVec2 centres[4] = { ImVec2(c.x, c.y - ry), ImVec2(c.x - rx, c.y), ImVec2(c.x + rx, c.y), ImVec2(c.x, c.y + ry) };
			if (sk.tweenShowEmblem) {
				const ImVec2 dirs[4] = { ImVec2(0, -1), ImVec2(-1, 0), ImVec2(1, 0), ImVec2(0, 1) };
				for (int i = 0; i < 4; ++i) {
					if (lists[static_cast<std::size_t>(i)].empty()) continue;
					Chevron(a_dl, c, dirs[i], k, Col(cat_ == i ? sk.tweenEmblemActive : sk.tweenEmblem, alpha));
				}
				const float r = 6.0f * k;
				a_dl->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y), Col(cat_ >= 0 ? sk.tweenEmblemActive : sk.tweenEmblem, alpha));
				a_dl->AddCircle(c, 12.0f * k, Col(sk.tweenEmblem, alpha * 0.6f), 24, std::max(1.0f, 1.0f * k));
			}
			for (int i = 0; i < 4; ++i) {
				const auto& l = lists[static_cast<std::size_t>(i)];
				if (l.empty()) continue;
				const ImVec2 pc = centres[i];
				Plate(a_dl, sk, pc, plateW, plateH, k, cat_ == i, alpha, font, platePx, names[static_cast<std::size_t>(i)]);
				hits.push_back({ ImVec2(pc.x - plateW * 0.5f, pc.y - plateH * 0.5f), ImVec2(pc.x + plateW * 0.5f, pc.y + plateH * 0.5f), i, -1 });
				const int n = static_cast<int>(l.size());
				for (int j = 0; j < n; ++j) {
					switch (i) {
					case 0: option(i, j, pc.x, pc.y - plateH * 0.5f - 24 * k - lineH * static_cast<float>(j), 0); break;
					case 3: option(i, j, pc.x, pc.y + plateH * 0.5f + 24 * k + lineH * static_cast<float>(j), 0); break;
					case 1: option(i, j, pc.x - plateW * 0.5f - 50 * k, pc.y + (static_cast<float>(j) - (n - 1) * 0.5f) * lineH, 1); break;
					default: option(i, j, pc.x + plateW * 0.5f + 50 * k, pc.y + (static_cast<float>(j) - (n - 1) * 0.5f) * lineH, 2); break;
					}
				}
			}
		}

		if (TS().showHints && a_input) {
			const std::string h = Tr("WASD / arrows: choose    E / Enter / click: open    wheel: next    Tab / Esc: close",
				"WASD / стрелки: выбор    E / Enter / клик: открыть    колесо: следующий    Tab / Esc: закрыть");
			const float  px = 15.0f * kh * fs;
			const ImVec2 hs = Measure(font, px, h);
			Text(a_dl, font, px, ImVec2((disp.x - hs.x) * 0.5f, disp.y - 40.0f * kh - hs.y), Col(sk.tweenOption, alpha * 0.9f), h, alpha);
		}

		if (!a_input || alpha < 0.3f) return;

		// ---- input
		auto first = [&](int a_cat) { return !lists[static_cast<std::size_t>(a_cat)].empty(); };
		auto count = [&](int a_cat) { return static_cast<int>(lists[static_cast<std::size_t>(a_cat)].size()); };
		auto go = [&](int a_cat) {
			if (a_cat >= 0 && first(a_cat) && cat_ != a_cat) {
				cat_ = a_cat;
				RE::PlaySound("UIMenuFocus");
			}
		};
		auto step = [&](int a_d) {
			if (cat_ < 0) return;
			const int n = count(cat_);
			const int s = std::clamp(sel_[cat_] + a_d, 0, n - 1);
			if (s != sel_[cat_]) {
				sel_[cat_] = s;
				RE::PlaySound("UIMenuFocus");
			}
		};
		auto pressed = [](ImGuiKey a, ImGuiKey b) { return ImGui::IsKeyPressed(a) || ImGui::IsKeyPressed(b); };
		const bool kUp = pressed(ImGuiKey_UpArrow, ImGuiKey_W), kDown = pressed(ImGuiKey_DownArrow, ImGuiKey_S);
		const bool kLeft = pressed(ImGuiKey_LeftArrow, ImGuiKey_A), kRight = pressed(ImGuiKey_RightArrow, ImGuiKey_D);
		if (a_layout.style == 1) {
			// one list, top to bottom
			auto flat = [&](int a_d) {
				if (cat_ < 0) {
					for (int i = 0; i < 4; ++i) {
						if (first(i)) {
							go(i);
							sel_[i] = 0;
							return;
						}
					}
					return;
				}
				const int s = sel_[cat_] + a_d;
				if (s >= 0 && s < count(cat_)) {
					step(a_d);
					return;
				}
				for (int i = cat_ + a_d; i >= 0 && i < 4; i += a_d) {
					if (!first(i)) continue;
					go(i);
					sel_[i] = a_d > 0 ? 0 : count(i) - 1;
					return;
				}
			};
			if (kUp || kLeft) flat(-1);
			if (kDown || kRight) flat(1);
		} else {
			// the top list grows upward, the bottom one downward, the side ones are stacked
			if (kUp) {
				if (cat_ == 0) step(1);
				else if (cat_ == 3 && sel_[3] > 0) step(-1);
				else if ((cat_ == 1 || cat_ == 2) && sel_[cat_] > 0) step(-1);
				else go(0);
			}
			if (kDown) {
				if (cat_ == 3) step(1);
				else if (cat_ == 0 && sel_[0] > 0) step(-1);
				else if ((cat_ == 1 || cat_ == 2) && sel_[cat_] < count(cat_) - 1) step(1);
				else go(3);
			}
			if (kLeft) go(1);
			if (kRight) go(2);
		}
		// the mouse
		int hoverCat = -1, hoverIdx = -1;
		for (const auto& h : hits) {
			if (io.MousePos.x >= h.p0.x && io.MousePos.x <= h.p1.x && io.MousePos.y >= h.p0.y && io.MousePos.y <= h.p1.y) {
				hoverCat = h.cat;
				hoverIdx = h.idx;
				if (h.idx >= 0) break;  // an entry wins over its plate
			}
		}
		const bool moved = io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f;
		if (hoverCat >= 0 && moved) {
			go(hoverCat);
			if (hoverIdx >= 0 && sel_[hoverCat] != hoverIdx) {
				sel_[hoverCat] = hoverIdx;
				RE::PlaySound("UIMenuFocus");
			}
		}
		if (io.MouseWheel != 0.0f && cat_ >= 0) {
			const int d = io.MouseWheel > 0 ? -1 : 1;
			step(cat_ == 0 ? -d : d);  // the top list: the wheel up goes up
		}
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
			InventoryMenu::RequestClose();
			return;
		}
		const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hoverCat >= 0;
		const bool key = ImGui::IsKeyPressed(ImGuiKey_E, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
		                 ImGui::IsKeyPressed(ImGuiKey_Space, false);
		if (click) {
			cat_ = hoverCat;
			if (hoverIdx >= 0) sel_[hoverCat] = hoverIdx;
		}
		if ((click || key) && cat_ >= 0 && !action_) {
			const auto& l = lists[static_cast<std::size_t>(cat_)];
			if (!l.empty()) Choose(*l[static_cast<std::size_t>(std::clamp(sel_[cat_], 0, static_cast<int>(l.size()) - 1))]);
		}
	}

	// ------------------------------------------------------------------------------------ the Studio tab

	void TweenWindow::DrawStudioTab()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto  L = engine->GetTweenLayout();
		bool  changed = false, discrete = false;

		ImGui::TextColored(Theme::kMuted, "%s", Tr("The Tab menu drawn by Elerium. The vanilla one stays open, invisible, underneath: skills, map, wait and the journal open the game's own way.",
			"Меню Tab, нарисованное Elerium. Ванильное остаётся открытым и невидимым под ним: навыки, карта, ожидание и журнал открываются по-игровому."));
		{
			bool on = Core::ConfigManager::GetSingleton()->Get().replaceTweenMenu;
			if (ImGui::Checkbox(Tr("Replace the Tab menu", "Заменить меню Tab"), &on)) {
				Core::ConfigManager::GetSingleton()->Update([on](Core::PluginConfig& c) { c.replaceTweenMenu = on; });
			}
			ImGui::SameLine(0, 24);
			ImGui::Checkbox(Tr("Preview on the screen", "Предпросмотр на экране"), &previewOn_);
		}
		if (previewOn_) DrawPreview(ImGui::GetIO().DeltaTime);

		ImGui::SeparatorText(Tr("Layout (HUD preset)", "Раскладка (пресет HUD)"));
		const char* styles[] = { Tr("Cross", "Крест"), Tr("Column", "Колонка") };
		ImGui::SetNextItemWidth(200);
		if (UI::WheelCombo(Tr("Style", "Стиль"), &L.style, styles, 2)) changed = discrete = true;
		auto slider = [&](const char* a_label, float* a_v, float a_lo, float a_hi, const char* a_fmt) {
			ImGui::SetNextItemWidth(260);
			if (ImGui::SliderFloat(a_label, a_v, a_lo, a_hi, a_fmt)) changed = true;
			if (ImGui::IsItemActivated()) engine->PushUndoSnapshot();
		};
		slider(Tr("Scale", "Масштаб"), &L.scale, 0.5f, 2.0f, "%.2f");
		slider(Tr("Spread", "Разнос табличек"), &L.spread, 0.5f, 1.8f, "%.2f");
		slider(Tr("Shift X", "Сдвиг X"), &L.offsetX, -0.45f, 0.45f, "%.3f");
		slider(Tr("Shift Y", "Сдвиг Y"), &L.offsetY, -0.45f, 0.45f, "%.3f");

		ImGui::SeparatorText(Tr("Side names (empty = the default)", "Названия сторон (пусто = по умолчанию)"));
		const char* sideLabel[4] = { Tr("Top", "Верх"), Tr("Left", "Лево"), Tr("Right", "Право"), Tr("Bottom", "Низ") };
		for (int i = 0; i < 4; ++i) {
			ImGui::PushID(i);
			ImGui::SetNextItemWidth(260);
			if (ImGui::InputTextWithHint(sideLabel[i], DefaultCategoryName(i), &L.names[static_cast<std::size_t>(i)])) changed = true;
			if (ImGui::IsItemActivated()) engine->PushUndoSnapshot();
			ImGui::PopID();
		}

		ImGui::SeparatorText(Tr("Entries", "Пункты"));
		ImGui::TextColored(Theme::kMuted, "%s", Tr("Mods add entries with TweenMenu option files (Data/interface/tweenoptions/*.json).",
			"Моды добавляют пункты файлами TweenMenu (Data/interface/tweenoptions/*.json)."));
		auto entries = Entries(L);
		bool entriesChanged = false;
		const char* cats[4] = { sideLabel[0], sideLabel[1], sideLabel[2], sideLabel[3] };
		if (ImGui::BeginTable("##tweenentries", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit)) {
			ImGui::TableSetupColumn(Tr("Show", "Показ"));
			ImGui::TableSetupColumn(Tr("Entry", "Пункт"), ImGuiTableColumnFlags_WidthFixed, 240);
			ImGui::TableSetupColumn(Tr("Side", "Сторона"), ImGuiTableColumnFlags_WidthFixed, 130);
			ImGui::TableSetupColumn(Tr("Order", "Порядок"));
			ImGui::TableHeadersRow();
			for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
				auto& e = entries[static_cast<std::size_t>(i)];
				ImGui::PushID(e.id.c_str());
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				bool show = !e.hidden;
				if (ImGui::Checkbox("##show", &show)) {
					e.hidden = !show;
					entriesChanged = true;
				}
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(e.label.c_str());
				if (!e.builtIn && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", e.id.c_str());
				ImGui::TableNextColumn();
				ImGui::SetNextItemWidth(120);
				if (UI::WheelCombo("##cat", &e.category, cats, 4)) {
					e.order = 10000;  // to the end of its new side
					entriesChanged = true;
				}
				ImGui::TableNextColumn();
				const bool canUp = i > 0 && entries[static_cast<std::size_t>(i - 1)].category == e.category;
				const bool canDown = i + 1 < static_cast<int>(entries.size()) && entries[static_cast<std::size_t>(i + 1)].category == e.category;
				ImGui::BeginDisabled(!canUp);
				if (ImGui::SmallButton("\xE2\x96\xB2")) {
					std::swap(entries[static_cast<std::size_t>(i)].order, entries[static_cast<std::size_t>(i - 1)].order);
					entriesChanged = true;
				}
				ImGui::EndDisabled();
				ImGui::SameLine();
				ImGui::BeginDisabled(!canDown);
				if (ImGui::SmallButton("\xE2\x96\xBC")) {
					std::swap(entries[static_cast<std::size_t>(i)].order, entries[static_cast<std::size_t>(i + 1)].order);
					entriesChanged = true;
				}
				ImGui::EndDisabled();
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (entriesChanged) {
			// the whole arrangement goes into the preset, renumbered side by side
			std::ranges::stable_sort(entries, [](const Entry& a, const Entry& b) { return a.category != b.category ? a.category < b.category : a.order < b.order; });
			L.entries.clear();
			std::array<int, 4> next{};
			for (const auto& e : entries) L.entries.push_back({ e.id, e.category, next[static_cast<std::size_t>(e.category)]++, e.hidden });
			changed = discrete = true;
		}
		if (ImGui::Button(Tr("Default arrangement", "Расстановка по умолчанию"))) {
			L.entries.clear();
			changed = discrete = true;
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Default layout", "Раскладка по умолчанию"))) {
			L = HUD::TweenLayout{};
			changed = discrete = true;
		}
		if (changed) engine->WithPresetWrite([L](HUD::HudPreset& p) { p.tween = L; }, discrete);

		ImGui::SeparatorText(Tr("Look (a window skin)", "Вид (скин окон)"));
		MenuSkinManager::GetSingleton()->DrawTweenEditor();
	}
}
