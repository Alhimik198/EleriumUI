#include "Game/CombatTracker.h"
#include "Utils/FormUtils.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		thread_local int s_damageHookDepth = 0;

		std::int64_t NowSteadyMs() noexcept
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		RE::NiPoint3 ComputeActorHeadWorldPos(RE::Actor* a_actor, float a_extraZ)
		{
			if (!a_actor) return {};
			if (a_actor->Is3DLoaded()) {
				if (auto* head = a_actor->GetNodeByName("NPC Head [Head]"); head) {
					return RE::NiPoint3(head->world.translate.x, head->world.translate.y, head->world.translate.z + a_extraZ);
				}
			}
			const auto p = a_actor->GetPosition();
			const float h = std::max(60.0f, a_actor->GetHeight());
			return RE::NiPoint3(p.x, p.y, p.z + h + a_extraZ);
		}

		RE::NiPoint3 ComputeActorTorsoWorldPos(RE::Actor* a_actor)
		{
			if (!a_actor) return {};
			const auto p = a_actor->GetPosition();
			const float h = std::max(40.0f, a_actor->GetHeight());
			return RE::NiPoint3(p.x, p.y, p.z + h * 0.68f);
		}

	}

	// Who gets the boss bar: a dragon, the actor a dungeon marks as its boss, a named enemy of its own.
	// Not by level (a guard is far above a new character) and not a townsperson: whoever a hold's
	// crimes are reported to is no boss, however unique or essential.
	// By the keyword itself, on the actor, its race or its base: RE's IsDragon() asks the game's list of default
	// objects for it, and with it a dragon got no boss bar on 1.6.1170.
	bool CombatTracker::IsDragon(RE::Actor* a_actor)
	{
		if (!a_actor) return false;
		static RE::BGSKeyword* const keyword = []() {
			auto* k = RE::TESForm::LookupByID<RE::BGSKeyword>(0x00035D59);  // Skyrim.esm: ActorTypeDragon
			if (!k || k->formEditorID != "ActorTypeDragon"sv) {
				if (auto* named = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("ActorTypeDragon")) k = named;
			}
			if (!k) logger::warn("[CombatTracker] no keyword ActorTypeDragon: dragons get no boss bar.");
			return k;
		}();
		if (!keyword) return false;
		const auto* race = a_actor->GetRace();
		const auto* npc = a_actor->GetActorBase();
		return (race && race->HasKeyword(keyword)) || (npc && npc->HasKeyword(keyword)) || a_actor->HasKeyword(keyword);
	}

	const char* CombatTracker::BossBecause(RE::Actor* a_actor)
	{
		if (!a_actor) return nullptr;
		if (IsDragon(a_actor)) return "a dragon";
		constexpr RE::FormID kBossRefType = 0x000130F7;  // Skyrim.esm: LocationRefType "Boss"
		if (const auto* x = a_actor->extraList.GetByType<RE::ExtraLocationRefType>(); x && x->locRefType && x->locRefType->GetFormID() == kBossRefType) return "the boss of its place";
		const auto* npc = a_actor->GetActorBase();
		return npc && npc->IsUnique() && !a_actor->GetCrimeFaction() && !a_actor->IsPlayerTeammate() ? "a named enemy" : nullptr;
	}

	CombatTracker* CombatTracker::GetSingleton()
	{
		static CombatTracker instance;
		return &instance;
	}

	namespace
	{
		struct DepthGuard
		{
			int prev;
			DepthGuard() : prev(s_damageHookDepth) { ++s_damageHookDepth; }
			~DepthGuard() { --s_damageHookDepth; }
		};
	}

	void CombatTracker::CharacterDamageHook::thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage)
	{
		const DepthGuard guard;
		// what the health really lost, not what was asked: a block, a parry or a mod (Valhalla Combat) may
		// change or cancel the damage before it lands
		auto* av = a_this ? a_this->AsActorValueOwner() : nullptr;
		const float before = av ? av->GetActorValue(RE::ActorValue::kHealth) : 0.0f;
		if (orig.address() != 0) {
			orig(a_this, a_attacker, a_damage);
		}
		if (guard.prev == 0) {
			const float lost = av ? before - av->GetActorValue(RE::ActorValue::kHealth) : -a_damage;  // the engine passes -damage
			GetSingleton()->OnHealthDamageInternal(a_this, a_attacker, std::isfinite(lost) ? lost : -a_damage);
		}
	}

	void CombatTracker::PlayerDamageHook::thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage)
	{
		const DepthGuard guard;
		// what the health really lost, not what was asked: a block, a parry or a mod (Valhalla Combat) may
		// change or cancel the damage before it lands
		auto* av = a_this ? a_this->AsActorValueOwner() : nullptr;
		const float before = av ? av->GetActorValue(RE::ActorValue::kHealth) : 0.0f;
		if (orig.address() != 0) {
			orig(a_this, a_attacker, a_damage);
		}
		if (guard.prev == 0) {
			const float lost = av ? before - av->GetActorValue(RE::ActorValue::kHealth) : -a_damage;  // the engine passes -damage
			GetSingleton()->OnHealthDamageInternal(a_this, a_attacker, std::isfinite(lost) ? lost : -a_damage);
		}
	}

	void CombatTracker::Install()
	{
		if (installed_) return;

		Utils::SafeStage("CombatTracker.InstallHooks", 0, [&]() {
			if (REL::Module::IsVR()) {
				// 0x104 is HandleHealthDamage in SE / AE; VR's vtable is laid out differently
				logger::warn("[CombatTracker] VR: the damage hook is left out (floating damage from the game's own hits off).");
			} else {
			REL::Relocation<std::uintptr_t> charVt{ RE::Character::VTABLE[0] };
			CharacterDamageHook::orig = charVt.write_vfunc(0x104, CharacterDamageHook::thunk);

			REL::Relocation<std::uintptr_t> pcVt{ RE::PlayerCharacter::VTABLE[0] };
			PlayerDamageHook::orig = pcVt.write_vfunc(0x104, PlayerDamageHook::thunk);
			}

			if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton(); holder) {
				holder->AddEventSink<RE::TESHitEvent>(this);
				holder->AddEventSink<RE::TESContainerChangedEvent>(this);
			}
			installed_ = true;
			logger::info("[CombatTracker] Hooked Character/Player HandleHealthDamage (0x104) and TESHit/Container events.");
		});
	}

	void CombatTracker::ResetOnLoad()
	{
		{
			std::scoped_lock lk(pendingMutex_);
			pendingDamages_.clear();
			pendingLoots_.clear();
			recentGains_.clear();
			recentHits_.fill({});
			recentHitCursor_ = 0;
			pinnedBossFormId_ = 0;
			pinnedBossLabel_.clear();
		}
		{
			std::scoped_lock lk(stateMutex_);
			worldActors_.clear();
			companions_.clear();
			activeBoss_.reset();
			popups_.clear();
			notifications_.clear();
			hitMarker_ = {};
		}
		hasBossFast_.store(false, std::memory_order_release);
		hasCompanionsFast_.store(false, std::memory_order_release);
		losCache_.clear();
		lastHpMap_.clear();
	}

	DamageKind CombatTracker::ClassifyDamage(
		RE::FormID   a_targetId,
		RE::FormID   a_attackerId,
		bool         a_playerTarget,
		HUD::IconId& a_outIcon,
		bool&        a_outCrit)
	{
		a_outIcon = HUD::IconId::None;
		a_outCrit = false;

		if (a_playerTarget) {
			a_outIcon = HUD::IconId::Health;
			return DamageKind::PlayerTaken;
		}

		std::array<RecentHitRecord, 16> hits;  // a copy: nothing of the game's is called under the lock
		{
			std::scoped_lock lk(pendingMutex_);
			hits = recentHits_;
		}
		const auto now = NowSteadyMs();
		const RecentHitRecord* matched = nullptr;
		for (const auto& rec : hits) {
			if (rec.targetId == a_targetId && (now - rec.timeMs) <= 200) {
				if (!matched || rec.timeMs >= matched->timeMs) {
					matched = &rec;
				}
			}
		}
		if (!matched) {
			a_outIcon = HUD::IconId::Sword;
			return DamageKind::Physical;
		}

		const auto flags = static_cast<RE::TESHitEvent::Flag>(matched->flags);
		if ((matched->flags & static_cast<std::uint8_t>(RE::TESHitEvent::Flag::kSneakAttack)) != 0) {
			a_outIcon = HUD::IconId::Dagger;
			a_outCrit = true;
			return DamageKind::Sneak;
		}
		if ((matched->flags & static_cast<std::uint8_t>(RE::TESHitEvent::Flag::kHitBlocked)) != 0) {
			a_outIcon = HUD::IconId::Shield;
			return DamageKind::Blocked;
		}

		if (matched->sourceId != 0) {
			if (const auto* src = RE::TESForm::LookupByID(matched->sourceId); src) {
				a_outIcon = HUD::ClassifyFormIcon(src);
				if (const auto* magic = src->As<RE::MagicItem>(); magic) {
					if (magic->IsPoison()) {
						a_outIcon = HUD::IconId::Poison;
						return DamageKind::Poison;
					}
					if (const auto* eff = magic->GetCostliestEffectItem(); eff && eff->baseEffect) {
						const auto r = eff->baseEffect->data.resistVariable;
						if (r == RE::ActorValue::kResistFire) { a_outIcon = HUD::IconId::MagicFire; return DamageKind::Fire; }
						if (r == RE::ActorValue::kResistFrost) { a_outIcon = HUD::IconId::MagicFrost; return DamageKind::Frost; }
						if (r == RE::ActorValue::kResistShock) { a_outIcon = HUD::IconId::MagicShock; return DamageKind::Shock; }
						if (r == RE::ActorValue::kPoisonResist) { a_outIcon = HUD::IconId::Poison; return DamageKind::Poison; }
					}
					return DamageKind::Magic;
				}
				if (const auto* alch = src->As<RE::AlchemyItem>(); alch && alch->IsPoison()) {
					a_outIcon = HUD::IconId::Poison;
					return DamageKind::Poison;
				}
			}
		}

		if ((static_cast<std::uint8_t>(flags) & static_cast<std::uint8_t>(RE::TESHitEvent::Flag::kPowerAttack)) != 0) {
			a_outCrit = true;
			if (a_outIcon == HUD::IconId::None) a_outIcon = HUD::IconId::Sword;
			return DamageKind::PowerAttack;
		}
		(void)a_attackerId;
		return DamageKind::Physical;
	}

	void CombatTracker::OnHealthDamageInternal(RE::Actor* a_target, RE::Actor* a_attacker, float a_damage)
	{
		if (!a_target || !std::isfinite(a_damage) || a_damage < 0.1f) return;

		PendingDamageEvent ev;
		const bool         ok = Utils::SafeStage("CombatTracker.OnDamage", a_target->GetFormID(), [&]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			const RE::FormID targetId = a_target->GetFormID();
			const RE::FormID attackerId = a_attacker ? a_attacker->GetFormID() : 0;
			const bool       isPlayerTarget = (a_target == player);
			const bool       playerDealt = (player != nullptr) && (a_attacker == player || (a_attacker && a_attacker->IsPlayerTeammate()));

			float hpAfter = 1.0f;
			if (const auto* av = a_target->AsActorValueOwner(); av) {
				hpAfter = av->GetActorValue(RE::ActorValue::kHealth);
			}

			ev.worldPos = ComputeActorTorsoWorldPos(a_target);
			ev.targetId = targetId;
			ev.attackerId = attackerId;
			ev.amount = a_damage;
			ev.isPlayerTarget = isPlayerTarget;
			ev.playerDealt = playerDealt && !isPlayerTarget;
			ev.killed = (hpAfter <= 0.01f) || a_target->IsDead();

			ev.kind = ClassifyDamage(targetId, attackerId, isPlayerTarget, ev.icon, ev.isCrit);
		});
		if (!ok) return;
		std::scoped_lock lk(pendingMutex_);
		if (pendingDamages_.size() < 64) pendingDamages_.push_back(ev);
	}

	RE::BSEventNotifyControl CombatTracker::ProcessEvent(
		const RE::TESHitEvent*               a_event,
		RE::BSTEventSource<RE::TESHitEvent>*)
	{
		if (!a_event || !a_event->target) return RE::BSEventNotifyControl::kContinue;

		RecentHitRecord rec;
		rec.timeMs = NowSteadyMs();
		rec.targetId = a_event->target->GetFormID();
		rec.attackerId = a_event->cause ? a_event->cause->GetFormID() : 0;
		rec.sourceId = a_event->source;
		rec.flags = static_cast<std::uint8_t>(a_event->flags.get());

		std::scoped_lock lk(pendingMutex_);
		recentHits_[recentHitCursor_] = rec;
		recentHitCursor_ = (recentHitCursor_ + 1) % recentHits_.size();
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl CombatTracker::ProcessEvent(
		const RE::TESContainerChangedEvent*               a_event,
		RE::BSTEventSource<RE::TESContainerChangedEvent>*)
	{
		if (!a_event || a_event->newContainer != 0x00000014 || a_event->oldContainer == 0x00000014 || a_event->itemCount <= 0) {
			return RE::BSEventNotifyControl::kContinue;
		}
		auto* ui = RE::UI::GetSingleton();
		if (ui && (ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME))) {
			return RE::BSEventNotifyControl::kContinue;
		}
		const RE::TESForm* item = RE::TESForm::LookupByID(a_event->baseObj);
		if (!item) return RE::BSEventNotifyControl::kContinue;

		const std::string name = FormUtils::GetDisplayName(item);
		if (name.empty() || name.starts_with('<')) return RE::BSEventNotifyControl::kContinue;

		LootNotification ln;
		ln.text = name;
		ln.count = a_event->itemCount;
		ln.icon = HUD::ClassifyFormIcon(item);
		ln.formId = item->GetLocalFormID();
		if (const auto* f = item->GetFile(0); f) {
			ln.pluginName = std::string(f->GetFilename());
		}

		std::scoped_lock lk(pendingMutex_);
		const auto now = NowSteadyMs();
		std::erase_if(recentGains_, [&](const auto& g) { return now - g.first > 5000; });
		if (recentGains_.size() < 64) recentGains_.emplace_back(now, ln.text);
		QueueLine(std::move(ln), "pickup");
		return RE::BSEventNotifyControl::kContinue;
	}

	void CombatTracker::UpdateOnMainThread(
		float                     a_dt,
		const HUD::WorldHudConfig& a_cfg,
		RE::FormID                a_crosshairTargetId,
		bool                      a_inGame,
		bool                      a_paused,
		bool                      a_collectActors,
		bool                      a_collectCompanions,
		bool                      a_collectBoss)
	{
		if (!a_inGame) return;

		++tickCounter_;
		const float dt = a_paused ? 0.0f : std::clamp(a_dt, 0.0f, 0.05f);

		// 1. Drain pending damage & loot queues quickly
		std::vector<PendingDamageEvent> newDamages;
		std::vector<LootNotification>   newLoots;
		RE::FormID                      pinnedBossId = 0;
		std::string                     pinnedBossLbl;
		{
			std::scoped_lock lk(pendingMutex_);
			if (!pendingDamages_.empty()) newDamages.swap(pendingDamages_);
			if (!pendingLoots_.empty()) newLoots.swap(pendingLoots_);
			pinnedBossId = pinnedBossFormId_;
			pinnedBossLbl = pinnedBossLabel_;
		}

		// 1b. Resolve targetFormId coordinates for external damage events even when actor scanning is off
		if (!newDamages.empty()) {
			Utils::SafeStage("CombatTracker.ResolveExtDamage", 0, [&]() {
				for (auto& ev : newDamages) {
					if (ev.fromExternalApi && !ev.screenSpaceDemo && ev.targetId != 0 &&
						ev.worldPos.x == 0.0f && ev.worldPos.y == 0.0f && ev.worldPos.z == 0.0f) {
						if (auto* ta = RE::TESForm::LookupByID<RE::Actor>(ev.targetId); ta) {
							ev.worldPos = ComputeActorTorsoWorldPos(ta);
						}
					}
				}
			});
		}

		// 2. Scan ProcessLists high actors if any consumer needs them
		std::vector<WorldActorInfo>   scannedWorld;
		std::vector<CompanionInfo>    scannedCompanions;
		std::optional<WorldActorInfo> scannedBoss;

		const bool needScan = a_collectActors || a_collectCompanions || a_collectBoss;
		if (needScan) {
			Utils::SafeStage("CombatTracker.ScanActors", 0, [&]() {
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* pl = RE::ProcessLists::GetSingleton();
				if (!player || !pl) return;

				const auto  playerPos = player->GetPosition();
				const float maxD2 = a_cfg.enemyBars.maxDistance * a_cfg.enemyBars.maxDistance;
				float       bestBossScore = -1.0f;
				// two bosses at once: the one shown stays while it is one; aiming at the other brings that up, not sooner
				// than three seconds after the last change
				const RE::FormID shownBoss = activeBoss_ ? activeBoss_->formId : 0;
				// The game's crosshair takes no flying dragon: looked at for a moment counts as aimed at (about 7 degrees).
				RE::FormID lookedAt = 0;
				float      nearest = 0.9925f;
				const auto now = std::chrono::steady_clock::now();
				const bool looked = lookedAt_ != 0 && now - lookedSince_ > std::chrono::milliseconds(600);
				auto*       camera = RE::Main::WorldRootCamera();
				// forward: the depth row of the matrix the bars over heads are placed by
				RE::NiPoint3 forward;
				if (camera) {
					const auto& row = camera->GetRuntimeData().worldToCam[3];
					forward = { row[0], row[1], row[2] };
					if (const float len = forward.Length(); len > 1.0e-4f) forward /= len;
					else camera = nullptr;
				}
				const bool settled = now - bossSince_ > std::chrono::seconds(3);

				if (a_collectBoss && pinnedBossId != 0) {
					if (auto* pa = RE::TESForm::LookupByID<RE::Actor>(pinnedBossId); pa && !pa->IsDisabled() && !pa->IsDead()) {
						if (const auto* pav = pa->AsActorValueOwner(); pav) {
							WorldActorInfo b;
							b.formId = pinnedBossId;
							b.name = pinnedBossLbl.empty() ? FormUtils::GetDisplayName(pa) : pinnedBossLbl;
							b.level = pa->GetLevel();
							b.hpCur = std::max(0.0f, pav->GetActorValue(RE::ActorValue::kHealth));
							b.hpMax = std::max(1.0f, pa->GetActorValueMax(RE::ActorValue::kHealth));
							b.isHostile = pa->IsHostileToActor(player);
							b.isInCombat = pa->IsInCombat();
							b.isBoss = true;
							b.isCrosshairTarget = (pinnedBossId == a_crosshairTargetId);
							b.distance = playerPos.GetDistance(pa->GetPosition());
							scannedBoss = std::move(b);
							bestBossScore = 1.0e9f;
						}
					}
				}

				for (const auto& handle : pl->highActorHandles) {
					const auto actorPtr = handle.get();
					RE::Actor* actor = actorPtr.get();
					if (!actor || actor == player || actor->IsDisabled() || actor->IsDead()) continue;
					// Not drawn (e.g. hidden by DeathX in the spirit world): no bars or markers either.
					if (auto* root = actor->Get3D(); root && root->GetAppCulled()) continue;

					const bool isTeammate = actor->IsPlayerTeammate();
					const bool isSummon = actor->IsSummonedByPlayer();
					const bool isHostile = actor->IsHostileToActor(player);
					const bool isInCombat = actor->IsInCombat();
					const bool isBoss = isHostile && IsBoss(actor);
					const RE::FormID formId = actor->GetFormID();
					const bool isCrosshair = (formId == a_crosshairTargetId);

					const auto* av = actor->AsActorValueOwner();
					if (!av) continue;
					const float hpCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kHealth));
					const float hpMax = std::max(1.0f, actor->GetActorValueMax(RE::ActorValue::kHealth));

					// Detect healing delta on tracked combat actors
					if (a_cfg.floatingDamage.enabled && a_cfg.floatingDamage.showHealing) {
						if (const auto it = lastHpMap_.find(formId); it != lastHpMap_.end()) {
							const float diff = hpCur - it->second;
							if (diff >= 3.0f && (isInCombat || isTeammate)) {
								newDamages.push_back({
									ComputeActorTorsoWorldPos(actor),
									formId, formId, diff,
									DamageKind::Heal, HUD::IconId::MagicRestore,
									false, false, false, false
								});
							}
							it->second = hpCur;
						} else if (isInCombat || isTeammate) {
							lastHpMap_[formId] = hpCur;
						}
					}

					if (a_collectCompanions && (isTeammate || isSummon)) {
						CompanionInfo ci;
						ci.formId = formId;
						ci.name = FormUtils::GetDisplayName(actor);
						ci.level = actor->GetLevel();
						ci.hpCur = hpCur;
						ci.hpMax = hpMax;
						ci.mpCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kMagicka));
						ci.mpMax = std::max(1.0f, actor->GetActorValueMax(RE::ActorValue::kMagicka));
						ci.isSummon = isSummon;
						ci.isInCombat = isInCombat;
						scannedCompanions.push_back(std::move(ci));
					}

					const float dx = actor->GetPositionX() - playerPos.x;
					const float dy = actor->GetPositionY() - playerPos.y;
					const float dz = actor->GetPositionZ() - playerPos.z;
					const float d2 = dx * dx + dy * dy + dz * dz;

					if (a_collectBoss && isBoss && isHostile && isInCombat && d2 < (formId == shownBoss ? 7000.0f * 7000.0f : 6000.0f * 6000.0f)) {  // some slack: a dragon circles
						if (camera) {
							auto        to = ComputeActorTorsoWorldPos(actor) - camera->world.translate;
							const float len = to.Length();
							const float c = len > 1.0f ? to.Dot(forward) / len : 0.0f;
							if (c > nearest) {
								nearest = c;
								lookedAt = formId;
							}
						}
						const float score = (hpMax * 0.01f) + (isCrosshair || (looked && formId == lookedAt_) ? 5000.0f : 0.0f) + (IsDragon(actor) ? 1000.0f : 0.0f) + (formId == shownBoss ? (settled ? 3000.0f : 1.0e6f) : 0.0f);
						if (score > bestBossScore) {
							bestBossScore = score;
							WorldActorInfo b;
							b.formId = formId;
							b.name = FormUtils::GetDisplayName(actor);
							b.level = actor->GetLevel();
							b.hpCur = hpCur;
							b.hpMax = hpMax;
							b.isHostile = true;
							b.isInCombat = true;
							b.isBoss = true;
							b.isCrosshairTarget = isCrosshair;
							b.distance = std::sqrt(d2);
							scannedBoss = std::move(b);
						}
					}

					if (!a_collectActors || !a_cfg.enemyBars.enabled || d2 > maxD2) continue;

					// Role filtering
					const bool damaged = hpCur < hpMax - 0.5f;
					if (isTeammate || isSummon) {
						if (!a_cfg.enemyBars.showAllies) continue;
						if (a_cfg.enemyBars.onlyInCombatOrDamaged && !isInCombat && !damaged && !isCrosshair) continue;
					} else if (isHostile) {
						if (!a_cfg.enemyBars.showHostiles) continue;
						if (a_cfg.enemyBars.onlyInCombatOrDamaged && !isInCombat && !damaged && !(a_cfg.enemyBars.showCrosshairTarget && isCrosshair)) {
							continue;
						}
					} else {
						if (!a_cfg.enemyBars.showNeutrals && !(a_cfg.enemyBars.showCrosshairTarget && isCrosshair)) continue;
					}

					// Throttled line-of-sight check (every 6 ticks per actor)
					bool hasLos = true;
					if (a_cfg.enemyBars.losCheck && !isCrosshair && !isTeammate) {
						auto& losSlot = losCache_[formId];
						if (losSlot.tick == 0 || tickCounter_ >= losSlot.tick) {
							bool dummy = false;
							losSlot.hasLos = player->HasLineOfSight(actor, dummy);
							// next in 6 ticks; the first time sooner, by the form: actors met together do not
							// all look on the same frame ever after
							losSlot.tick = tickCounter_ + (losSlot.tick == 0 ? 1 + formId % 6 : 6);
						}
						hasLos = losSlot.hasLos;
						if (!hasLos) continue;
					}

					WorldActorInfo wi;
					wi.formId = formId;
					wi.name = FormUtils::GetDisplayName(actor);
					wi.level = actor->GetLevel();
					wi.hpCur = hpCur;
					wi.hpMax = hpMax;
					if (a_cfg.enemyBars.showSubBars) {
						wi.mpCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kMagicka));
						wi.mpMax = std::max(1.0f, actor->GetActorValueMax(RE::ActorValue::kMagicka));
						wi.spCur = std::max(0.0f, av->GetActorValue(RE::ActorValue::kStamina));
						wi.spMax = std::max(1.0f, actor->GetActorValueMax(RE::ActorValue::kStamina));
					}
					wi.headWorldPos = ComputeActorHeadWorldPos(actor, a_cfg.enemyBars.verticalOffset);
					wi.distance = std::sqrt(d2);
					wi.isHostile = isHostile;
					wi.isTeammate = isTeammate;
					wi.isSummon = isSummon;
					wi.isInCombat = isInCombat;
					wi.isBoss = isBoss;
					wi.isCrosshairTarget = isCrosshair;
					wi.hasLos = hasLos;
					scannedWorld.push_back(std::move(wi));
				}
				if (lookedAt != lookedAt_) {
					lookedAt_ = lookedAt;
					lookedSince_ = now;
				}

				if (scannedWorld.size() > static_cast<std::size_t>(a_cfg.enemyBars.maxBars)) {
					std::ranges::sort(scannedWorld, [](const WorldActorInfo& a, const WorldActorInfo& b) {
						if (a.isCrosshairTarget != b.isCrosshairTarget) return a.isCrosshairTarget > b.isCrosshairTarget;
						return a.distance < b.distance;
					});
					scannedWorld.resize(static_cast<std::size_t>(a_cfg.enemyBars.maxBars));
				}

				if ((tickCounter_ % 180) == 0 && lastHpMap_.size() > 128) {
					lastHpMap_.clear();
				}
				if ((tickCounter_ % 300) == 0 && losCache_.size() > 128) {
					losCache_.clear();
				}
			});
		}

		// 3. Step popup & hitmarker & notification animations
		std::scoped_lock lk(stateMutex_);
		if (needScan) {
			worldActors_ = std::move(scannedWorld);
			companions_ = std::move(scannedCompanions);
			if (scannedBoss && (!activeBoss_ || activeBoss_->formId != scannedBoss->formId)) bossSince_ = std::chrono::steady_clock::now();
			activeBoss_ = std::move(scannedBoss);
			hasBossFast_.store(activeBoss_.has_value(), std::memory_order_release);
			if (static RE::FormID s_last = 0; activeBoss_ && activeBoss_->formId != s_last) {
				s_last = activeBoss_->formId;
				const char* why = BossBecause(RE::TESForm::LookupByID<RE::Actor>(s_last));
				logger::info("[CombatTracker] the boss bar shows '{}' ({:08X}): {}.", activeBoss_->name, s_last, why ? why : "asked for by a mod");
			}
			hasCompanionsFast_.store(!companions_.empty(), std::memory_order_release);
		}

		auto nextRandFloat = [&]() -> float {
			rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
			return static_cast<float>((rngSeed_ >> 8) & 0xFFFFu) / 65535.0f;
		};

		for (const auto& ev : newDamages) {
			if (ev.playerDealt && a_cfg.hitMarker.enabled) {
				hitMarker_.totalSec = a_cfg.hitMarker.durationSec;
				hitMarker_.remainingSec = a_cfg.hitMarker.durationSec;
				hitMarker_.isCrit = ev.isCrit;
				hitMarker_.isKill = ev.killed;
			}
			if (!a_cfg.floatingDamage.enabled) continue;
			if (!ev.fromExternalApi && ev.kind != DamageKind::Heal) {
				if (ev.isPlayerTarget && !a_cfg.floatingDamage.showPlayerTaken) continue;
				if (!ev.isPlayerTarget && ev.playerDealt && !a_cfg.floatingDamage.showPlayerDealt) continue;
				if (!ev.isPlayerTarget && !ev.playerDealt && !a_cfg.floatingDamage.showNpcVsNpc) continue;
				if (ev.kind == DamageKind::Blocked && !a_cfg.floatingDamage.showBlocked) continue;
			}

			// Optional DoT / rapid hit aggregation
			bool merged = false;
			if (a_cfg.floatingDamage.aggregateDotSec > 0.02f) {
				for (auto& existing : popups_) {
					if (!existing.screenSpaceDemo &&
						existing.targetId == ev.targetId &&
						existing.kind == ev.kind &&
						existing.ageSec <= a_cfg.floatingDamage.aggregateDotSec) {
						existing.amount += ev.amount;
						existing.ageSec *= 0.4f;
						merged = true;
						break;
					}
				}
			}
			if (merged) continue;

			if (popups_.size() >= 48) {
				popups_.erase(popups_.begin());
			}
			FloatingDamagePopup p;
			p.worldPos = ev.worldPos;
			p.targetId = ev.targetId;
			p.amount = ev.amount;
			p.kind = ev.kind;
			p.icon = ev.icon;
			p.durationSec = a_cfg.floatingDamage.durationSec;
			p.isCrit = ev.isCrit;
			p.isPlayerTarget = ev.isPlayerTarget;
			p.screenSpaceDemo = ev.screenSpaceDemo;
			p.velX = (nextRandFloat() - 0.5f) * 2.0f * a_cfg.floatingDamage.spreadX;
			p.velY = a_cfg.floatingDamage.initialSpeedY * (0.85f + 0.30f * nextRandFloat());
			p.offsetX = (nextRandFloat() - 0.5f) * 14.0f;
			p.offsetY = -12.0f;
			popups_.push_back(p);
		}

		for (auto it = popups_.begin(); it != popups_.end();) {
			it->ageSec += dt;
			it->velY += a_cfg.floatingDamage.arcGravity * dt;
			it->offsetX += it->velX * dt;
			it->offsetY += it->velY * dt;
			if (it->ageSec >= it->durationSec) {
				it = popups_.erase(it);
			} else {
				++it;
			}
		}

		if (hitMarker_.remainingSec > 0.0f) {
			hitMarker_.remainingSec = std::max(0.0f, hitMarker_.remainingSec - dt);
		}

		for (auto& ln : newLoots) {
			bool coalesced = false;
			for (auto& ex : notifications_) {
				if (ex.ageSec < 1.5f && ex.text == ln.text && ex.formId == ln.formId) {
					ex.count += ln.count;
					ex.ageSec = 0.0f;
					coalesced = true;
					break;
				}
			}
			if (!coalesced) {
				notifications_.insert(notifications_.begin(), std::move(ln));
				if (notifications_.size() > 8) notifications_.resize(8);
			}
		}
		for (auto it = notifications_.begin(); it != notifications_.end();) {
			it->ageSec += dt;
			if (it->ageSec >= it->durationSec) {
				it = notifications_.erase(it);
			} else {
				++it;
			}
		}
	}

	void CombatTracker::SpawnPreviewDamageBurst()
	{
		std::scoped_lock lk(stateMutex_);
		const struct Sample { float amt; DamageKind kind; HUD::IconId icon; float vx; float vy; bool crit; } kSamples[] = {
			{ 148.0f, DamageKind::Physical,    HUD::IconId::Sword,       -32.0f, -125.0f, false },
			{ 385.0f, DamageKind::Crit,        HUD::IconId::Dagger,       28.0f, -155.0f, true  },
			{ 92.0f,  DamageKind::Fire,        HUD::IconId::MagicFire,    48.0f, -105.0f, false },
			{ 64.0f,  DamageKind::Frost,       HUD::IconId::MagicFrost,  -55.0f, -110.0f, false },
			{ 45.0f,  DamageKind::Heal,        HUD::IconId::MagicRestore,  0.0f,  -85.0f, false }
		};
		for (const auto& s : kSamples) {
			FloatingDamagePopup p;
			p.amount = s.amt;
			p.kind = s.kind;
			p.icon = s.icon;
			p.velX = s.vx;
			p.velY = s.vy;
			p.durationSec = 1.5f;
			p.isCrit = s.crit;
			p.screenSpaceDemo = true;
			popups_.push_back(p);
		}
		hitMarker_ = { 0.22f, 0.22f, true, false };
	}

	void CombatTracker::PushExternalNotification(
		std::string  a_text,
		std::int32_t a_count,
		HUD::IconId  a_icon,
		float        a_durationSec)
	{
		if (a_text.empty()) return;
		LootNotification ln;
		ln.text = std::move(a_text);
		ln.count = std::max<std::int32_t>(1, a_count);
		ln.icon = a_icon;
		ln.durationSec = std::clamp(a_durationSec, 0.5f, 30.0f);

		std::scoped_lock lk(pendingMutex_);
		QueueLine(std::move(ln), "plugin");
	}

	bool CombatTracker::QueueLine(LootNotification a_line, const char* a_source, const char* a_dropped)
	{
		if (!a_dropped && pendingLoots_.size() >= 24) a_dropped = "too many were waiting";
		feedLog_.push_back({ NowSteadyMs(), a_source, a_line.text, a_line.count, a_line.durationSec, a_dropped });
		if (feedLog_.size() > 100) feedLog_.pop_front();
		if (a_dropped) return false;
		pendingLoots_.push_back(std::move(a_line));
		return true;
	}

	std::vector<FeedLine> CombatTracker::GetFeedLog() const
	{
		std::scoped_lock lk(pendingMutex_);
		return { feedLog_.begin(), feedLog_.end() };
	}

	bool CombatTracker::PushMessage(std::string a_text, float a_durationSec, std::optional<ImVec4> a_color)
	{
		LootNotification ln;
		ln.text = std::move(a_text);
		ln.icon = HUD::IconId::None;
		ln.durationSec = a_durationSec;
		ln.message = ln.whole = true;
		ln.color = a_color;

		std::scoped_lock lk(pendingMutex_);
		return QueueLine(std::move(ln), "script");
	}

	void CombatTracker::PushGameMessage(std::string_view a_text, std::string_view a_added)
	{
		std::string text(a_text);
		if (text.starts_with('$')) {
			if (std::string t; SKSE::Translation::Translate(text, t) && !t.empty()) text = std::move(t);
		}
		// the movie's field takes HTML; here only the words are wanted
		std::string plain = FormUtils::TruncateUtf8(FormUtils::PlainText(text, false), 400);
		if (plain.empty()) return;

		const std::string added = FormUtils::Trim(a_added);
		LootNotification ln;
		ln.icon = HUD::IconId::None;
		ln.message = true;
		ln.durationSec = std::clamp(3.5f + static_cast<float>(plain.size()) * 0.03f, 4.5f, 10.0f);

		std::scoped_lock lk(pendingMutex_);
		const auto now = NowSteadyMs();
		if (!added.empty() && plain.find(added) != std::string::npos &&
			std::ranges::any_of(recentGains_, [&](const auto& g) { return now - g.first <= 5000 && plain.find(g.second) != std::string::npos; })) {
			ln.text = std::move(plain);
			QueueLine(std::move(ln), "game", "the pickup has a line already");
			return;
		}
		ln.text = std::move(plain);
		QueueLine(std::move(ln), "game");
	}

	void CombatTracker::SpawnExternalDamage(
		RE::NiPoint3 a_worldPos,
		float        a_amount,
		DamageKind   a_kind,
		bool         a_isCrit,
		RE::FormID   a_targetId)
	{
		HUD::IconId ico = HUD::IconId::Sword;
		switch (a_kind) {
		case DamageKind::Fire: ico = HUD::IconId::MagicFire; break;
		case DamageKind::Frost: ico = HUD::IconId::MagicFrost; break;
		case DamageKind::Shock: ico = HUD::IconId::MagicShock; break;
		case DamageKind::Poison: ico = HUD::IconId::Poison; break;
		case DamageKind::Magic: ico = HUD::IconId::MagicConjur; break;
		case DamageKind::Heal: ico = HUD::IconId::MagicRestore; break;
		case DamageKind::Sneak: ico = HUD::IconId::Dagger; break;
		case DamageKind::Blocked: ico = HUD::IconId::Shield; break;
		case DamageKind::PlayerTaken: ico = HUD::IconId::Health; break;
		default: ico = HUD::IconId::Sword; break;
		}

		PendingDamageEvent ev{};
		ev.worldPos = a_worldPos;
		ev.targetId = a_targetId;
		ev.amount = a_amount;
		ev.kind = a_kind;
		ev.icon = ico;
		ev.isCrit = a_isCrit;
		ev.isPlayerTarget = (a_kind == DamageKind::PlayerTaken);
		ev.fromExternalApi = true;
		ev.screenSpaceDemo = (a_targetId == 0 && a_worldPos.x == 0.0f && a_worldPos.y == 0.0f && a_worldPos.z == 0.0f);

		std::scoped_lock lk(pendingMutex_);
		if (pendingDamages_.size() < 64) {
			pendingDamages_.push_back(std::move(ev));
		}
	}

	void CombatTracker::SetPinnedBossActor(RE::FormID a_formId, std::string a_labelOverride)
	{
		std::scoped_lock lk(pendingMutex_);
		pinnedBossFormId_ = a_formId;
		pinnedBossLabel_ = std::move(a_labelOverride);
	}

	void CombatTracker::ClearPinnedBossActor()
	{
		std::scoped_lock lk(pendingMutex_);
		pinnedBossFormId_ = 0;
		pinnedBossLabel_.clear();
	}

	std::vector<WorldActorInfo> CombatTracker::GetWorldActorsCopy() const
	{
		std::scoped_lock lk(stateMutex_);
		return worldActors_;
	}

	std::vector<CompanionInfo> CombatTracker::GetCompanionsCopy() const
	{
		std::scoped_lock lk(stateMutex_);
		return companions_;
	}

	std::optional<WorldActorInfo> CombatTracker::GetActiveBossCopy() const
	{
		std::scoped_lock lk(stateMutex_);
		return activeBoss_;
	}

	std::vector<FloatingDamagePopup> CombatTracker::GetPopupsCopy() const
	{
		std::scoped_lock lk(stateMutex_);
		return popups_;
	}

	std::vector<LootNotification> CombatTracker::GetNotificationsCopy() const
	{
		std::scoped_lock lk(stateMutex_);
		return notifications_;
	}

	HitMarkerState CombatTracker::GetHitMarkerState() const noexcept
	{
		std::scoped_lock lk(stateMutex_);
		return hitMarker_;
	}
}
