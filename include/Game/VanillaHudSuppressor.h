#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	// Non-destructive runtime HUDMenu Scaleform clip visibility controller.
	// Never replaces hudmenu.swf; sets _visible only on user-selected elements.
	class VanillaHudSuppressor
	{
	public:
		static VanillaHudSuppressor* GetSingleton();

		void ApplyOnMainThread(const HUD::VanillaHudFlags& a_flags, bool a_masterHudEnabled);
		void ResetCache();

	private:
		VanillaHudSuppressor() = default;

		RE::GFxMovieView*    lastMovie_{ nullptr };
		HUD::VanillaHudFlags lastApplied_{};
		bool                 hasApplied_{ false };
	};
}
