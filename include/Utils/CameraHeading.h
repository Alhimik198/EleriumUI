#pragma once

namespace Elerium::Utils
{
	// Where the compass faces: the camera's heading (radians, 0 = north, clockwise), as the game's own
	// compass and Compass Navigation Overhaul read it. With a mod that turns the character apart from the
	// camera (True Directional Movement running towards the camera) the character's angle was off by up
	// to 180 degrees. The character's angle when there is no camera.
	inline float CameraHeadingRad(RE::PlayerCharacter* a_player)
	{
		if (auto* cam = RE::PlayerCamera::GetSingleton(); cam && cam->currentState) {
			const float yaw = cam->GetRuntimeData2().yaw;
			if (std::isfinite(yaw)) return yaw;
		}
		return a_player ? a_player->GetAngleZ() : 0.0f;
	}
}
