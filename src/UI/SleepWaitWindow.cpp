#include "UI/SleepWaitWindow.h"
#include <imgui_internal.h>
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "HUD/HudLayoutEngine.h"
#include "UI/InventoryMenu.h"
#include "UI/Localization.h"
#include "UI/MenuSkin.h"
#include "UI/Theme.h"
#include "UI/TweenWindow.h"
#include "UI/WheelCombo.h"

namespace Elerium::UI
{
	namespace
	{
		constexpr float kPi = 3.14159265f;

		RE::GPtr<RE::SleepWaitMenu> Vanilla()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMenu<RE::SleepWaitMenu>() : RE::GPtr<RE::SleepWaitMenu>{};
		}

		// a GameDelegate call of the hidden vanilla movie, as its own buttons make it (args[0]: the response id)
		bool Delegate(const char* a_method, std::optional<double> a_arg)
		{
			auto menu = Vanilla();
			if (!menu || !menu->fxDelegate || !menu->uiMovie) return false;
			RE::GFxValue args[2]{ RE::GFxValue(0.0), RE::GFxValue(a_arg.value_or(0.0)) };
			menu->fxDelegate->Callback(menu->uiMovie.get(), a_method, args, a_arg ? 2u : 1u);
			return true;
		}

		float HoursPassed()
		{
			auto* cal = RE::Calendar::GetSingleton();
			return cal ? cal->GetHoursPassed() : 0.0f;
		}

		float ClockNow()
		{
			auto* cal = RE::Calendar::GetSingleton();
			return cal ? std::fmod(cal->GetHour(), 24.0f) : 10.0f;
		}

		// AM / PM or 24 hours: the layout's choice, or by the UI language
		bool Use12h(const HUD::SleepWaitLayout& a_l)
		{
			if (a_l.timeFormat == 1) return false;
			if (a_l.timeFormat == 2) return true;
			return std::string_view(Tr("en", "ru")) == "en";
		}

		// "14:00" or "2:00 PM" of the hour a_add hours from now
		std::string ClockIn(float a_add, bool a_12h)
		{
			const float h = std::fmod(ClockNow() + a_add, 24.0f);
			const int   hh = static_cast<int>(h);
			const int   mm = static_cast<int>((h - static_cast<float>(hh)) * 60.0f);
			if (a_12h) return std::format("{}:{:02} {}", hh % 12 == 0 ? 12 : hh % 12, mm, hh < 12 ? "AM" : "PM");
			return std::format("{}:{:02}", hh, mm);
		}

		// a dial's number: 0..23 (24-hour dial) or 0..11 (12-hour dial)
		std::string DialLabel(int a_h, bool a_dial12, bool a_12h)
		{
			if (a_dial12) return std::to_string(a_h == 0 ? 12 : a_h);
			if (!a_12h) return std::to_string(a_h);
			return std::format("{}{}", a_h % 12 == 0 ? 12 : a_h % 12, a_h < 12 ? "a" : "p");
		}

		// how many whole hours until the clock shows a_hour (at least 1)
		int HoursUntil(float a_hour, float a_period = 24.0f)
		{
			float d = std::fmod(a_hour - ClockNow(), a_period);
			while (d <= 0.5f) d += a_period;
			return std::clamp(static_cast<int>(std::lround(d)), 1, 24);
		}

		ImU32 Col(const ImVec4& a_c, float a_a) { return SkinCol(a_c, a_a); }

		const char* HoursWord(int a_n)
		{
			return TrN(a_n, "hour", "hours", "час", "часа", "часов");
		}

		float Wrap(float a)
		{
			while (a > kPi) a -= 2 * kPi;
			while (a < -kPi) a += 2 * kPi;
			return a;
		}

		// an arc as a thick line (a_a0 -> a_a1, any length)
		void Arc(ImDrawList* a_dl, ImVec2 a_c, float a_r, float a_a0, float a_a1, ImU32 a_col, float a_th)
		{
			if (std::abs(a_a1 - a_a0) < 0.001f) return;
			const int segs = std::max(4, static_cast<int>(std::abs(a_a1 - a_a0) / (2 * kPi) * 96.0f));
			a_dl->PathArcTo(a_c, a_r, a_a0, a_a1, segs);
			a_dl->PathStroke(a_col, ImDrawFlags_None, a_th);
		}

		// a ring sector a_a0 -> a_a1 between two radii (filled, in convex pieces)
		void Sector(ImDrawList* a_dl, ImVec2 a_c, float a_r0, float a_r1, float a_a0, float a_a1, ImU32 a_col)
		{
			const int   n = std::max(1, static_cast<int>(std::ceil(std::abs(a_a1 - a_a0) / (kPi / 12.0f))));
			const float step = (a_a1 - a_a0) / static_cast<float>(n);
			for (int i = 0; i < n; ++i) {
				const float  a = a_a0 + step * static_cast<float>(i), b = a + step;
				const ImVec2 p[4] = { ImVec2(a_c.x + std::cos(a) * a_r0, a_c.y + std::sin(a) * a_r0), ImVec2(a_c.x + std::cos(a) * a_r1, a_c.y + std::sin(a) * a_r1),
					ImVec2(a_c.x + std::cos(b) * a_r1, a_c.y + std::sin(b) * a_r1), ImVec2(a_c.x + std::cos(b) * a_r0, a_c.y + std::sin(b) * a_r0) };
				a_dl->AddConvexPolyFilled(p, 4, a_col);
			}
		}

