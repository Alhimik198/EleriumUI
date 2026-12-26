#include "UI/ScreenElements.h"

namespace Elerium::UI
{
	namespace
	{
		using K = HUD::WidgetKind;
		using V = HUD::VanillaHudFlags;

		// the order is also that of the names in SmfPage.cpp (PageHud)
		constexpr ScreenElement kElements[] = {
			{ TrP("Health", "Здоровье"), K::HealthBar, &V::hideHealth },
			{ TrP("Magicka", "Магия"), K::MagickaBar, &V::hideMagicka },
			{ TrP("Stamina", "Запас сил"), K::StaminaBar, &V::hideStamina },
			{ TrP("Compass", "Компас"), K::CompassStrip, &V::hideCompass },
			{ TrP("Shout cooldown", "Откат крика"), K::ShoutCooldown, &V::hideShout },
			{ TrP("Stealth eye", "Глаз скрытности"), K::StealthIndicator, &V::hideStealth },
			{ TrP("The enemy's health", "Здоровье врага"), K::TargetBar, &V::hideEnemyHealth },
			{ TrP("Weapon charge", "Заряд оружия"), K::WeaponChargeBar, &V::hideChargeMeters },
			{ TrP("Notifications", "Уведомления"), K::NotificationFeed, &V::hideNotifications },
			{ TrP("Skill and level progress", "Прогресс навыка и уровня"), K::XpProgressBar, &V::hideLevelMeter },
			{ TrP("Crosshair", "Прицел"), std::nullopt, &V::hideCrosshair },
			{ TrP("The activate prompt (\"E  Take ...\")", "Подсказка у прицела («E  Взять ...»)"), std::nullopt, &V::hideActivatePrompt },
			{ TrP("Subtitles", "Субтитры"), std::nullopt, &V::hideSubtitles },
			{ TrP("Quest updates", "Сообщения о заданиях"), K::EventBanner, &V::hideQuestUpdates },
			{ TrP("Location names", "Названия локаций"), std::nullopt, &V::hideLocationName },
			{ TrP("Arrow count", "Счётчик стрел"), std::nullopt, &V::hideArrowCount },
			{ TrP("The floating quest marker", "Маркер задания над целью"), std::nullopt, &V::hideQuestMarker },
			{ TrP("Tutorial hints", "Обучающие подсказки"), std::nullopt, &V::hideTutorials },
		};

		HUD::HudLayoutEngine::ScreenChange ChangeFor(const ScreenElement& a_e, ScreenState a_s)
		{
			return { a_e.kind, a_s == ScreenState::Elerium, a_e.flag, a_s != ScreenState::Game };
		}
	}

	std::span<const ScreenElement> ScreenElements() { return kElements; }

	ScreenState GetScreenState(const HUD::HudPreset& a_p, const ScreenElement& a_e)
	{
		const bool hidden = a_p.vanillaHud.*a_e.flag;
		const bool ours = a_e.kind && std::ranges::any_of(a_p.widgets, [&](const HUD::HudWidgetConfig& w) { return w.enabled && w.kind == *a_e.kind; });
		if (ours) return hidden ? ScreenState::Elerium : ScreenState::Both;
		return hidden ? ScreenState::Hidden : ScreenState::Game;
	}

	void SetScreenState(const ScreenElement& a_e, ScreenState a_s)
	{
		if (a_s == ScreenState::Both || (a_s == ScreenState::Elerium && !a_e.kind)) return;
		const auto c = ChangeFor(a_e, a_s);
		HUD::HudLayoutEngine::GetSingleton()->SetScreenElements(std::span(&c, 1));
	}

	void SetAllScreenStates(ScreenState a_s)
	{
		if (a_s == ScreenState::Both) return;
		std::vector<HUD::HudLayoutEngine::ScreenChange> all;
		for (const auto& e : kElements) {
			if (e.kind) all.push_back(ChangeFor(e, a_s));
		}
		HUD::HudLayoutEngine::GetSingleton()->SetScreenElements(all);
	}
}
