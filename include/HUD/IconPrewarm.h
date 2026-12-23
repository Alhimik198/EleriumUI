#pragma once

// Fills HUD::ItemCapture's background queue so icons exist before they are shown: in the loot panel
// (the game runs: nothing can be captured there) and on the crafting pages (the hidden vanilla menu
// owns the 3D scene: only cached icons there). Captures run only while the Elerium inventory window
// is open and its own icon queue is empty; each icon is captured once and kept on disk.

namespace Elerium::HUD
{
	class IconPrewarm
	{
	public:
		// The window opened (game thread): what is likely to be looked at soon - the container being
		// looted, the player's bag, what lies in the cell and in its containers and bodies, and what the
		// workbenches around can make and need.
		static void OnMenuOpen();
		// a slice of the work (about 1 ms) each frame the window is open and may capture
		static void Tick();
		static void OnRevert();  // a load / a new game: what was found belongs to the world that went

		// Every item of the game and its plugins (the settings button): how many were queued.
		static std::size_t StartFullWarmup();
		static void        StopFullWarmup();
		// the full warm-up: queued at the start, left in the queue (0 / 0 when none runs)
		static std::size_t WarmupTotal() noexcept;
		static std::size_t WarmupLeft() noexcept;
	};
}
