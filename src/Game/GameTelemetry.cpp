#include "Utils/CameraHeading.h"
#include "Core/Config.h"
#include "HUD/ItemCapture.h"
#include "Game/GameTelemetry.h"
#include "Game/SurvivalNeeds.h"
#include "Game/TrueHudBridge.h"
#include "Game/CombatTracker.h"
#include "Utils/FormUtils.h"
#include "UI/Clock.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		constexpr std::uint32_t kBitMainMenu = 1u << 0;
		constexpr std::uint32_t kBitLoading = 1u << 1;
		constexpr std::uint32_t kBitDialogue = 1u << 2;
		constexpr std::uint32_t kBitConsole = 1u << 3;
		constexpr std::uint32_t kBitMap = 1u << 4;
		constexpr std::uint32_t kBitInventory = 1u << 5;
		constexpr std::uint32_t kBitMagic = 1u << 6;
		constexpr std::uint32_t kBitContainer = 1u << 7;
		constexpr std::uint32_t kBitBarter = 1u << 8;
		constexpr std::uint32_t kBitCrafting = 1u << 9;
		constexpr std::uint32_t kBitJournal = 1u << 10;
		constexpr std::uint32_t kBitLockpick = 1u << 11;
		constexpr std::uint32_t kBitSleepWait = 1u << 12;
		constexpr std::uint32_t kBitTween = 1u << 13;
		constexpr std::uint32_t kBitStats = 1u << 14;
		constexpr std::uint32_t kBitFavorites = 1u << 15;
		constexpr std::uint32_t kBitRaceSex = 1u << 16;
		// AE (1.6.x) menus: Creations / Creation Club / mod manager
		constexpr std::uint32_t kBitCreations = 1u << 17;

		constexpr std::uint32_t kMaskInLoadingOrMain = kBitMainMenu | kBitLoading;
		constexpr std::uint32_t kMaskBlockingUi =
			kBitMainMenu | kBitLoading | kBitConsole | kBitMap | kBitInventory | kBitMagic |
			kBitContainer | kBitBarter | kBitCrafting | kBitJournal | kBitLockpick |
			kBitSleepWait | kBitTween | kBitStats | kBitFavorites | kBitRaceSex | kBitCreations;

		std::uint32_t MenuBitForName(std::string_view a_name) noexcept
		{
			if (a_name == "Main Menu") return kBitMainMenu;
			if (a_name == "Loading Menu") return kBitLoading;
			if (a_name == "Dialogue Menu") return kBitDialogue;
			if (a_name == "Console") return kBitConsole;
			if (a_name == "MapMenu") return kBitMap;
			if (a_name == "InventoryMenu") return kBitInventory;
			if (a_name == "MagicMenu") return kBitMagic;
			if (a_name == "ContainerMenu") return kBitContainer;
			if (a_name == "BarterMenu") return kBitBarter;
			if (a_name == "Crafting Menu") return kBitCrafting;
			if (a_name == "Journal Menu") return kBitJournal;
			if (a_name == "Lockpicking Menu") return kBitLockpick;
			if (a_name == "Sleep/Wait Menu") return kBitSleepWait;
			if (a_name == "TweenMenu") return kBitTween;
			if (a_name == "StatsMenu") return kBitStats;
			if (a_name == "FavoritesMenu") return kBitFavorites;
			if (a_name == "RaceSex Menu") return kBitRaceSex;
			if (a_name == "Marketplace Menu" || a_name == "Creation Club Menu" || a_name == "Mod Manager Menu") return kBitCreations;
			return 0;
		}

		const char* SchoolShortName(RE::ActorValue a_av) noexcept
		{
			switch (a_av) {
			case RE::ActorValue::kDestruction: return "Destruction";
			case RE::ActorValue::kRestoration: return "Restoration";
			case RE::ActorValue::kAlteration: return "Alteration";
			case RE::ActorValue::kConjuration: return "Conjuration";
			case RE::ActorValue::kIllusion: return "Illusion";
			default: return "Spell";
			}
		}

		const char* WeaponTypeTag(RE::WEAPON_TYPE a_wt) noexcept
		{
			switch (a_wt) {
			case RE::WEAPON_TYPE::kHandToHandMelee: return "Unarmed";
			case RE::WEAPON_TYPE::kOneHandSword: return "Sword";
			case RE::WEAPON_TYPE::kOneHandDagger: return "Dagger";
			case RE::WEAPON_TYPE::kOneHandAxe: return "War Axe";
			case RE::WEAPON_TYPE::kOneHandMace: return "Mace";
			case RE::WEAPON_TYPE::kTwoHandSword: return "Greatsword";
			case RE::WEAPON_TYPE::kTwoHandAxe: return "Battleaxe";
			case RE::WEAPON_TYPE::kBow: return "Bow";
			case RE::WEAPON_TYPE::kStaff: return "Staff";
			case RE::WEAPON_TYPE::kCrossbow: return "Crossbow";
			default: return "Weapon";
			}
		}

		void PopulateFormSourceMeta(const RE::TESForm* a_form, EquippedSlotInfo& a_out)
		{
			if (!a_form) return;
			a_out.localFormId = a_form->GetLocalFormID();
			if (const auto* f = a_form->GetFile(0); f) {
				a_out.pluginName = std::string(f->GetFilename());
			}
		}

		// the picture the inventory and the magic page have of it, made now if it was never seen there
		void WantSprite(RE::TESForm* a_form, EquippedSlotInfo& a_out)
		{
			if (!a_form || !Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast()) return;
			RE::TESBoundObject* art = nullptr;
			if (const auto* sp = a_form->As<RE::SpellItem>()) art = sp->menuDispObject;
			else if (const auto* sh = a_form->As<RE::TESShout>()) art = sh->menuDispObject;
			else art = a_form->As<RE::TESBoundObject>();
			a_out.sprite = HUD::ItemCapture::GetSingleton()->Want(art);
		}
	}

	GameTelemetry* GameTelemetry::GetSingleton()
	{
		static GameTelemetry instance;
		return &instance;
	}

	void GameTelemetry::InstallMenuSink()
	{
		if (menuSinkInstalled_) return;
		if (auto* ui = RE::UI::GetSingleton(); ui) {
			std::uint32_t initial = 0;
			if (ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) initial |= kBitMainMenu;
			if (ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) initial |= kBitLoading;
			if (ui->IsMenuOpen("Dialogue Menu"sv)) initial |= kBitDialogue;
			openMenuBits_.store(initial, std::memory_order_release);

			ui->AddEventSink<RE::MenuOpenCloseEvent>(this);
			menuSinkInstalled_ = true;
			logger::info("[GameTelemetry] Registered lock-free MenuOpenCloseEvent sink.");
		}
	}

	RE::BSEventNotifyControl GameTelemetry::ProcessEvent(
		const RE::MenuOpenCloseEvent* a_event,
		RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
	{
		if (!a_event) return RE::BSEventNotifyControl::kContinue;
		const std::uint32_t bit = MenuBitForName(a_event->menuName.c_str());
		if (bit != 0) {
			if (a_event->opening) {
				openMenuBits_.fetch_or(bit, std::memory_order_acq_rel);
			} else {
				openMenuBits_.fetch_and(~bit, std::memory_order_acq_rel);
			}
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	std::shared_ptr<const HudTelemetrySnapshot> GameTelemetry::GetSnapshot() const
	{
		return std::make_shared<HudTelemetrySnapshot>(GetLatestSnapshot());
	}

	EquippedSlotInfo GameTelemetry::InspectHandSlot(RE::PlayerCharacter* a_player, bool a_left)
	{
		EquippedSlotInfo info;
		if (!a_player) return info;

		RE::InventoryEntryData* entry = a_player->GetEquippedEntryData(a_left);
		RE::TESForm*            obj = entry ? entry->GetObject() : a_player->GetEquippedObject(a_left);
		if (!obj) return info;

		info.valid = true;
		info.name = (entry && entry->GetDisplayName() && entry->GetDisplayName()[0] != '\0')
		                ? entry->GetDisplayName()
		                : FormUtils::GetDisplayName(obj);
		info.icon = HUD::ClassifyFormIcon(obj);
		PopulateFormSourceMeta(obj, info);
		WantSprite(obj, info);

		if (const auto* weap = obj->As<RE::TESObjectWEAP>(); weap) {
			info.isWeapon = true;
			info.categoryTag = WeaponTypeTag(weap->GetWeaponType());
			{
				const auto t = weap->GetWeaponType();
				info.isTwoHanded = t == RE::WEAPON_TYPE::kTwoHandSword || t == RE::WEAPON_TYPE::kTwoHandAxe ||
				                   t == RE::WEAPON_TYPE::kBow || t == RE::WEAPON_TYPE::kCrossbow;
			}
			info.damage = entry ? std::max(0.0f, a_player->GetDamage(entry)) : static_cast<float>(weap->GetAttackDamage());

			if (weap->GetWeaponType() == RE::WEAPON_TYPE::kStaff && weap->formEnchanting) {
				info.magickaCost = weap->formEnchanting->CalculateMagickaCost(a_player);
			}
			const auto* ench = entry ? entry->GetEnchantment() : weap->formEnchanting;
			if (ench) {
				info.isEnchanted = true;
				float maxC = static_cast<float>(weap->amountofEnchantment);
				if (maxC <= 1.0f) maxC = 1000.0f;
				float curC = 0.0f;
				if (const auto* av = a_player->AsActorValueOwner(); av) {
					curC = av->GetActorValue(a_left ? RE::ActorValue::kLeftItemCharge : RE::ActorValue::kRightItemCharge);
				}
				if (const auto optPct = entry ? entry->GetEnchantmentCharge() : std::nullopt; optPct && *optPct >= 0.0) {
					info.chargeCur = static_cast<float>(*optPct) * maxC / 100.0f;
					if (curC > 0.1f) info.chargeCur = curC;
				} else {
					info.chargeCur = curC;
				}
				info.chargeMax = std::max(1.0f, maxC);
				info.chargeCur = std::clamp(info.chargeCur, 0.0f, info.chargeMax);
			}
			if (entry && entry->extraLists) {
				for (const auto* xl : *entry->extraLists) {
					if (!xl) continue;
					if (const auto* ep = xl->GetByType<RE::ExtraPoison>(); ep && ep->poison) {
						info.isPoisoned = true;
						info.poisonName = FormUtils::GetDisplayName(ep->poison);
						info.poisonCount = static_cast<std::int32_t>(ep->count);
						break;
					}
				}
			}
		} else if (const auto* sp = obj->As<RE::SpellItem>(); sp) {
			info.isSpell = true;
			info.schoolName = SchoolShortName(sp->GetAssociatedSkill());
			info.categoryTag = info.schoolName;
			info.isConcentration = (sp->GetCastingType() == RE::MagicSystem::CastingType::kConcentration);
			info.magickaCost = std::max(0.0f, sp->CalculateMagickaCost(a_player));
		} else if (const auto* arm = obj->As<RE::TESObjectARMO>(); arm) {
			info.isShield = arm->IsShield();
			info.categoryTag = info.isShield ? "Shield" : "Armor";
			info.armorRating = entry ? std::max(0.0f, a_player->GetArmorValue(entry)) : 0.0f;
		} else if (obj->As<RE::TESObjectLIGH>()) {
			info.categoryTag = "Torch";
		}

		return info;
	}

	EquippedSlotInfo GameTelemetry::InspectShoutSlot(RE::PlayerCharacter* a_player, float a_rem, float a_max)
	{
		EquippedSlotInfo info;
		if (!a_player) return info;

		if (auto* sh = a_player->GetCurrentShout(); sh) {
			info.valid = true;
			info.isShout = true;
			info.name = FormUtils::GetDisplayName(sh);
			info.icon = HUD::IconId::Shout;
			info.categoryTag = "Shout";
			info.cooldownRem = a_rem;
			info.cooldownMax = std::max(1.0f, a_max);
			PopulateFormSourceMeta(sh, info);
			WantSprite(sh, info);
		} else if (auto* pwr = a_player->GetActorRuntimeData().selectedPower; pwr) {
			info.valid = true;
			info.isShout = true;
			info.name = FormUtils::GetDisplayName(pwr);
			info.icon = HUD::IconId::Power;
			info.categoryTag = "Power";
			info.cooldownRem = a_rem;
			info.cooldownMax = std::max(1.0f, a_max);
			PopulateFormSourceMeta(pwr, info);
			WantSprite(pwr, info);
		}
		return info;
	}

	EquippedSlotInfo GameTelemetry::InspectAmmoSlot(RE::PlayerCharacter* a_player)
	{
		EquippedSlotInfo info;
		if (!a_player) return info;
		auto* ammo = a_player->GetCurrentAmmo();
		if (!ammo) return info;

		info.valid = true;
		info.isAmmo = true;
		info.name = FormUtils::GetDisplayName(ammo);
		info.icon = HUD::IconId::Ammo;
		info.categoryTag = ammo->IsBolt() ? "Bolt" : "Arrow";
		info.damage = ammo->GetRuntimeData().data.damage;
		info.ammoCount = std::max(0, a_player->GetItemCount(ammo));
		PopulateFormSourceMeta(ammo, info);
		WantSprite(ammo, info);
		return info;
	}

	void GameTelemetry::CollectOnMainThread(const HUD::HudPreset& a_preset, bool a_editorOpen)
	{
		const int backIdx = 1 - frontIdx_.load(std::memory_order_acquire);
		HudTelemetrySnapshot& snap = buffers_[backIdx];

		snap.inGame = false;
		snap.targetValid = false;
		snap.targetFormId = 0;

		const std::uint32_t bits = openMenuBits_.load(std::memory_order_acquire);
		auto* ui = RE::UI::GetSingleton();
		const bool pausedByUi = ui ? ui->GameIsPaused() : false;

		snap.isInDialogue = (bits & kBitDialogue) != 0;
		snap.isPaused = pausedByUi || ((bits & kMaskBlockingUi) != 0);
		snap.hideForMenu = snap.isInDialogue || snap.isPaused || ((bits & kMaskBlockingUi) != 0);
		// the console's "tm" (and a mod that turns the interface off the same way) hides the game's menus: ours too
		snap.interfaceHidden = ui && !ui->IsShowingMenus();
		if (snap.interfaceHidden) snap.hideForMenu = true;

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || ((bits & kMaskInLoadingOrMain) != 0)) {
			frontIdx_.store(backIdx, std::memory_order_release);
			return;
		}

		Utils::SafeStage("Telemetry.Collect", player->GetFormID(), [&]() {
			snap.inGame = true;
			snap.playerLevel = player->GetLevel();
			snap.isInCombat = player->IsInCombat();
			snap.isSneaking = player->IsSneaking();
			snap.isOnMount = player->IsOnMount();

			if (const auto* st = player->AsActorState(); st) {
				snap.isWeaponDrawn = st->IsWeaponDrawn();
				snap.isSwimming = st->IsSwimming();
				snap.isSprinting = st->IsSprinting();
			}

			const auto& art = player->GetActorRuntimeData();
			snap.isUnderwater = art.boolFlags.all(RE::Actor::BOOL_FLAGS::kUnderwater);
			if (snap.isUnderwater) {
				static float s_breathMax = -1.0f;
				if (s_breathMax <= 0.0f) {
					s_breathMax = 20.0f;
					if (auto* gs = RE::GameSettingCollection::GetSingleton(); gs) {
						if (const auto* s = gs->GetSetting("fActorSwimBreathBase"); s) {
							s_breathMax = std::max(4.0f, s->GetFloat());
						}
					}
				}
				snap.oxygenPct = std::clamp(1.0f - (art.underWaterTimer / s_breathMax), 0.0f, 1.0f);
			} else {
				snap.oxygenPct = 1.0f;
			}

			if (const auto* av = player->AsActorValueOwner(); av) {
				snap.hpCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kHealth));
				snap.mpCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kMagicka));
				snap.spCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kStamina));
			}
			snap.hpMax = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kHealth));
			snap.mpMax = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kMagicka));
			snap.spMax = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kStamina));

			snap.shoutRem = std::max(0.0f, player->GetVoiceRecoveryTime());
			if (snap.shoutRem > 0.05f) {
				peakShoutCooldown_ = std::max(peakShoutCooldown_, snap.shoutRem);
			} else {
				peakShoutCooldown_ = 1.0f;
			}
			snap.shoutMax = peakShoutCooldown_;

			constexpr float kRadToDeg = 57.2957795f;
			float deg = std::fmod(Utils::CameraHeadingRad(player) * kRadToDeg, 360.0f);
			if (deg < 0.0f) deg += 360.0f;
			snap.headingDeg = deg;

			// Crosshair & combat target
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
			// a lock-on mod's target (told to TrueHUD) comes before the crosshair
			if (auto* locked = TrueHudBridge::GetSingleton()->LockedTarget(); locked && locked != player) targetActor = locked;
			if (!targetActor || targetActor == player) {
				if (const auto combatH = art.currentCombatTarget; combatH) {
					if (const auto refPtr = combatH.get(); refPtr) targetActor = refPtr.get();
				}
			}

			if (targetActor && targetActor != player && !targetActor->IsDead()) {
				snap.targetValid = true;
				snap.targetFormId = targetActor->GetFormID();
				snap.targetName = FormUtils::GetDisplayName(targetActor);
				snap.targetLevel = targetActor->GetLevel();
				if (const auto* tav = targetActor->AsActorValueOwner(); tav) {
					snap.targetHpCur = std::max(0.0f, tav->GetActorValue(RE::ActorValue::kHealth));
				}
				snap.targetHpMax = std::max(1.0f, targetActor->GetActorValueMax(RE::ActorValue::kHealth));
				snap.targetHostile = targetActor->IsHostileToActor(player);
				snap.targetIsBoss = snap.targetHostile && CombatTracker::IsBoss(targetActor);
			}

			// The periodic parts take turns: each on frames of its own, not all on the same one. The first time
			// all of them run at once.
			const std::uint64_t tick = tickCounter_++;
			const auto due = [tick](std::uint64_t a_every, std::uint64_t a_at) { return tick == 0 || tick % a_every == a_at; };

			// Stealth detection level (every 4 ticks when sneaking)
			if (!snap.isSneaking) {
				cachedStealthLevel_ = 0.0f;
			} else if (due(4, 1)) {
				std::uint32_t losCount = 0;
				float det = snap.isInCombat ? 95.0f : 10.0f;
				if (auto* pl = RE::ProcessLists::GetSingleton(); pl) {
					const auto rawDet = pl->RequestHighestDetectionLevelAgainstActor(player, losCount);
					det = std::clamp(static_cast<float>(rawDet), 0.0f, 100.0f);
				}
				cachedStealthLevel_ = det;
			}
			snap.stealthLevel = cachedStealthLevel_;

			// Mid-rate inspection (~every 6 ticks): gear, effects, dynamic custom bindings
			if (due(6, 0)) {
				cachedLeft_ = InspectHandSlot(player, true);
				cachedRight_ = InspectHandSlot(player, false);
				cachedShout_ = InspectShoutSlot(player, snap.shoutRem, snap.shoutMax);
				cachedAmmo_ = InspectAmmoSlot(player);
			}
			if (due(6, 2)) {
				cachedEffects_.clear();
				if (auto* mt = player->AsMagicTarget(); mt) {
					if (auto* list = mt->GetActiveEffectList(); list) {
						for (auto* ae : *list) {
							if (!ae || ae->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) {
								continue;
							}
							const auto* base = ae->GetBaseObject();
							if (!base) continue;
							if (ae->duration <= 0.1f) {
								// a survival need's stage: constant to the game, shown with the time to its next stage
								const auto* file = base->GetFile(0);
								if (!file) continue;
								auto* needs = SurvivalNeeds::GetSingleton();
								if (!needs->Tracks(file->GetFilename(), base->GetLocalFormID())) continue;
								ActiveEffectInfo info{ FormUtils::GetDisplayName(base), 0.0f, 0.0f, std::abs(ae->magnitude), base->IsDetrimental(), HUD::ClassifyEffectIcon(base) };
								info.timerText = needs->TimerText(file->GetFilename(), base->GetLocalFormID(), true);
								cachedEffects_.push_back(std::move(info));
								continue;
							}
							// what the game itself never lists (script / cloak helpers): they pushed real ones past the cap
							if (base->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kHideInUI)) continue;
							const float rem = std::max(0.0f, ae->duration - ae->elapsedSeconds);
							if (rem <= 0.05f) continue;
							cachedEffects_.push_back({
								FormUtils::GetDisplayName(base),
								rem,
								ae->duration,
								std::abs(ae->magnitude),
								base->IsDetrimental(),
								HUD::ClassifyEffectIcon(base)
							});
						}
						std::ranges::sort(cachedEffects_, [](const ActiveEffectInfo& a, const ActiveEffectInfo& b) {
							return a.remainingSec < b.remainingSec;
						});
						if (cachedEffects_.size() > 16) cachedEffects_.resize(16);
					}
				}
			}

			// Slow-rate inspection (~every 20 ticks): gold, carry, location, calendar, XP, armor/warmth/souls
			if (due(20, 3)) {
				cachedGold_ = player->GetGoldAmount();
				if (const auto* av = player->AsActorValueOwner(); av) {
					cachedCarryCur_ = std::max(0.0f, av->GetActorValue(RE::ActorValue::kInventoryWeight));
					cachedArmor_ = std::max(0.0f, av->GetActorValue(RE::ActorValue::kDamageResist));
					cachedDragonSouls_ = static_cast<std::int32_t>(std::max(0.0f, av->GetActorValue(RE::ActorValue::kDragonSouls)));
				}
				cachedCarryMax_ = std::max(1.0f, player->GetActorValueMax(RE::ActorValue::kCarryWeight));
				cachedWarmth_ = std::max(0.0f, player->GetWarmthRating());

				if (const auto* skills = player->GetInfoRuntimeData().skills; skills && skills->data) {
					cachedXpCur_ = std::max(0.0f, skills->data->xp);
					cachedXpMax_ = std::max(1.0f, skills->data->levelThreshold);
				}
			}
			if (due(20, 13)) {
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
					cachedTime_ = UI::Clock::Time(static_cast<float>(tm.tm_hour) + (static_cast<float>(tm.tm_min) + 0.5f) / 60.0f);
					cachedDate_ = std::format("{}, {} {} 4E {}",
						cal->GetDayName(),
						static_cast<int>(cal->GetDay()),
						cal->GetMonthName(),
						cal->GetYear());
				}
			}

			snap.goldAmount = cachedGold_;
			snap.carryCur = cachedCarryCur_;
			snap.carryMax = cachedCarryMax_;
			snap.armorRating = cachedArmor_;
			snap.warmthRating = cachedWarmth_;
			snap.dragonSouls = cachedDragonSouls_;
			snap.xpCur = cachedXpCur_;
			snap.xpMax = cachedXpMax_;
			snap.locationName = cachedLocation_;
			snap.gameTimeStr = cachedTime_;
			snap.gameDateStr = cachedDate_;
			snap.leftHand = cachedLeft_;
			snap.rightHand = cachedRight_;
			snap.shoutSlot = cachedShout_;
			snap.ammoSlot = cachedAmmo_;
			snap.leftHand.cooldownRem = 0.0f;  // was the shout's cooldown (typo)
			snap.shoutSlot.cooldownRem = snap.shoutRem;
			snap.shoutSlot.cooldownMax = snap.shoutMax;

			snap.leftHandName = cachedLeft_.name;
			snap.rightHandName = cachedRight_.name;
			snap.shoutName = cachedShout_.name;
			snap.activeEffects = cachedEffects_;

			// Evaluate dynamic bindings for active data-bound widgets on mid-rate tick (every 6 frames)
			if (due(6, 4)) {
				cachedBindings_.clear();
				auto* dbp = DataBindingProvider::GetSingleton();
				for (const auto& w : a_preset.widgets) {
					if (!w.enabled) continue;
					if (w.kind == HUD::WidgetKind::CustomGlobalBar ||
						w.kind == HUD::WidgetKind::ActorValueBar ||
						w.kind == HUD::WidgetKind::SurvivalBar ||
						w.kind == HUD::WidgetKind::WeaponChargeBar) {
						cachedBindings_.emplace(w.id, dbp->EvaluateBinding(player, w.dataBinding, snap));
					}
				}
			}
			snap.widgetBindings = cachedBindings_;

			// Evaluate Boolean Condition Groups (every tick while Studio is open for live UI feedback, else every 4 ticks)
			if (a_editorOpen || due(4, 3)) {
				cachedConditions_.clear();
				auto*       ce = ConditionEvaluator::GetSingleton();
				const bool  hasBoss = CombatTracker::GetSingleton()->HasBossFast();
				const bool  hasComp = CombatTracker::GetSingleton()->HasCompanionsFast();
				for (const auto& w : a_preset.widgets) {
					if (!w.enabled && !a_editorOpen) continue;
					if (w.visibility.conditions.enabled && !w.visibility.conditions.clauses.empty()) {
						cachedConditions_.emplace(w.id,
							ce->EvaluateGroup(player, w.visibility.conditions, snap, hasBoss, hasComp));
					}
				}
			}
			snap.widgetConditions = cachedConditions_;
		});

		frontIdx_.store(backIdx, std::memory_order_release);
	}
}
