#pragma once

#include "Game/CombatTracker.h"
#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	struct HudTelemetrySnapshot;
}

namespace Elerium::HUD
{
	struct PublishedPreset;

	class HudCanvasRenderer
	{
	public:
		static HudCanvasRenderer* GetSingleton();

		void Render(
			const Game::HudTelemetrySnapshot& a_snap,
			ImVec2                            a_displaySize,
			float                             a_dt,
			bool                              a_editorOpen,
			bool                              a_canDragCanvas);

		// Studio: is one of our own widgets under this point, or being dragged (other mods' frames give way)
		bool IsOverOwnWidget(ImVec2 a_p) const
		{
			for (const auto& h : hitList_) {
				if (a_p.x >= h.rect.min.x && a_p.y >= h.rect.min.y && a_p.x <= h.rect.max.x && a_p.y <= h.rect.max.y) return true;
			}
			return false;
		}
		// Studio: the topmost widget of ours under a point ("" none), and what was clicked since the last call
		// (nothing: nullopt; an empty place: "")
		std::string                WidgetAt(ImVec2 a_p) const;
		std::optional<std::string> TakeClick() { return std::exchange(clicked_, std::nullopt); }
		bool IsDraggingOwn() const noexcept { return activeDrag_ != DragHandle::None; }
		// the setup wizard shows a preset with sample values (as Studio's preview, without its frames) -
		// its own copy, not the active one; null = off. Render thread only.
		void SetShowcase(std::shared_ptr<const PublishedPreset> a_pub) noexcept { showcase_ = std::move(a_pub); }
		bool IsShowcase() const noexcept { return showcase_ != nullptr; }

	private:
		HudCanvasRenderer() = default;

		struct WidgetAnimState
		{
			float currentAlpha{ 0.0f };
			float smoothPct{ 1.0f };
			float phantomPct{ 1.0f };
			float phantomHold{ 0.0f };
		};

		enum class DragHandle : std::uint8_t
		{
			None = 0,
			Move,
			NW, N, NE, E, SE, S, SW, W
		};

		struct RenderedBounds
		{
			std::string id;
			WidgetRect  rect{};
			bool        locked{ false };
		};

		std::unordered_map<std::string, WidgetAnimState> animStates_;
		std::vector<RenderedBounds>                      hitList_;
		std::shared_ptr<const PublishedPreset>           showcase_;

		// Canvas editor interaction state
		DragHandle  activeDrag_{ DragHandle::None };
		std::string draggingId_;
		ImVec2      dragStartMouse_{};
		ImVec2      dragStartMin_{};
		ImVec2      dragStartMax_{};
		bool        undoPushedForDrag_{ false };
		std::optional<Game::WorldActorInfo> lastBoss_;  // what the boss bar showed last (render thread)
		std::optional<std::string> clicked_;
	};
}