		void Diamond(ImDrawList* a_dl, ImVec2 a_c, float a_r, ImU32 a_col)
		{
			a_dl->AddQuadFilled(ImVec2(a_c.x, a_c.y - a_r), ImVec2(a_c.x + a_r, a_c.y), ImVec2(a_c.x, a_c.y + a_r), ImVec2(a_c.x - a_r, a_c.y), a_col);
		}

		void Sun(ImDrawList* a_dl, ImVec2 a_c, float a_r, ImU32 a_col)
		{
			a_dl->AddCircleFilled(a_c, a_r * 0.55f, a_col, 16);
			for (int i = 0; i < 8; ++i) {
				const float a = static_cast<float>(i) * kPi / 4.0f;
				a_dl->AddLine(ImVec2(a_c.x + std::cos(a) * a_r * 0.75f, a_c.y + std::sin(a) * a_r * 0.75f), ImVec2(a_c.x + std::cos(a) * a_r * 1.05f, a_c.y + std::sin(a) * a_r * 1.05f), a_col, 1.3f);
			}
		}

		void Moon(ImDrawList* a_dl, ImVec2 a_c, float a_r, ImU32 a_col)
		{
			// a crescent: a ring of short arcs on the lit side
			for (int i = 0; i < 3; ++i) {
				const float r = a_r * (0.55f + 0.18f * static_cast<float>(i));
				Arc(a_dl, ImVec2(a_c.x - a_r * 0.15f * static_cast<float>(i), a_c.y), r * 0.9f, kPi * 0.5f, kPi * 1.5f, a_col, 1.4f);
			}
		}
	}

	SleepWaitWindow* SleepWaitWindow::GetSingleton()
	{
		static SleepWaitWindow s;
		return &s;
	}

	void SleepWaitWindow::SetVanillaVisible(bool a_visible)
	{
		if (auto menu = Vanilla(); menu && menu->uiMovie) menu->uiMovie->SetVisible(a_visible);
	}

	void SleepWaitWindow::OnOpen()
	{
		auto menu = Vanilla();
		sleeping_ = menu && menu->GetRuntimeData().isSleeping;
		active_ = false;
		accepting_ = false;
		dragging_ = false;
		dialDrag_ = false;
		shownFor_ = 0.0f;
		hours_ = std::clamp(hours_, 1, 24);  // the last choice, as the game remembers it
		RE::PlaySound("UIMenuOK");
	}

	void SleepWaitWindow::Accept()
	{
		if (active_ || accepting_) return;
		accepting_ = true;
		const int h = hours_;
		RE::PlaySound("UIMenuOK");
		Core::QueueMainTask([this, h]() {
			accepting_ = false;
			if (!InventoryMenu::SleepWaitOpen()) return;
			if (!Delegate("OK", static_cast<double>(h))) {
				logger::warn("[SleepWait] the vanilla menu is not there: closed.");
				InventoryMenu::RequestClose();
				return;
			}
			startHours_ = HoursPassed();
			activeFor_ = 0.0f;
			active_ = true;
			logger::info("[SleepWait] {} {} h.", sleeping_ ? "sleep" : "wait", h);
		});
	}

	void SleepWaitWindow::OnClosed()
	{
		auto* ui = RE::UI::GetSingleton();
		if (ui && ui->IsMenuOpen(RE::SleepWaitMenu::MENU_NAME)) {
			// closed by Esc / Tab (before or during the wait): the vanilla menu cancels, as its own Tab does
			SetVanillaVisible(true);
			if (!Delegate("Cancel", std::nullopt)) {
				if (auto* q = RE::UIMessageQueue::GetSingleton()) q->AddMessage(RE::SleepWaitMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
			}
			if (!active_) RE::PlaySound("UIMenuCancel");
		}
		active_ = false;
	}

	void SleepWaitWindow::Render(float a_dt)
	{
		shownFor_ += a_dt;
		if (active_) {
			// "OK" went to the vanilla menu but no time passes: the game or a mod (a survival mod, "not
			// while enemies are near") refused. Back to choosing rather than a frozen bar.
			activeFor_ += a_dt;
			if (activeFor_ > 6.0f && HoursPassed() - startHours_ < 0.01f) {
				logger::info("[SleepWait] no time passed after OK: the game refused; back to choosing.");
				active_ = false;
			}
		}
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
		ImGui::SetNextWindowSize(disp, ImGuiCond_Always);
		constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
		                                    ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav;
		if (ImGui::Begin("##EleriumSleepWait", nullptr, kFlags)) {
			Draw(ImGui::GetWindowDrawList(), HUD::HudLayoutEngine::GetSingleton()->GetSleepWaitLayout(), true);
		}
		ImGui::End();
	}

	void SleepWaitWindow::DrawPreview(float a_dt)
	{
		previewT_ += a_dt;
		// the hours go round, the panel as the player sees it
		const int  keepH = hours_;
		const bool keepA = active_, keepS = sleeping_;
		const float keepShown = shownFor_;
		hours_ = 1 + static_cast<int>(previewT_ * 2.5f) % 24;
		active_ = false;
		sleeping_ = static_cast<int>(previewT_ / 9.6f) % 2 == 1;
		shownFor_ = 10.0f;
		previewing_ = true;
		Draw(ImGui::GetBackgroundDrawList(), HUD::HudLayoutEngine::GetSingleton()->GetSleepWaitLayout(), false);
		previewing_ = false;
		hours_ = keepH;
		active_ = keepA;
		sleeping_ = keepS;
		shownFor_ = keepShown;
	}

	void SleepWaitWindow::Draw(ImDrawList* a_dl, const HUD::SleepWaitLayout& a_l, bool a_input)
	{
		const auto&  sk = TS();
		const auto&  io = ImGui::GetIO();
		const ImVec2 disp = io.DisplaySize;
		const float  k = disp.y / 1080.0f * std::clamp(a_l.scale, 0.5f, 2.0f);
		const float  fs = std::clamp(sk.tweenFont, 0.6f, 1.8f);
		const float  alpha = sk.tweenOpenTime > 0.001f ? std::clamp(shownFor_ / sk.tweenOpenTime, 0.0f, 1.0f) : 1.0f;
		const int    style = std::clamp(a_l.style, 0, 3);
		const bool   dial = style == 1 || style == 2;
		const ImVec2 c(std::floor(disp.x * (0.5f + a_l.offsetX)), std::floor(disp.y * (0.5f + a_l.offsetY)));
		ImFont*      font = ImGui::GetFont();
		auto*        dl = a_dl;
		auto         text = [&](float a_px, float a_x, float a_y, const ImVec4& a_c, float a_a, const std::string& a_s, int a_align) {
            const ImVec2 ts = font->CalcTextSizeA(a_px, FLT_MAX, 0.0f, a_s.c_str());
            const float  x = a_align == 0 ? a_x - ts.x * 0.5f : a_align == 1 ? a_x - ts.x : a_x;
            TweenWindow::PaintText(dl, a_px, ImVec2(x, a_y - ts.y * 0.5f), Col(a_c, a_a), a_s, a_a);
            return ts;
		};
		auto edgeBand = [&](float x0, float x1, float y0, float y1) {
			TweenWindow::DrawBand(dl, ImVec2(x0, y0), ImVec2(x1, y1), Col(sk.tweenHeaderBg, alpha));
			TweenWindow::DrawBand(dl, ImVec2(x0, y0), ImVec2(x1, y0 + std::max(1.0f, 1.2f * k)), Col(sk.tweenHeaderEdge, alpha));
			TweenWindow::DrawBand(dl, ImVec2(x0, y1 - std::max(1.0f, 1.2f * k)), ImVec2(x1, y1), Col(sk.tweenHeaderEdge, alpha));
		};
		auto box = [&](float x0, float x1, float y0, float y1) {
			const float r = std::clamp(MS().panelRounding, 0.0f, 16.0f) * k;
			dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), Col(sk.tweenHeaderBg, alpha), r);
			dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), Col(sk.tweenHeaderEdge, alpha), r, 0, std::max(1.0f, 1.3f * k));
			dl->AddRect(ImVec2(x0 + 4 * k, y0 + 4 * k), ImVec2(x1 - 4 * k, y1 - 4 * k), Col(sk.tweenHeaderEdge, alpha * 0.3f), r, 0, 1.0f);
		};
		const std::string question = TweenWindow::Styled(active_ ? (sleeping_ ? Tr("Sleeping...", "Сон...") : Tr("Waiting...", "Ожидание..."))
		                                                         : (sleeping_ ? Tr("Rest how long?", "Сколько отдыхать?") : Tr("Wait how long?", "Сколько ждать?")));
		char date[0x200]{};
		if (auto* cal = RE::Calendar::GetSingleton()) cal->GetTimeDateString(date, sizeof(date), true);
		const float remaining = active_ ? std::max(0.0f, startHours_ + static_cast<float>(hours_) - HoursPassed()) : static_cast<float>(hours_);
		const bool        h12 = Use12h(a_l);
		const std::string endText = std::format("{}  {}", Tr("till", "до"), ClockIn(remaining, h12));

		// the world dims less while the game sleeps / waits (the time of day shows)
		dl->AddRectFilled(ImVec2(0, 0), disp, Col(sk.tweenDim, alpha * (active_ ? 0.5f : 1.0f)));

		// ---- the hours control of each style; what the input below needs
		ImVec2 s0{}, s1{};       // the slider (band, compact)
		float  sw = 0.0f;
		float  dialR = 0.0f;     // the dial
		float  hpt = style == 2 ? 12.0f : 24.0f;  // hours per turn
		float  topHour = style == 2 ? 0.0f : 12.0f;  // a 24-hour dial has noon on top (the sun high)
		auto   angleOf = [&](float a_clock) { return (a_clock - topHour) / hpt * 2.0f * kPi - kPi * 0.5f; };
		float  belowY = 0.0f;    // where the quick choices and the buttons go

		auto slider = [&](float a_cx, float a_y, float a_w) {
			const float sh = std::max(4.0f, 8.0f * k);
			s0 = ImVec2(a_cx - a_w * 0.5f, a_y);
			s1 = ImVec2(a_cx + a_w * 0.5f, a_y + sh);
			sw = a_w;
			const float frac = active_ ? std::clamp(1.0f - remaining / std::max(1.0f, static_cast<float>(hours_)), 0.0f, 1.0f) : static_cast<float>(hours_ - 1) / 23.0f;
			dl->AddRectFilled(s0, s1, Col(sk.tweenXpBg, alpha));
			if (frac > 0.0f) dl->AddRectFilledMultiColor(s0, ImVec2(s0.x + a_w * frac, s1.y), Col(sk.tweenXpFill, alpha), Col(sk.tweenXpFillEnd, alpha), Col(sk.tweenXpFillEnd, alpha), Col(sk.tweenXpFill, alpha));
			dl->AddRect(ImVec2(s0.x - 1, s0.y - 1), ImVec2(s1.x + 1, s1.y + 1), Col(sk.tweenHeaderEdge, alpha * 0.7f));
			if (!active_) {
				for (int h = 6; h < 24; h += 6) {
					const float x = s0.x + a_w * static_cast<float>(h - 1) / 23.0f;
					dl->AddLine(ImVec2(x, s1.y + 2 * k), ImVec2(x, s1.y + 7 * k), Col(sk.tweenHeaderEdge, alpha * 0.6f), 1.0f);
				}
			}
			const float my = (s0.y + s1.y) * 0.5f;
			for (const float dx : { s0.x - 8 * k, s1.x + 8 * k }) Diamond(dl, ImVec2(dx, my), 5.0f * k, Col(sk.tweenHeaderEdge, alpha));
			if (!active_) {
				const float hx = s0.x + a_w * frac, r = 10.0f * k;
				Diamond(dl, ImVec2(hx, my), r, Col(sk.tweenPlateEdgeActive, alpha));
				dl->AddQuad(ImVec2(hx, my - r - 3 * k), ImVec2(hx + r + 3 * k, my), ImVec2(hx, my + r + 3 * k), ImVec2(hx - r - 3 * k, my), Col(sk.tweenPlateEdgeActive, alpha * 0.4f), 1.0f);
			}
		};
		auto bigHours = [&](float a_x, float a_y, float a_px) {
			const std::string n = active_ ? std::format("{:.0f}", std::ceil(remaining)) : std::to_string(hours_);
			const int         shown = active_ ? static_cast<int>(std::ceil(remaining)) : hours_;
			const ImVec2      ns = font->CalcTextSizeA(a_px, FLT_MAX, 0.0f, n.c_str());
			const std::string w = HoursWord(shown);
			const ImVec2      ws = font->CalcTextSizeA(a_px * 0.4f, FLT_MAX, 0.0f, w.c_str());
			const float       tot = ns.x + 8 * k + ws.x;
			text(a_px, a_x - tot * 0.5f, a_y, sk.tweenOptionActive, alpha, n, 2);
			text(a_px * 0.4f, a_x - tot * 0.5f + ns.x + 8 * k, a_y + ns.y * 0.14f, sk.tweenText, alpha, w, 2);
		};

		if (style == 0) {
			// ---- a band across the screen
			const float bw = std::min(disp.x * 0.86f, 1100.0f * k);
			float       y = c.y - (active_ ? 75.0f : 150.0f) * k;
			const float y0 = y, y1 = y0 + (active_ ? 150.0f : 300.0f) * k - (a_l.showQuick || active_ ? 0.0f : 44.0f * k);
			edgeBand(std::floor(c.x - bw * 0.5f), std::floor(c.x + bw * 0.5f), y0, y1);
			y += 26.0f * k;
			if (a_l.showDate) text(17.0f * k * fs, c.x, y, sk.tweenText, alpha, date, 0);
			y += 36.0f * k;
			text(24.0f * k * fs, c.x, y, sk.tweenTextActive, alpha, question, 0);
			if (active_) {
				slider(c.x, y0 + 100.0f * k, bw * 0.5f);
				text(15.0f * k * fs, c.x, y0 + 126.0f * k, sk.tweenText, alpha, std::format("{} {:.0f} {}", Tr("Left:", "Осталось:"), std::ceil(remaining), HoursWord(static_cast<int>(std::ceil(remaining)))), 0);
			} else {
				y += 50.0f * k;
				bigHours(c.x, y, 46.0f * k * fs);
				if (a_l.showEnd) text(17.0f * k * fs, c.x + 150.0f * k, y, sk.tweenText, alpha * 0.85f, endText, 2);
				slider(c.x, y0 + 160.0f * k, std::min(bw * 0.62f, 640.0f * k));
			}
			belowY = y0 + 204.0f * k;
			if (!a_l.showQuick) belowY -= 44.0f * k;
			belowY = std::max(belowY, y1 - 96.0f * k);
		} else if (style == 3) {
			// ---- a compact box
			const float bw = 460.0f * k, bh = (active_ ? 150.0f : (a_l.showQuick ? 250.0f : 206.0f)) * k;
			const float x0 = std::floor(c.x - bw * 0.5f), y0 = std::floor(c.y - bh * 0.5f);
			box(x0, x0 + bw, y0, y0 + bh);
			float y = y0 + 24.0f * k;
			if (a_l.showDate) text(14.0f * k * fs, c.x, y, sk.tweenText, alpha, date, 0);
			y += 28.0f * k;
			text(20.0f * k * fs, c.x, y, sk.tweenTextActive, alpha, question, 0);
			y += 42.0f * k;
			bigHours(c.x, y, 38.0f * k * fs);
			if (a_l.showEnd && !active_) text(14.0f * k * fs, c.x, y + 30.0f * k, sk.tweenText, alpha * 0.85f, endText, 0);
			slider(c.x, y0 + (active_ ? 118.0f : 160.0f) * k, bw - 90.0f * k);
			belowY = y0 + 204.0f * k;
		} else {
			// ---- a dial: 24 hours (noon on top) or 12 hours
			dialR = 190.0f * k;
			const ImVec2 dc(c.x, c.y - 20.0f * k);
			float        y = dc.y - dialR - 70.0f * k;
			if (a_l.showDate) text(17.0f * k * fs, c.x, y, sk.tweenText, alpha, date, 0);
			text(24.0f * k * fs, c.x, y + 34.0f * k, sk.tweenTextActive, alpha, question, 0);
			// the face
			for (int i = 3; i >= 1; --i) dl->AddCircle(dc, dialR + static_cast<float>(i) * 3.0f * k, Col(sk.tweenPlateEdge, alpha * 0.06f * static_cast<float>(4 - i)), 96, 3.0f * k);
			{
				const int v0 = dl->VtxBuffer.Size;
				dl->AddCircleFilled(dc, dialR, Col(sk.tweenPlateTop, alpha), 96);
				ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, ImVec2(dc.x, dc.y - dialR), ImVec2(dc.x, dc.y + dialR), Col(sk.tweenPlateTop, 1.0f), Col(sk.tweenPlateBottom, 1.0f));
			}
			if (a_l.dayNight && style == 1) {
				// the day (6..18) lighter, a soft dusk and dawn
				Sector(dl, dc, dialR * 0.56f, dialR * 0.97f, angleOf(6.0f), angleOf(18.0f), Col(sk.tweenSelectBg, alpha * 0.9f));
				Sector(dl, dc, dialR * 0.56f, dialR * 0.97f, angleOf(18.0f), angleOf(30.0f), Col(sk.tweenXpBg, alpha * 0.55f));
				Sun(dl, ImVec2(dc.x, dc.y - dialR * 0.42f), 11.0f * k, Col(sk.tweenPlateEdgeActive, alpha * 0.9f));
				Moon(dl, ImVec2(dc.x, dc.y + dialR * 0.42f), 11.0f * k, Col(sk.tweenText, alpha * 0.8f));
			}
			dl->AddCircle(dc, dialR, Col(sk.tweenPlateEdge, alpha), 96, std::max(1.0f, 1.8f * k));
			dl->AddCircle(dc, dialR - 5.0f * k, Col(sk.tweenPlateEdge, alpha * 0.35f), 96, 1.0f);
			dl->AddCircle(dc, dialR * 0.56f, Col(sk.tweenPlateEdge, alpha * 0.25f), 64, 1.0f);
			// the ticks and the numbers
			const int n = static_cast<int>(hpt);
			for (int h = 0; h < n; ++h) {
				const float a = angleOf(static_cast<float>(h));
				const bool  major = h % 3 == 0;
				const float r0 = dialR - (major ? 18.0f : 10.0f) * k, r1 = dialR - 5.0f * k;
				dl->AddLine(ImVec2(dc.x + std::cos(a) * r0, dc.y + std::sin(a) * r0), ImVec2(dc.x + std::cos(a) * r1, dc.y + std::sin(a) * r1),
					Col(major ? sk.tweenPlateEdgeActive : sk.tweenPlateEdge, alpha * (major ? 0.9f : 0.6f)), std::max(1.0f, (major ? 2.0f : 1.0f) * k));
				if (major || a_l.allNumbers) {
					const float rn = dialR - 34.0f * k;
					text((major ? 17.0f : 12.5f) * k * fs * (h12 && style == 1 ? 0.9f : 1.0f), dc.x + std::cos(a) * rn, dc.y + std::sin(a) * rn, major ? sk.tweenText : sk.tweenOption, alpha,
						DialLabel(h, style == 2, h12), 0);
				}
			}
			// the span: from now, as many hours as chosen (or as are left); a 12-hour dial's second turn inside
			const float now = ClockNow();
			const float span = active_ ? remaining : static_cast<float>(hours_);
			const float a0 = angleOf(now);
			const float turn1 = std::min(span, hpt), turn2 = std::max(0.0f, span - hpt);
			const float th = 9.0f * k;
			Arc(dl, dc, dialR * 0.80f, a0, a0 + turn1 / hpt * 2 * kPi, Col(sk.tweenXpFillEnd, alpha * 0.85f), th);
			Arc(dl, dc, dialR * 0.80f, a0, a0 + turn1 / hpt * 2 * kPi, Col(sk.tweenXpFill, alpha), th * 0.35f);
			if (turn2 > 0.0f) {
				Arc(dl, dc, dialR * 0.68f, a0, a0 + turn2 / hpt * 2 * kPi, Col(sk.tweenXpFillEnd, alpha * 0.85f), th);
				Arc(dl, dc, dialR * 0.68f, a0, a0 + turn2 / hpt * 2 * kPi, Col(sk.tweenXpFill, alpha), th * 0.35f);
			}
			// the hands: now (thin), the end (a knob to drag)
			dl->AddLine(dc, ImVec2(dc.x + std::cos(a0) * dialR * 0.9f, dc.y + std::sin(a0) * dialR * 0.9f), Col(sk.tweenText, alpha * 0.9f), std::max(1.0f, 1.6f * k));
			const float  ae = a0 + span / hpt * 2 * kPi;
			const float  re = turn2 > 0.0f ? dialR * 0.68f : dialR * 0.80f;
			const ImVec2 knob(dc.x + std::cos(ae) * re, dc.y + std::sin(ae) * re);
			dl->AddLine(dc, knob, Col(sk.tweenPlateEdgeActive, alpha * 0.55f), std::max(1.0f, 1.2f * k));
			Diamond(dl, knob, (dialDrag_ ? 13.0f : 11.0f) * k, Col(sk.tweenPlateEdgeActive, alpha));
			dl->AddCircleFilled(dc, 40.0f * k, Col(sk.tweenHeaderBg, alpha * 0.92f), 48);
			dl->AddCircle(dc, 40.0f * k, Col(sk.tweenPlateEdge, alpha * 0.7f), 48, 1.0f);
			bigHours(dc.x, dc.y - 2.0f * k, 34.0f * k * fs);
			if (style == 2) {
				// a 12-hour dial: which half of the day it is now
				text(12.0f * k * fs, dc.x, dc.y + 26.0f * k, sk.tweenText, alpha * 0.8f,
					h12 ? (now < 12.0f ? "AM" : "PM") : (now < 12.0f ? Tr("morning", "до полудня") : Tr("afternoon", "после полудня")), 0);
			}
			if (a_l.showEnd) text(15.0f * k * fs, dc.x, dc.y + dialR + 22.0f * k, sk.tweenText, alpha * 0.9f, endText, 0);
			belowY = dc.y + dialR + (a_l.showEnd ? 64.0f : 40.0f) * k;
		}

		int  hoverQuick = -1;
		bool hovOk = false, hovNo = false;
		std::array<int, 6> quickHours{ 1, 4, 8, 24, HoursUntil(6.0f), HoursUntil(18.0f) };
		if (!active_) {
			// quick choices
			if (a_l.showQuick) {
				const std::array<std::string, 6> labels{ "1", "4", "8", "24", TweenWindow::Styled(Tr("Till morning", "До утра")), TweenWindow::Styled(Tr("Till evening", "До вечера")) };
				const float qPx = 16.0f * k * fs, qh = 28.0f * k;
				std::array<float, 6> qw{};
				float total = 0.0f;
				for (std::size_t i = 0; i < labels.size(); ++i) {
					qw[i] = font->CalcTextSizeA(qPx, FLT_MAX, 0.0f, labels[i].c_str()).x + 26.0f * k;
					total += qw[i] + (i ? 10.0f * k : 0.0f);
				}
				float qx = c.x - total * 0.5f;
				for (std::size_t i = 0; i < labels.size(); ++i) {
					const ImVec2 p0(qx, belowY - qh * 0.5f), p1(qx + qw[i], belowY + qh * 0.5f);
					const bool   hov = a_input && ImGui::IsMouseHoveringRect(p0, p1);
					const bool   on = hours_ == quickHours[i];
					if (hov) hoverQuick = static_cast<int>(i);
					dl->AddRectFilled(p0, p1, Col(on || hov ? sk.tweenSelectBg : sk.tweenPlateBottom, alpha * (on || hov ? 1.0f : 0.6f)));
					dl->AddRect(p0, p1, Col(on ? sk.tweenPlateEdgeActive : sk.tweenPlateEdge, alpha * (on || hov ? 1.0f : 0.6f)));
					text(qPx, (p0.x + p1.x) * 0.5f, belowY, on ? sk.tweenOptionActive : sk.tweenText, alpha, labels[i], 0);
					qx += qw[i] + 10.0f * k;
				}
				belowY += 56.0f * k;
			} else {
				belowY += 14.0f * k;
			}
			// the two plates
			const float  pw = (style == 3 ? 190.0f : 230.0f) * k, ph = 46.0f * k, py = belowY + ph * 0.5f;
			const ImVec2 okC(c.x - pw * 0.5f - 30.0f * k, py), noC(c.x + pw * 0.5f + 30.0f * k, py);
			auto         over = [&](ImVec2 a_c) { return a_input && std::abs(io.MousePos.x - a_c.x) <= pw * 0.5f && std::abs(io.MousePos.y - a_c.y) <= ph * 0.5f; };
			hovOk = over(okC);
			hovNo = over(noC);
			const float plPx = 21.0f * k * fs;
			TweenWindow::DrawPlate(dl, okC, pw, ph, k, hovOk || !hovNo, alpha, plPx, TweenWindow::Styled(sleeping_ ? Tr("Rest", "Отдохнуть") : Tr("Wait", "Подождать")));
			TweenWindow::DrawPlate(dl, noC, pw, ph, k, hovNo, alpha, plPx, TweenWindow::Styled(Tr("Cancel", "Отмена")));
			belowY = py + ph * 0.5f + 30.0f * k;
		}
		if (sk.showHints && (a_input || previewing_)) {
			const float px = 15.0f * disp.y / 1080.0f * fs;
			const char* h = active_ ? Tr("Tab / Esc: stop", "Tab / Esc: прервать")
			                : dial ? Tr("Drag the knob round, wheel, A / D: hours    E / Enter: go    Tab / Esc: cancel",
			                             "Тяните ручку по кругу, колесо, A / D: часы    E / Enter: начать    Tab / Esc: отмена")
			                       : Tr("A / D, wheel: hours    PgUp / PgDn: 4 hours    E / Enter: go    Tab / Esc: cancel",
			                             "A / D, колесо: часы    PgUp / PgDn: по 4 часа    E / Enter: начать    Tab / Esc: отмена");
			text(px, c.x, active_ ? c.y + 120.0f * k + (dial ? 150.0f * k : 0.0f) : belowY, sk.tweenOption, alpha * 0.9f, h, 0);
		}

		if (!a_input || active_ || alpha < 0.3f) return;

		// ---- input
		const int was = hours_;
		auto      add = [&](int a_d) { hours_ = std::clamp(hours_ + a_d, 1, 24); };
		if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_A) || ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_S)) add(-1);
		if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_D) || ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_W)) add(1);
		if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) add(4);
		if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) add(-4);
		if (io.MouseWheel != 0.0f) add(io.MouseWheel > 0.0f ? 1 : -1);
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging_ = dialDrag_ = false;
		const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
		if (dial) {
			const ImVec2 dc(c.x, c.y - 20.0f * k);
			const float  dx = io.MousePos.x - dc.x, dy = io.MousePos.y - dc.y, d = std::sqrt(dx * dx + dy * dy);
			const float  a = std::atan2(dy, dx);
			if (click && d <= dialR * 1.08f && d >= 30.0f * k) {
				// a click on the face: the hour under it (the next time the clock shows it), then drag round
				const float clock = topHour + (Wrap(a + kPi * 0.5f) / (2 * kPi)) * hpt;
				hours_ = HoursUntil(clock, hpt);
				dialDrag_ = true;
				dragAcc_ = static_cast<float>(hours_);
				prevAngle_ = a;
			} else if (dialDrag_) {
				// near the centre the angle swings wildly with a pixel of movement: it does not count there
				if (d >= 30.0f * k) dragAcc_ = std::clamp(dragAcc_ + Wrap(a - prevAngle_) / (2 * kPi) * hpt, 0.6f, 24.4f);
				prevAngle_ = a;
				hours_ = std::clamp(static_cast<int>(std::lround(dragAcc_)), 1, 24);
			}
		} else {
			const bool onTrack = io.MousePos.x >= s0.x - 14 * k && io.MousePos.x <= s1.x + 14 * k && io.MousePos.y >= s0.y - 16 * k && io.MousePos.y <= s1.y + 16 * k;
			if (click && onTrack) dragging_ = true;
			if (dragging_ && sw > 0.0f) hours_ = std::clamp(1 + static_cast<int>(std::lround(std::clamp((io.MousePos.x - s0.x) / sw, 0.0f, 1.0f) * 23.0f)), 1, 24);
		}
		if (click && hoverQuick >= 0) hours_ = quickHours[static_cast<std::size_t>(hoverQuick)];
		if (hours_ != was) RE::PlaySound("UIMenuPrevNext");

		if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || (click && hovNo)) {
			InventoryMenu::RequestClose();
		} else if ((click && hovOk) || ImGui::IsKeyPressed(ImGuiKey_E, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
		           ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
			Accept();
		}
	}

	// ------------------------------------------------------------------------------------ the Studio tab

	void SleepWaitWindow::DrawStudioTab()
	{
		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		auto  L = engine->GetSleepWaitLayout();
		bool  changed = false, discrete = false;

		ImGui::TextColored(Theme::kMuted, "%s", Tr("The sleep / wait panel drawn by Elerium. The vanilla menu stays open, invisible, underneath: the game sleeps and waits its own way.",
			"Панель сна / ожидания от Elerium. Ванильное меню остаётся открытым и невидимым под ней: спит и ждёт сама игра."));
		{
			bool on = Core::ConfigManager::GetSingleton()->Get().replaceSleepWaitMenu;
			if (ImGui::Checkbox(Tr("Replace the sleep / wait menu", "Заменить меню сна / ожидания"), &on)) {
				Core::ConfigManager::GetSingleton()->Update([on](Core::PluginConfig& c) { c.replaceSleepWaitMenu = on; });
			}
			ImGui::SameLine(0, 24);
			ImGui::Checkbox(Tr("Preview on the screen", "Предпросмотр на экране"), &previewOn_);
		}
		if (previewOn_) DrawPreview(ImGui::GetIO().DeltaTime);

		ImGui::SeparatorText(Tr("Layout (HUD preset)", "Раскладка (пресет HUD)"));
		const char* styles[] = { Tr("Band", "Полоса"), Tr("Dial, 24 hours", "Циферблат 24 ч"), Tr("Dial, 12 hours", "Циферблат 12 ч"), Tr("Compact box", "Компактное окно") };
		ImGui::SetNextItemWidth(220);
		if (UI::WheelCombo(Tr("Style", "Стиль"), &L.style, styles, 4)) changed = discrete = true;
		auto slider = [&](const char* a_label, float* a_v, float a_lo, float a_hi, const char* a_fmt) {
			ImGui::SetNextItemWidth(260);
			if (ImGui::SliderFloat(a_label, a_v, a_lo, a_hi, a_fmt)) changed = true;
			if (ImGui::IsItemActivated()) engine->PushUndoSnapshot();
		};
		slider(Tr("Scale", "Масштаб"), &L.scale, 0.5f, 2.0f, "%.2f");
		slider(Tr("Shift X", "Сдвиг X"), &L.offsetX, -0.45f, 0.45f, "%.3f");
		slider(Tr("Shift Y", "Сдвиг Y"), &L.offsetY, -0.45f, 0.45f, "%.3f");
		auto check = [&](const char* a_label, bool* a_v) {
			if (ImGui::Checkbox(a_label, a_v)) changed = discrete = true;
		};
		check(Tr("Date and time on top", "Дата и время сверху"), &L.showDate);
		check(Tr("The hour it ends", "Во сколько закончится"), &L.showEnd);
		check(Tr("Quick choices (1, 4, 8, 24, till morning, till evening)", "Быстрый выбор (1, 4, 8, 24, до утра, до вечера)"), &L.showQuick);
		ImGui::BeginDisabled(L.style != 1 && L.style != 2);
		check(Tr("Dial: day and night on the face (24 hours)", "Циферблат: день и ночь на нём (24 ч)"), &L.dayNight);
		check(Tr("Dial: every hour numbered", "Циферблат: цифры у каждого часа"), &L.allNumbers);
		ImGui::EndDisabled();
		{
			const char* fmts[] = { Tr("Time: by the UI language", "Время: по языку интерфейса"), Tr("Time: 24 hours (14:00)", "Время: 24 часа (14:00)"),
				Tr("Time: 12 hours, AM / PM (2:00 PM)", "Время: 12 часов, AM / PM (2:00 PM)") };
			ImGui::SetNextItemWidth(300);
			if (UI::WheelCombo("##swtimefmt", &L.timeFormat, fmts, 3)) changed = discrete = true;
		}
		if (ImGui::Button(Tr("Default layout", "Раскладка по умолчанию"))) {
			L = HUD::SleepWaitLayout{};
			changed = discrete = true;
		}
		if (changed) engine->WithPresetWrite([L](HUD::HudPreset& p) { p.sleepWait = L; }, discrete);

		ImGui::SeparatorText(Tr("Look (shared with the Tab menu)", "Вид (общий с меню Tab)"));
		MenuSkinManager::GetSingleton()->DrawTweenEditor();
	}
}
