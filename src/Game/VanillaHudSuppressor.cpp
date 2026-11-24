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
				const auto segView = (dot == std::string_view::npos)
					                     ? a_dotPath.substr(start)
					                     : a_dotPath.substr(start, dot - start);
				if (segView.empty() || !cur.IsObject() || segView.size() >= 127) return false;
				char segBuf[128];
				std::memcpy(segBuf, segView.data(), segView.size());
				segBuf[segView.size()] = '\0';

				RE::GFxValue next;
				if (!cur.GetMember(segBuf, &next) || next.IsUndefined() || next.IsNull()) {
					return false;
				}
				cur = next;
				if (dot == std::string_view::npos) break;
				start = dot + 1;
			}
			a_out = cur;
			return true;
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
		reassertTick_ = 0;
		for (auto& slot : cachedSlots_) {
			slot.clips[0].SetUndefined();
			slot.clips[1].SetUndefined();
			slot.count = 0;
			slot.resolved = false;
		}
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

		RE::GFxMovieView*          movie = hudMenu->uiMovie.get();
		const HUD::VanillaHudFlags eff = a_masterHudEnabled ? a_flags : HUD::VanillaHudFlags{};
		const bool                 movieChanged = (movie != lastMovie_) || !hasApplied_;

		if (movieChanged) {
			for (auto& slot : cachedSlots_) {
				slot.clips[0].SetUndefined();
				slot.clips[1].SetUndefined();
				slot.count = 0;
				slot.resolved = false;
			}
			reassertTick_ = 0;
		}

		const bool flagsChanged = (eff != lastApplied_);
		const bool periodicReassert = ((++reassertTick_ % 10) == 0);

		const bool anyHidden =
			eff.hideHealth || eff.hideMagicka || eff.hideStamina ||
			eff.hideCompass || eff.hideShout || eff.hideStealth ||
			eff.hideCrosshair || eff.hideEnemyHealth || eff.hideChargeMeters;

		if (!movieChanged && !flagsChanged && (!periodicReassert || !anyHidden)) {
			return;
		}

		Utils::SafeStage("VanillaHud.Apply", 0, [&]() {
			auto& rt = hudMenu->GetRuntimeData();
			if (!rt.root.IsDisplayObject()) return;
			RE::GFxValue root = rt.root;

			auto syncSlot = [&](std::size_t a_slotIdx, bool a_newHide, bool a_prevHide,
								const char* a_p0, const char* a_p1 = nullptr) {
				const bool needApply = movieChanged ? a_newHide
				                                    : ((a_newHide != a_prevHide) || (periodicReassert && a_newHide));
				if (!needApply) return;

				auto& slot = cachedSlots_[a_slotIdx];
				if (!slot.resolved) {
					slot.count = 0;
					if (a_p0 && ResolveClipPath(root, a_p0, slot.clips[slot.count]) && slot.clips[slot.count].IsDisplayObject()) {
						++slot.count;
					}
					if (a_p1 && ResolveClipPath(root, a_p1, slot.clips[slot.count]) && slot.clips[slot.count].IsDisplayObject()) {
						++slot.count;
					}
					slot.resolved = true;
				}

				const bool  vis = !a_newHide;
				const float alpha = a_newHide ? 0.0f : 100.0f;
				for (std::uint8_t i = 0; i < slot.count; ++i) {
					if (slot.clips[i].IsDisplayObject()) {
						slot.clips[i].SetMember("_visible", RE::GFxValue(vis));
						slot.clips[i].SetMember("_alpha", RE::GFxValue(alpha));
					}
				}
			};

			syncSlot(0, eff.hideHealth, lastApplied_.hideHealth, "Health");
			syncSlot(1, eff.hideMagicka, lastApplied_.hideMagicka, "Magicka");
			syncSlot(2, eff.hideStamina, lastApplied_.hideStamina, "Stamina");
			syncSlot(3, eff.hideCompass, lastApplied_.hideCompass, "CompassShoutMeterHolder.Compass");
			syncSlot(4, eff.hideShout, lastApplied_.hideShout, "CompassShoutMeterHolder.ShoutMeterInstance", "ShoutMeterInstance");
			syncSlot(5, eff.hideStealth, lastApplied_.hideStealth, "StealthMeterInstance");
			syncSlot(6, eff.hideCrosshair, lastApplied_.hideCrosshair, "CrosshairInstance", "CrosshairAlert");
			syncSlot(7, eff.hideEnemyHealth, lastApplied_.hideEnemyHealth, "EnemyHealth");
			syncSlot(8, eff.hideChargeMeters, lastApplied_.hideChargeMeters, "LeftChargeMeter", "RightChargeMeter");
		});

		lastMovie_ = movie;
		lastApplied_ = eff;
		hasApplied_ = true;
	}
}
