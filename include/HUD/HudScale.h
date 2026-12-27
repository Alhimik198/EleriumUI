#pragma once

#include "HUD/HudTypes.h"

// The size of the whole HUD ([General] hud_scale). A widget is laid out and drawn as at 100 %, and what it has drawn
// is then enlarged around its corner, edge or the middle of the screen: bars, gaps, pictures and words together, the
// letters rasterised at the size they are seen at. At 1.0 none of this runs.
//
// Widgets of one part of the screen (nine of them) grow by one factor around one point, so they keep to each other.
// Where two parts would meet, or leave the screen, both stop there and the rest goes on.

namespace Elerium::HUD
{
	struct PublishedPreset;

	class HudScale
	{
	public:
		struct Place
		{
			float  k{ 1.0f };
			ImVec2 pivot{};
			ImVec2 To(ImVec2 a_p) const { return { pivot.x + (a_p.x - pivot.x) * k, pivot.y + (a_p.y - pivot.y) * k }; }
			WidgetRect To(const WidgetRect& a_r) const { return { To(a_r.min), To(a_r.max), To(a_r.anchorPx) }; }
		};

		static constexpr float kMin = 0.6f, kMax = 2.0f;

		// once a frame, before the widgets: a_scale 1 turns it off
		void  Prepare(const PublishedPreset& a_pub, ImVec2 a_screen, float a_scale, float a_dt);
		bool  On() const noexcept { return on_; }
		Place Of(const std::string& a_id) const;  // of any widget of the preset, a disabled one too
		// The rectangle to draw it in, as at 100 %. The feed and the event banner wrap their words: a wide one gets
		// larger letters, not a still wider box
		WidgetRect Local(const HudWidgetConfig& a_w, const WidgetRect& a_box) const;
		WidgetRect Seen(const HudWidgetConfig& a_w, const WidgetRect& a_box) const { return Of(a_w.id).To(Local(a_w, a_box)); }

		// around the drawing of one widget
		void Begin(ImDrawList* a_dl, const HudWidgetConfig& a_w, const WidgetRect& a_box);
		void End();

		// text in the drawing: the nearest whole pixel of the screen, in the widget's own coordinates; how large a pixel is there
		static ImVec2 Snap(ImVec2 a_p);
		static float  Pixel();

	private:
		struct Pad
		{
			float l{ 0 }, t{ 0 }, r{ 0 }, b{ 0 };  // how far the drawing goes over the widget's rectangle
			bool  operator==(const Pad&) const = default;
		};
		void Solve(const PublishedPreset& a_pub, ImVec2 a_screen, float a_scale);

		bool                                   on_{ false };
		bool                                   again_{ false };  // a widget drew further than was known
		std::uint64_t                          revision_{ 0 };
		std::string                            preset_, language_;
		ImVec2                                 screen_{};
		float                                  scale_{ 1.0f };
		std::unordered_map<std::string, int>   zone_;
		std::unordered_map<std::string, Pad>   pads_;  // as seen so far
		std::array<float, 9>                   want_{}, now_{};
		std::unordered_map<std::string, ImVec2> cut_;  // left and right on the screen: where a feed ends beside others

		// the widget being drawn
		ImDrawList*            dl_{ nullptr };
		Place                  place_{};
		std::string            id_;
		WidgetRect             box_{};
		bool                   measured_{ true };
		int                    vtx_{ 0 }, idx_{ 0 }, cmd_{ 0 };
		int                    flags_{ 0 };
		static inline Place    s_drawing_{};
		static inline bool     s_on_{ false };
	};
}
