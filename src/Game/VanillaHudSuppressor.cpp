#include "Game/VanillaHudSuppressor.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		bool ResolveClipPath(RE::GFxValue& a_root, std::string_view a_dotPath, RE::GFxValue& a_out)
		{
			RE::GFxValue cur = a_root;
			std::size_t  start = 0;
			while (start <= a_dotPath.size()) {
				const auto dot = a_dotPath.find('.', start);
				const std::string seg(dot == std::string_view::npos
					                      ? a_dotPath.substr(start)
					                      : a_dotPath.substr(start, dot - start));
				if (seg.empty() || !cur.IsObject()) return false;
				RE::GFxValue next;
				if (!cur.GetMember(seg.c_str(), &next) || next.IsUndefined() || next.IsNull()) {
					return false;
				}
				cur = next;
				if (dot == std::string_view::npos) break;
				start = dot + 1;
			}
			a_out = cur;
			return true;
		}

		void SetClipVisibility(RE::GFxValue& a_root, std::initializer_list<const char*> a_paths, bool a_visible)
		{
			for (const char* path : a_paths) {
				RE::GFxValue clip;
				if (ResolveClipPath(a_root, path, clip) && clip.IsDisplayObject()) {
					clip.SetMember("_visible", RE::GFxValue(a_visible));
				}
			}
		}
	}

	VanillaHudSuppressor* VanillaHudSuppressor::GetSingleton()
	{
		static VanillaHudSuppressor instance;
		return &instance;
	}

	void VanillaHudSuppressor::ResetCache()
	{
		lastMovie_ = nullptr;
		lastApplied_ = {};
		hasApplied_ = false;
	}

	void VanillaHudSuppressor::ApplyOnMainThread(const HUD::VanillaHudFlags& a_flags, bool a_masterHudEnabled)
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui) return;

		const auto hudMenu = ui->GetMenu<RE::HUDMenu>();
		if (!hudMenu || !hudMenu->uiMovie) {
			ResetCache();
			return;
		}

		RE::GFxMovieView*             movie = hudMenu->uiMovie.get();
		const HUD::VanillaHudFlags    eff = a_masterHudEnabled ? a_flags : HUD::VanillaHudFlags{};
		const bool                    movieChanged = (movie != lastMovie_) || !hasApplied_;

		if (!movieChanged && eff == lastApplied_) {
			return;
		}

		Utils::SafeStage("VanillaHud.Apply", 0, [&]() {
			auto& rt = hudMenu->GetRuntimeData();
			if (!rt.root.IsDisplayObject()) return;
			RE::GFxValue root = rt.root;

			auto sync = [&](bool a_newHide, bool a_prevHide, std::initializer_list<const char*> a_paths) {
				if (movieChanged) {
					if (a_newHide) SetClipVisibility(root, a_paths, false);
				} else if (a_newHide != a_prevHide) {
					SetClipVisibility(root, a_paths, !a_newHide);
				}
			};

			sync(eff.hideHealth, lastApplied_.hideHealth, { "Health" });
			sync(eff.hideMagicka, lastApplied_.hideMagicka, { "Magicka" });
			sync(eff.hideStamina, lastApplied_.hideStamina, { "Stamina" });
			sync(eff.hideCompass, lastApplied_.hideCompass, { "CompassShoutMeterHolder.Compass" });
			sync(eff.hideShout, lastApplied_.hideShout, { "CompassShoutMeterHolder.ShoutMeterInstance", "ShoutMeterInstance" });
			sync(eff.hideStealth, lastApplied_.hideStealth, { "StealthMeterInstance" });
			sync(eff.hideCrosshair, lastApplied_.hideCrosshair, { "CrosshairInstance", "CrosshairAlert" });
			sync(eff.hideEnemyHealth, lastApplied_.hideEnemyHealth, { "EnemyHealth" });
			sync(eff.hideChargeMeters, lastApplied_.hideChargeMeters, { "LeftChargeMeter", "RightChargeMeter" });
		});

		lastMovie_ = movie;
		lastApplied_ = eff;
		hasApplied_ = true;
	}
}
