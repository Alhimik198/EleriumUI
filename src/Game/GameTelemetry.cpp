#include "Game/GameTelemetry.h"
#include "Utils/FormUtils.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		bool ShouldHideForOpenMenu(RE::UI* a_ui, bool& a_outDialogue, bool& a_outPaused)
		{
			a_outDialogue = false;
			a_outPaused = false;
			if (!a_ui) return true;

			if (a_ui->IsMenuOpen(RE::MainMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::Console::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::MapMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::MagicMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::BarterMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::JournalMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::LockpickingMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::SleepWaitMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::TweenMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::StatsMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME) ||
			    a_ui->IsMenuOpen("RaceSex Menu"sv)) {
				a_outPaused = true;
				return true;
			}
			if (a_ui->IsMenuOpen("Dialogue Menu"sv)) {
				a_outDialogue = true;
				return true;
			}
			a_outPaused = a_ui->GameIsPaused();
			return a_outPaused;
		}
	}

	GameTelemetry* GameTelemetry::GetSingleton()
	{
		static GameTelemetry instance;
		return &instance;
	}

	std::shared_ptr<const HudTelemetrySnapshot> GameTelemetry::GetSnapshot() const
	{
		std::scoped_lock lk(mutex_);
		return snapshot_;
	}

	void GameTelemetry::CollectOnMainThread(const std::vector<std::string>& a_customGlobalEdids)
	{
		auto snap = std::make_shared<HudTelemetrySnapshot>();

		auto* ui = RE::UI::GetSingleton();
		if (ui) {
			snap->hideForMenu = ShouldHideForOpenMenu(ui, snap->isInDialogue, snap->isPaused);
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || (ui && (ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)))) {
			std::scoped_lock lk(mutex_);
			snapshot_ = std::move(snap);
			return;
		}

		Utils::SafeStage("Telemetry.Collect", player->GetFormID(), [&]() {
			snap->inGame = true;
			snap->playerLevel = player->GetLevel();
			snap->isInCombat = player->IsInCombat();
			snap->isSneaking = player->IsSneaking();
			snap->isOnMount = player->IsOnMount();

			if (const auto* st = player->AsActorState(); st) {
				snap->isWeaponDrawn = st->IsWeaponDrawn();
				snap->isSwimming = st->IsSwimming();
				snap->isSprinting = st->IsSprinting();
			}

			if (const auto* av = player->AsActorValueOwner(); av) {
				snap->hpCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kHealth));
				snap->mpCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kMagicka));
				snap->spCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kStamina));
			}
			snap->hpMax = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kHealth));
			snap->mpMax = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kMagicka));
			snap->spMax = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kStamina));

			snap->shoutRem = std::max(0.0f, player->GetVoiceRecoveryTime());
			if (snap->shoutRem > 0.05f) {
				peakShoutCooldown_ = std::max(peakShoutCooldown_, snap->shoutRem);
			} else {
				peakShoutCooldown_ = 1.0f;
			}
			snap->shoutMax = peakShoutCooldown_;

			constexpr float kRadToDeg = 57.2957795f;
			float deg = std::fmod(player->GetAngleZ() * kRadToDeg, 360.0f);
			if (deg < 0.0f) deg += 360.0f;
			snap->headingDeg = deg;

			// Read target from CrosshairPickData first, then currentCombatTarget fallback
			RE::Actor* targetActor = nullptr;
			if (const auto* pick = RE::CrosshairPickData::GetSingleton(); pick) {
#if defined(EXCLUSIVE_SKYRIM_FLAT)
				if (const auto h = pick->targetActor; h) {
					if (const auto refPtr = h.get(); refPtr) targetActor = refPtr->As<RE::Actor>();
				}
				if (!targetActor) {
					if (const auto h = pick->target; h) {
						if (const auto refPtr = h.get(); refPtr) targetActor = refPtr->As<RE::Actor>();
					}
				}
#else
				if (const auto h = pick->targetActor[0]; h) {
					if (const auto refPtr = h.get(); refPtr) targetActor = refPtr->As<RE::Actor>();
				}
#endif
			}
			if (!targetActor || targetActor == player) {
				if (const auto combatH = player->GetActorRuntimeData().currentCombatTarget; combatH) {
					if (const auto refPtr = combatH.get(); refPtr) targetActor = refPtr.get();
				}
			}

			if (targetActor && targetActor != player && !targetActor->IsDead()) {
				snap->targetValid = true;
				snap->targetName = FormUtils::GetDisplayName(targetActor);
				snap->targetLevel = targetActor->GetLevel();
				if (const auto* tav = targetActor->AsActorValueOwner(); tav) {
					snap->targetHpCur = std::max(0.0f, tav->GetActorValue(RE::ActorValue::kHealth));
				}
				snap->targetHpMax = std::max(1.0f, targetActor->GetActorValueMax(RE::ActorValue::kHealth));
				snap->targetHostile = targetActor->IsHostileToActor(player);
				const auto* npc = targetActor->GetActorBase();
				snap->targetIsBoss = targetActor->IsEssential() ||
				                     (npc && npc->IsUnique()) ||
				                     (snap->targetLevel >= snap->playerLevel + 8);
			}

			// Stealth level (binary sneaky vs combat-aware heuristic + HUDMenu detection)
			snap->stealthLevel = snap->isSneaking ? (snap->isInCombat ? 95.0f : 12.0f) : 0.0f;

			// Slow-changing metadata & active effects (~every 6 frames)
			if ((slowTickCounter_++ % 6) == 0) {
				cachedGold_ = player->GetGoldAmount();
				if (const auto* av = player->AsActorValueOwner(); av) {
					cachedCarryCur_ = std::max(0.0f, av->GetActorValue(RE::ActorValue::kInventoryWeight));
				}
				cachedCarryMax_ = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kCarryWeight));

				if (const auto* loc = player->GetCurrentLocation(); loc) {
					cachedLocation_ = FormUtils::GetDisplayName(loc);
				} else if (const auto* cell = player->GetParentCell(); cell) {
					cachedLocation_ = FormUtils::GetDisplayName(cell);
				} else if (const auto* ws = player->GetWorldspace(); ws) {
					cachedLocation_ = FormUtils::GetDisplayName(ws);
				} else {
					cachedLocation_.clear();
				}

				if (const auto* cal = RE::Calendar::GetSingleton(); cal) {
					const auto tm = cal->GetTime();
					cachedTime_ = std::format("{:02d}:{:02d}", tm.tm_hour, tm.tm_min);
					cachedDate_ = std::format("{}, {} {} 4E {}",
						cal->GetDayName(),
						static_cast<int>(cal->GetDay()),
						cal->GetMonthName(),
						cal->GetYear());
				}

				if (const auto* lObj = player->GetEquippedObject(true); lObj) {
					cachedLeft_ = FormUtils::GetDisplayName(lObj);
				} else {
					cachedLeft_.clear();
				}
				if (const auto* rObj = player->GetEquippedObject(false); rObj) {
					cachedRight_ = FormUtils::GetDisplayName(rObj);
				} else {
					cachedRight_.clear();
				}
				if (const auto* sh = player->GetCurrentShout(); sh) {
					cachedShout_ = FormUtils::GetDisplayName(sh);
				} else if (const auto* pwr = player->GetActorRuntimeData().selectedPower; pwr) {
					cachedShout_ = FormUtils::GetDisplayName(pwr);
				} else {
					cachedShout_.clear();
				}

				cachedEffects_.clear();
				if (auto* mt = player->AsMagicTarget(); mt) {
					if (auto* list = mt->GetActiveEffectList(); list) {
						for (auto* ae : *list) {
							if (!ae || ae->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) {
								continue;
							}
							const auto* base = ae->GetBaseObject();
							if (!base || ae->duration <= 0.1f) continue;
							const float rem = std::max(0.0f, ae->duration - ae->elapsedSeconds);
							if (rem <= 0.05f) continue;
							cachedEffects_.push_back({
								FormUtils::GetDisplayName(base),
								rem,
								ae->duration,
								base->IsDetrimental()
							});
						}
						std::ranges::sort(cachedEffects_, [](const ActiveEffectInfo& a, const ActiveEffectInfo& b) {
							return a.remainingSec < b.remainingSec;
						});
						if (cachedEffects_.size() > 16) cachedEffects_.resize(16);
					}
				}
			}

			snap->goldAmount = cachedGold_;
			snap->carryCur = cachedCarryCur_;
			snap->carryMax = cachedCarryMax_;
			snap->locationName = cachedLocation_;
			snap->gameTimeStr = cachedTime_;
			snap->gameDateStr = cachedDate_;
			snap->leftHandName = cachedLeft_;
			snap->rightHandName = cachedRight_;
			snap->shoutName = cachedShout_;
			snap->activeEffects = cachedEffects_;

			for (const auto& edid : a_customGlobalEdids) {
				if (edid.empty()) continue;
				if (const auto* glob = RE::TESForm::LookupByEditorID<RE::TESGlobal>(edid); glob) {
					snap->customGlobals.emplace(edid, glob->value);
				}
			}
		});

		std::scoped_lock lk(mutex_);
		snapshot_ = std::move(snap);
	}
}
