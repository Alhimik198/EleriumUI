#pragma once

#include "HUD/HudTypes.h"

// The Elerium sleep / wait panel ([Inventory] replace_sleep_wait_menu). The vanilla Sleep/Wait menu
// stays open but invisible underneath and does the sleeping and the waiting itself: this panel only
// picks the hours and sends its "OK" (or "Cancel"), then shows the time going by. Its layout (a band,
// a 24-hour or a 12-hour dial, a compact box) is the HUD preset's ("sleepWait"), its colours the Tab
// menu's skin (MenuSkin group "tween").
namespace Elerium::UI
{
	class SleepWaitWindow
	{
	public:
		static SleepWaitWindow* GetSingleton();

		// main thread
		void OnOpen();             // ours is up over the hidden vanilla menu
		void OnClosed();           // ours went away: the vanilla menu is cancelled unless it is already gone
		void SetVanillaVisible(bool a_visible);

		// the ImGui frame
		void Render(float a_dt);        // while ours is up (input too)
		void DrawPreview(float a_dt);   // Studio's preview: on the background, no input
		void DrawStudioTab();           // Studio -> Sleep / wait

	private:
		SleepWaitWindow() = default;
		void Accept();
		void Draw(ImDrawList* a_dl, const HUD::SleepWaitLayout& a_l, bool a_input);

		int   hours_{ 1 };
		bool  sleeping_{ false };
		bool  active_{ false };    // "OK" sent: the game sleeps / waits
		bool  accepting_{ false }; // "OK" queued for the main thread
		float startHours_{ 0.0f }; // the game's hours passed when it began
		float shownFor_{ 0.0f };
		float activeFor_{ 0.0f };  // seconds since "OK": no time passing for long = the game (or a mod) said no
		bool  dragging_{ false };  // the slider
		bool  dialDrag_{ false };  // the dial's hand
		float dragAcc_{ 0.0f };    // hours while the hand is dragged (it may go round more than once)
		float prevAngle_{ 0.0f };
		float previewT_{ 0.0f };
		bool  previewOn_{ true };
		bool  previewing_{ false };
	};
}
