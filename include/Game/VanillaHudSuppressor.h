#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	// Non-destructive runtime HUDMenu Scaleform clip visibility controller.
	// Caches resolved GFxValue handles per GFxMovieView* and periodically re-asserts
	// hidden flags against ActionScript animations without touching .swf files on disk.
	class VanillaHudSuppressor
	{
	public:
		static VanillaHudSuppressor* GetSingleton();

		void ApplyOnMainThread(const HUD::VanillaHudFlags& a_flags, bool a_masterHudEnabled);
		void ResetCache();

	private:
		VanillaHudSuppressor() = default;

		static constexpr std::size_t kSlotCount = 9;
		struct CachedSlot
		{
			std::array<RE::GFxValue, 2> clips{};
			std::uint8_t                count{ 0 };
			bool                        resolved{ false };
		};

		RE::GFxMovieView*                  lastMovie_{ nullptr };
		HUD::VanillaHudFlags               lastApplied_{};
		bool                               hasApplied_{ false };
		std::uint32_t                      reassertTick_{ 0 };
		std::array<CachedSlot, kSlotCount> cachedSlots_{};
	};
}
