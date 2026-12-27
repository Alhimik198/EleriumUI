#pragma once

#include "Game/CombatTracker.h"
#include "HUD/HudScale.h"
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
		// what each enabled widget of the HUD drew last (main thread; not the wizard's sample)
		struct Drawn
		{
			WidgetRect  rect{};
			float       alpha{ 0.0f };
			const char* hidden{ nullptr };  // why it does not want to be seen; null: it does
			std::string label, text;        // a bar's words
			bool        bar{ false };
			float       cur{ 0.0f }, max{ 0.0f }, pct{ 0.0f };
			bool        sample{ false };    // Studio's sample values
			float       scale{ 1.0f };      // of its part of the screen (hud_scale, or as much of it as there is room for)
		};
		const std::unordered_map<std::string, Drawn>& LastDrawn() const noexcept { return drawn_; }
		bool DrawnLately() const { return std::chrono::steady_clock::now() - drawnAt_ < std::chrono::milliseconds(500); }
		ImVec2                                        DrawnScreen() const noexcept { return drawnScreen_; }
		const HudScale& Scale() const noexcept { return scale_; }
		// Studio lays the HUD out at 100 %, where its places are kept; at its size in the game it is only looked at
		void ViewAtGameSize(bool a_on) noexcept { gameSize_ = a_on; }
		bool AtGameSize() const noexcept { return gameSize_; }
		void PeekAtGameSize() { peekUntil_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200); }  // while the size is being set
		static constexpr float kFont = 17.5f;  // the HUD's words are of its own size, not of the windows' (ui_scale)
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
		std::unordered_map<std::string, Drawn>           drawn_;
		HudScale                                         scale_;
		bool                                             gameSize_{ false };
		std::chrono::steady_clock::time_point            peekUntil_{};
		std::chrono::steady_clock::time_point            drawnAt_{};
		ImVec2                                           drawnScreen_{};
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
