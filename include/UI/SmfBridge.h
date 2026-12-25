#pragma once

// The pages Elerium UI shows in SKSE Menu Framework (when it is installed): the pages of Elerium's own
// settings window, and who draws what on the screen (Studio's table), other mods' HUDs too.
// The framework draws with an ImGui of its own whose header clashes with ours, so the pages live in a
// file of their own built without the precompiled header (src/UI/SmfPage.cpp) and reach the plugin
// only through these plain functions (src/UI/SmfBridge.cpp). Called from the framework's draw thread:
// settings change under the config's lock, everything else is queued to the game's main thread.

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Core/Config.h"  // plain std types only: fine without the precompiled header

namespace Elerium::UI::Smf
{
	// what a changed setting needs besides being stored
	enum class After : int
	{
		Nothing,
		Loot,        // QuickLoot put to sleep / woken
		Keys,        // the hotkeys read again
		Icons,       // resolution and brightness of the 3D icons
		Theme,       // the frames, buttons and size of Elerium's windows
		Bag,         // the inventory's list built again
		Layout       // the inventory layout read again
	};

	// saved by itself shortly after the last change
	Core::PluginConfig Config();
	void               Change(const std::function<void(Core::PluginConfig&)>& a_set, After a_after = After::Nothing);

	struct Info
	{
		bool        inGame{ false };
		std::string version;
	};
	Info        GetInfo();
	std::string KeyName(std::uint32_t a_key);

	// the files to choose from, read on the main thread when a page opens (empty until then)
	struct Lists
	{
		std::vector<std::string>                         skins;
		std::vector<std::string>                         layouts;
		std::vector<std::pair<std::string, std::string>> languages;  // code, name
	};
	Lists GetLists();
	void  SetLanguage(const std::string& a_code);  // of Elerium's windows
	void  SetWindowSkin(const std::string& a_name);
	void  SetTweenSkin(const std::string& a_name);  // empty: as the windows

	// --- a key being chosen: polled, as the framework's menu keeps the game's input to itself
	void BeginKeyCapture(int a_id);
	void CancelKeyCapture();
	int  CapturingKey();                        // the id being chosen, -1 none
	bool PollKeyCapture(std::uint32_t& a_out);  // every frame while one is: true once a key was pressed
	bool HotkeysHeld() noexcept;                // Elerium's hotkeys wait meanwhile (HotkeyManager)

	// --- the game's HUD and other mods' (stored in the HUD preset)
	inline constexpr int kElementCount = 18;  // the order of ScreenElements() and of the page's names
	struct Element
	{
		int  state{ 1 };        // UI::ScreenState: 0 Elerium, 1 the game (shown), 2 hidden, 3 both
		bool canElerium{ false };
	};
	struct OtherHud
	{
		std::string key, label;
		bool        hidden{ false };
		bool        working{ false };  // a menu one works with: "hide all" leaves it
		bool        moved{ false };
		float       x{ 0.0f }, y{ 0.0f }, scale{ 1.0f };
	};
	struct HudState
	{
		std::array<Element, kElementCount> elements{};
		std::vector<OtherHud>              others;
	};
	HudState GetHud();
	void     SetElement(int a_which, int a_state);
	void     SetAllElements(int a_state);  // everything Elerium has a widget for
	void     FindOtherHuds();
	void     SetOtherHidden(const std::string& a_key, bool a_hide);
	void     SetAllOthersHidden(bool a_hide);
	void     SetOtherPlace(const std::string& a_key, float a_x, float a_y, float a_scale);
	void     ResetOtherPlace(const std::string& a_key);

	// --- the Tab menu and the sleep / wait panel (stored in the HUD preset)
	struct TweenPlace
	{
		int   style{ 0 };
		float scale{ 1.0f }, spread{ 1.0f }, x{ 0.0f }, y{ 0.0f };
	};
	struct SleepPlace
	{
		int   style{ 0 };
		float scale{ 1.0f }, x{ 0.0f }, y{ 0.0f };
		bool  showDate{ true }, showQuick{ true }, showEnd{ true }, dayNight{ true }, allNumbers{ false };
		int   timeFormat{ 0 };
	};
	TweenPlace GetTween();
	void       SetTween(const TweenPlace& a_p);
	SleepPlace GetSleep();
	void       SetSleep(const SleepPlace& a_p);

	struct Perf
	{
		float         fps{ 0.0f }, frameMs{ 0.0f };
		std::uint64_t totalUs{ 0 }, telemetryUs{ 0 }, worldUs{ 0 }, hudUs{ 0 }, editorUs{ 0 }, drawUs{ 0 }, tasksUsPerSec{ 0 };
	};
	Perf GetPerf();

	// --- actions
	enum class ResetWhat : int
	{
		General,
		Keys,
		Menus,  // with looting
		Inventory
	};
	void ResetPage(ResetWhat a_what);
	void ResetCellSizes();
	void OpenStudio();
	void OpenInventory();
	void OpenSetupWizard();
	void ReloadTextures();
	void OpenMyFiles();  // the player's folder, in Explorer
	void RenderBagIcons();
	void RecaptureIcons();
	void SaveNow();

	bool Register();  // kDataLoaded: adds the pages when SKSE Menu Framework is loaded (SmfPage.cpp)
}
