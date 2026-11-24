#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	struct HudTelemetrySnapshot;
}

namespace Elerium::HUD
{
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

		// Canvas editor interaction state
		DragHandle  activeDrag_{ DragHandle::None };
		std::string draggingId_;
		ImVec2      dragStartMouse_{};
		ImVec2      dragStartMin_{};
		ImVec2      dragStartMax_{};
		bool        undoPushedForDrag_{ false };
	};
}
