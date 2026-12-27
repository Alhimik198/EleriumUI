#include "HUD/HudScale.h"
#include "Core/Config.h"
#include "HUD/HudLayoutEngine.h"
#include <imgui_internal.h>

namespace Elerium::HUD
{
	namespace
	{
		constexpr float kFar = 1.0e6f;
		constexpr float kGap = 4.0f;    // kept between two widgets of different parts, when it was there
		constexpr float kLink = 16.0f;  // closer than this, widgets of one anchor belong together

		struct Box
		{
			ImVec4 r{};  // x0, y0, x1, y1 as at 100 %, with the words beside it
			ImVec4 own{};  // without them
			int    group{ 0 }, zone{ 0 };
			const HudWidgetConfig* w{ nullptr };
		};

		float Gap(const ImVec4& a, const ImVec4& b)
		{
			return std::max(std::max(a.x - b.z, b.x - a.z), std::max(a.y - b.w, b.y - a.w));
		}

		// which third of its free way across the screen it stands in: 0, 1, 2
		int Third(float a_min, float a_max, float a_whole)
		{
			const float free = a_whole - (a_max - a_min);
			if (free < a_whole * 0.06f) return 1;  // as wide as the screen
			const float t = a_min / free;
			return t < 0.33f ? 0 : t > 0.67f ? 2 : 1;
		}

		ImVec2 PivotOf(int a_zone, ImVec2 a_screen) { return { a_screen.x * 0.5f * static_cast<float>(a_zone % 3), a_screen.y * 0.5f * static_cast<float>(a_zone / 3) }; }

		// what grows with its words while it is up: only its rectangle counts
		bool Grows(WidgetKind a_k) { return a_k == WidgetKind::NotificationFeed || a_k == WidgetKind::EventBanner; }
	}

	namespace
	{
		constexpr float kWide = 520.0f;
		constexpr float kNarrow = 270.0f;  // a feed is not made narrower, as at 100 %

		WidgetRect Narrowed(const HudWidgetConfig& a_w, const WidgetRect& a_box, int a_zone, float a_k)
		{
			const float w = a_box.max.x - a_box.min.x;
			if (!Grows(a_w.kind) || a_k <= 1.0f || w <= kWide) return a_box;
			const float now = w * std::clamp(kWide * a_k / w, 1.0f, a_k) / a_k;
			const float side = 0.5f * static_cast<float>(a_zone % 3);  // the edge it stands at stays
			auto        r = a_box;
			r.min.x = a_box.min.x + (w - now) * side;
			r.max.x = r.min.x + now;
			return r;
		}
	}

	WidgetRect HudScale::Local(const HudWidgetConfig& a_w, const WidgetRect& a_box) const
	{
		const auto it = on_ ? zone_.find(a_w.id) : zone_.end();
		if (it == zone_.end()) return a_box;
		const Place pl = Of(a_w.id);
		auto        r = Narrowed(a_w, a_box, it->second, pl.k);
		if (const auto c = cut_.find(a_w.id); c != cut_.end()) {
			r.min.x = std::max(r.min.x, pl.pivot.x + (c->second.x - pl.pivot.x) / pl.k);
			r.max.x = std::min(r.max.x, pl.pivot.x + (c->second.y - pl.pivot.x) / pl.k);
		}
		return r;
	}

	HudScale::Place HudScale::Of(const std::string& a_id) const
	{
		const auto it = on_ ? zone_.find(a_id) : zone_.end();
		if (it == zone_.end()) return {};
		return { now_[static_cast<std::size_t>(it->second)], PivotOf(it->second, screen_) };
	}

