#pragma once

#include "Core/Config.h"
#include "HUD/HudTypes.h"
#include "UI/Bundles.h"

// The setup wizard: language, HUD, inventory, which vanilla menus to replace, looting, the look - in one
// window, step by step. It opens by itself at the main menu while [General] setup_done is false (the first
// start, and after an update brings the shipped ini), and from Studio > Settings at any time. It only
// gathers settings that live elsewhere too; nothing is written until Finish (the language at once). The
// HUD step draws its own copy of the chosen preset / skin round the window; the active preset is not
// touched before Finish.

namespace Elerium::HUD
{
	struct PublishedPreset;
}

namespace Elerium::UI
{
	class SetupWizard
	{
	public:
		static SetupWizard* GetSingleton();

		void Tick();                  // main thread, every frame: opens it at the main menu on the first start
		void Open(bool a_firstRun);   // main thread
		void Render();                // inside our ImGui frame, while it is open

	private:
		SetupWizard() = default;
		void Close(bool a_markDone, bool a_revert);
		void ApplyTheme(int a_theme);
		void Finish();
		void EnsurePeek();            // the chosen preset read from its file (its skin, its vanilla HUD flags)
		void UpdateShowcase();        // the HUD step's preview: the chosen preset with the chosen skin
		void PickBundle(const BundleInfo& a_b);
		const BundleInfo* FindBundle(const std::string& a_id) const;

		void StepLanguage();
		void StepHud();
		void StepVanilla();
		void StepInventory();
		void StepBagLayout();
		void StepMenus();
		void StepLoot();
		void StepLook();
		void StepSummary();

		Core::PluginConfig       draft_{};
		std::vector<std::string> presets_;
		std::vector<std::string> hudSkins_;
		std::vector<std::string> skins_;      // window skins (MenuSkins/)
		std::vector<BundleInfo>  bundles_;
		std::string              activePresetName_;  // the preset in use when the wizard opened
		std::string              activeHudSkin_;     // ... and its HUD skin
		std::string              hudSkin_;           // the chosen HUD skin; empty = the preset's own
		std::string              presetSkin_;        // the chosen preset's own HUD skin
		std::string              bundleId_;          // a bundle picked and not changed since
		char                     presetFilter_[64]{};
		char                     skinFilter_[64]{};
		HUD::HudPreset           peek_;              // the chosen preset as its file has it
		std::string              peekName_;
		bool                     peekOk_{ false };
		HUD::VanillaHudFlags     vanilla_{};         // the vanilla HUD elements to hide (the chosen preset's to start with)
		std::shared_ptr<const HUD::PublishedPreset> showcasePub_;
		std::string              showcaseKey_;
		int                      originalTheme_{ 0 };
		int                      step_{ 0 };
		bool                     firstRun_{ false };
		bool                     autoDone_{ false };     // the first-start opening happened (or is not needed)
		bool                     pausedByUs_{ false };
		std::chrono::steady_clock::time_point mainMenuSeen_{};
	};
}
