#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	struct HudTelemetrySnapshot;
}

namespace Elerium::HUD
{
	struct CameraProj
	{
		float         worldToCam[4][4]{};
		RE::NiRect<float> port{};
		float         viewW{ 0.0f };
		float         viewH{ 0.0f };
		float         portScaleX{ 1.0f };
		float         portBiasX{ 0.0f };
		float         portScaleY{ 1.0f };
		float         portBiasY{ 0.0f };
		bool          valid{ false };
	};

	class WorldHudRenderer
	{
	public:
		static WorldHudRenderer* GetSingleton();

		static CameraProj BuildCameraProj(RE::NiCamera* a_cam, float a_viewW, float a_viewH) noexcept;
		static bool       ProjectPoint(const CameraProj& a_proj, const RE::NiPoint3& a_pt, ImVec2& a_outScreen) noexcept;

		void Render(
			ImDrawList*                       a_dl,
			const Game::HudTelemetrySnapshot& a_snap,
			const WorldHudConfig&             a_cfg,
			ImVec2                            a_displaySize,
			float                             a_dt,
			bool                              a_previewMode,
			int&                              a_outActiveBars,
			int&                              a_outActivePopups);

	private:
		WorldHudRenderer() = default;

		struct ActorAnimState
		{
			float smoothPct{ 1.0f };
			float phantomPct{ 1.0f };
			float phantomHold{ 0.0f };
			float lastSeenSec{ 0.0f };
		};

		std::unordered_map<RE::FormID, ActorAnimState> actorAnims_;
		std::vector<ImVec4>                            placedBarRects_;
		float                                          elapsedSec_{ 0.0f };
	};
}