	void HudScale::Prepare(const PublishedPreset& a_pub, ImVec2 a_screen, float a_scale, float a_dt)
	{
		on_ = std::abs(a_scale - 1.0f) > 0.004f;
		if (!on_) {
			zone_.clear();
			cut_.clear();
			revision_ = 0;
			return;
		}
		const auto lang = Core::ConfigManager::GetSingleton()->Get().language;
		if (a_pub.preset.name != preset_ || lang != language_) {
			preset_ = a_pub.preset.name;
			language_ = lang;
			pads_.clear();
		}
		const bool other = a_pub.revision != revision_ || a_screen.x != screen_.x || a_screen.y != screen_.y || a_scale != scale_ || zone_.empty();
		if (other || again_) {
			revision_ = a_pub.revision;
			screen_ = a_screen;
			scale_ = a_scale;
			again_ = false;
			Solve(a_pub, a_screen, a_scale);
			if (other) now_ = want_;
		}
		// a number that got longer makes room without a jump
		const float t = std::min(1.0f, a_dt * 8.0f);
		for (std::size_t i = 0; i < now_.size(); ++i) {
			now_[i] += (want_[i] - now_[i]) * t;
			if (std::abs(want_[i] - now_[i]) < 0.002f) now_[i] = want_[i];
		}
	}

	void HudScale::Solve(const PublishedPreset& a_pub, ImVec2 a_screen, float a_scale)
	{
		const auto&      p = a_pub.preset;
		std::vector<Box> boxes;
		for (const auto& w : p.widgets) {
			const auto r = ComputeWidgetRect(w, a_screen, p.safeZoneMarginX, p.safeZoneMarginY);
			Box        b;
			b.w = &w;
			b.r = b.own = { r.min.x, r.min.y, r.max.x, r.max.y };
			if (!Grows(w.kind)) {
				Pad est = pads_[w.id];
				// words beside a bar, before they were ever seen
				const float fs = 17.5f * std::clamp(w.style.fontScale * w.scale, 0.55f, 2.5f);
				if (w.kind <= WidgetKind::TargetBar || w.kind == WidgetKind::BossBar || (w.kind >= WidgetKind::ActorValueBar && w.kind <= WidgetKind::XpProgressBar) || w.kind == WidgetKind::CustomGlobalBar) {
					const float words = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, std::format("{}  9999/9999", WidgetLabel(w.label)).c_str()).x + 8.0f;
					if (w.textLayout == TextLayout::Above) est.t = std::max(est.t, fs + 5.0f);
					else if (w.textLayout == TextLayout::Below) est.b = std::max(est.b, fs + 5.0f);
					else if (w.textLayout == TextLayout::Left) est.l = std::max(est.l, words);
					else if (w.textLayout == TextLayout::Right) est.r = std::max(est.r, words);
				}
				b.r.x -= est.l;
				b.r.y -= est.t;
				b.r.z += est.r;
				b.r.w += est.b;
			}
			b.group = static_cast<int>(boxes.size());
			boxes.push_back(b);
		}
		// a stack of bars goes as one, though its ends may lie in different thirds
		for (bool more = true; more;) {
			more = false;
			for (auto& a : boxes) {
				for (auto& b : boxes) {
					if (&a == &b || a.group <= b.group || !a.w->enabled || !b.w->enabled || a.w->anchor != b.w->anchor || Gap(a.r, b.r) > kLink) continue;
					a.group = b.group;
					more = true;
				}
			}
		}
		zone_.clear();
		cut_.clear();
		for (auto& a : boxes) {
			ImVec4 all = a.r;
			for (const auto& b : boxes) {
				if (b.group != a.group) continue;
				all = { std::min(all.x, b.r.x), std::min(all.y, b.r.y), std::max(all.z, b.r.z), std::max(all.w, b.r.w) };
			}
			a.zone = Third(all.x, all.z, a_screen.x) + 3 * Third(all.y, all.w, a_screen.y);
			zone_[a.w->id] = a.zone;
		}
		std::erase_if(boxes, [](const Box& b) { return !b.w->enabled; });

		if (a_scale < 1.0f) {
			want_.fill(a_scale);
			return;
		}
		want_.fill(1.0f);
		const auto at = [&](const Box& b, float k) {
			const Place pl{ k, PivotOf(b.zone, a_screen) };
			const auto  r = pl.To(Narrowed(*b.w, { { b.r.x, b.r.y }, { b.r.z, b.r.w }, {} }, b.zone, k));
			return ImVec4(r.min.x, r.min.y, r.max.x, r.max.y);
		};
		// All parts grow together, step by step: neighbours that keep their distance as they are would be stopped at
		// once if one went first. Two that meet stay at the last step that had room; the rest goes on.
		// A feed has no width of its own that matters: it gives way to what grows at its sides (a bar's words too, which
		// it may have covered), and only when hardly any is left of it do both stop.
		const auto elastic = [](const Box& b) { return Grows(b.w->kind); };
		const auto cut = [&](const Box& a, const std::array<float, 9>& ks, bool& a_ok) {
			const float k = ks[static_cast<std::size_t>(a.zone)];
			auto        r = at(a, k);
			ImVec2      ends(-kFar, kFar);
			if (!elastic(a)) return std::pair{ r, ends };
			ends = { std::min(1.0f, a.r.x), std::max(a_screen.x - 1.0f, a.r.z) };
			for (const auto& b : boxes) {
				if (b.zone == a.zone || elastic(b)) continue;
				const auto o = at(b, ks[static_cast<std::size_t>(b.zone)]);
				if (o.y >= r.w + kGap || o.w + kGap <= r.y) continue;
				if (b.own.z <= a.own.x + 1.0f) ends.x = std::max(ends.x, o.z + kGap);
				else if (b.own.x >= a.own.z - 1.0f) ends.y = std::min(ends.y, o.x - kGap);
			}
			r.x = std::max(r.x, ends.x);
			r.z = std::min(r.z, ends.y);
			a_ok = r.z - r.x >= std::min(kNarrow, a.r.z - a.r.x) * k - 0.5f;
			return std::pair{ r, ends };
		};
		std::array<bool, 9> stopped{};
		constexpr float     kStep = 0.02f;
		while (std::ranges::any_of(stopped, [](bool s) { return !s; })) {
			std::array<float, 9> next{};
			for (bool clash = true; clash;) {
				clash = false;
				for (std::size_t i = 0; i < 9; ++i) next[i] = stopped[i] ? want_[i] : std::min(a_scale, want_[i] + kStep);
				std::array<bool, 9> stop = stopped;
				for (std::size_t n = 0; n < boxes.size(); ++n) {
					const auto& a = boxes[n];
					const auto  za = static_cast<std::size_t>(a.zone);
					bool        room = true;
					const auto  r = cut(a, next, room).first;
					if (!room) {
						// whoever pressed it and the feed itself
						stop[za] = true;
						for (const auto& b : boxes) {
							if (b.zone == a.zone || elastic(b)) continue;
							const auto o = at(b, next[static_cast<std::size_t>(b.zone)]);
							if (o.y < r.w + kGap && o.w + kGap > r.y) stop[static_cast<std::size_t>(b.zone)] = true;
						}
					}
					// not over the edge, or not further than it was
					if (r.x < std::min(1.0f, a.r.x) || r.y < std::min(1.0f, a.r.y) || r.z > std::max(a_screen.x - 1.0f, a.r.z) || r.w > std::max(a_screen.y - 1.0f, a.r.w)) stop[za] = true;
					for (std::size_t m = n + 1; m < boxes.size(); ++m) {
						const auto& b = boxes[m];
						const auto  zb = static_cast<std::size_t>(b.zone);
						if (za == zb) continue;
						const float keep = std::min(kGap, Gap(a.r, b.r));  // what lay on each other before is left at that
						bool        any = true;
						if (keep < 0.0f || Gap(r, cut(b, next, any).first) >= keep - 0.01f) continue;
						stop[za] = stop[zb] = true;
					}
				}
				if (stop != stopped) {
					stopped = stop;
					clash = true;  // the ones left are tried again beside those that stay
				}
			}
			want_ = next;
			for (std::size_t i = 0; i < 9; ++i) stopped[i] |= want_[i] >= a_scale - 0.001f;
		}
		for (const auto& b : boxes) {
			bool room = true;
			if (elastic(b)) cut_[b.w->id] = cut(b, want_, room).second;
		}
	}

	void HudScale::Begin(ImDrawList* a_dl, const HudWidgetConfig& a_w, const WidgetRect& a_box)
	{
		dl_ = nullptr;
		if (!on_) return;
		dl_ = a_dl;
		id_ = a_w.id;
		place_ = Of(a_w.id);
		box_ = a_box;
		measured_ = !Grows(a_w.kind);
		// a clip of its own: the drawing's inner clips are told from "the whole screen", which must stay that
		a_dl->PushClipRect(ImVec2(-kFar, -kFar), ImVec2(kFar, kFar), false);
		vtx_ = a_dl->VtxBuffer.Size;
		idx_ = a_dl->IdxBuffer.Size;
		cmd_ = std::max(0, a_dl->CmdBuffer.Size - 1);
		flags_ = a_dl->Flags;
		a_dl->Flags |= ImDrawFlags_TextNoPixelSnap;  // Snap() finds the screen's pixels
		a_dl->_SetPixelDensity(place_.k);
		ImGui::SetPixelDensity(place_.k);
		s_drawing_ = place_;
		s_on_ = true;
	}

	void HudScale::End()
	{
		if (!dl_) return;
		auto* dl = std::exchange(dl_, nullptr);
		s_on_ = false;
		ImGui::SetPixelDensity(1.0f);
		dl->_SetPixelDensity(1.0f);
		dl->Flags = flags_;
		dl->PopClipRect();

		ImVec4 seen(kFar, kFar, -kFar, -kFar);
		if (measured_) {
			for (int i = cmd_; i < dl->CmdBuffer.Size; ++i) {
				const auto& c = dl->CmdBuffer[i];
				if (c.ElemCount == 0 || static_cast<int>(c.IdxOffset) < idx_) continue;
				ImVec4 part(kFar, kFar, -kFar, -kFar);
				for (unsigned n = 0; n < c.ElemCount; ++n) {
					const auto& v = dl->VtxBuffer[static_cast<int>(c.VtxOffset + dl->IdxBuffer[static_cast<int>(c.IdxOffset + n)])];
					if ((v.col >> IM_COL32_A_SHIFT) >= 40) part = { std::min(part.x, v.pos.x), std::min(part.y, v.pos.y), std::max(part.z, v.pos.x), std::max(part.w, v.pos.y) };
				}
				// as far as it is let be seen
				part = { std::max(part.x, c.ClipRect.x), std::max(part.y, c.ClipRect.y), std::min(part.z, c.ClipRect.z), std::min(part.w, c.ClipRect.w) };
				if (part.x < part.z && part.y < part.w) seen = { std::min(seen.x, part.x), std::min(seen.y, part.y), std::max(seen.z, part.z), std::max(seen.w, part.w) };
			}
		}
		for (int i = vtx_; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos = place_.To(dl->VtxBuffer[i].pos);
		for (int i = cmd_; i < dl->CmdBuffer.Size; ++i) {
			auto& c = dl->CmdBuffer[i];
			if (c.ElemCount == 0 || static_cast<int>(c.IdxOffset) < idx_) continue;
			if (c.ClipRect.x <= -kFar) {
				c.ClipRect = { 0.0f, 0.0f, screen_.x, screen_.y };
				continue;
			}
			const auto lo = place_.To({ c.ClipRect.x, c.ClipRect.y }), hi = place_.To({ c.ClipRect.z, c.ClipRect.w });
			c.ClipRect = { std::clamp(lo.x, 0.0f, screen_.x), std::clamp(lo.y, 0.0f, screen_.y), std::clamp(hi.x, 0.0f, screen_.x), std::clamp(hi.y, 0.0f, screen_.y) };
		}
		if (!measured_ || seen.x > seen.z) return;
		// further than was known: room is made (it only grows, so that nothing swings to and fro)
		auto&      p = pads_[id_];
		const Pad  was = p;
		const auto more = [](float& a_v, float a_new) {
			a_new = std::min(a_new, 400.0f);
			if (a_new > a_v + 2.0f) a_v = std::ceil(a_new);
		};
		more(p.l, box_.min.x - seen.x);
		more(p.t, box_.min.y - seen.y);
		more(p.r, seen.z - box_.max.x);
		more(p.b, seen.w - box_.max.y);
		again_ |= !(p == was);
	}

	ImVec2 HudScale::Snap(ImVec2 a_p)
	{
		if (!s_on_) return { std::round(a_p.x), std::round(a_p.y) };
		const auto  s = s_drawing_.To(a_p);
		const float k = s_drawing_.k;
		return { s_drawing_.pivot.x + (std::round(s.x) - s_drawing_.pivot.x) / k, s_drawing_.pivot.y + (std::round(s.y) - s_drawing_.pivot.y) / k };
	}

	float HudScale::Pixel() { return s_on_ ? 1.0f / s_drawing_.k : 1.0f; }
}
