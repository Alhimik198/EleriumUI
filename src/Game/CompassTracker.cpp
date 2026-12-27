#include "Utils/CameraHeading.h"
#include "Game/CombatTracker.h"
#include "Game/CompassTracker.h"
#include "UI/Localization.h"
#include "API/EleriumApiServer.h"
#include "Utils/FormUtils.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		constexpr float kRadToDeg = 57.2957795f;
		constexpr float kUnitsPerMeter = 70.0f;  // Skyrim 1 meter ~= 70 game units

		float WrapAngle180(float a_deg) noexcept
		{
			while (a_deg > 180.0f) a_deg -= 360.0f;
			while (a_deg < -180.0f) a_deg += 360.0f;
			return a_deg;
		}

		int MarkerPriority(CompassMarkerKind a_kind) noexcept
		{
			switch (a_kind) {
			case CompassMarkerKind::QuestMain: return 7;
			case CompassMarkerKind::QuestDoor: return 6;
			case CompassMarkerKind::QuestMisc: return 5;
			case CompassMarkerKind::CustomWaypoint: return 4;
			case CompassMarkerKind::EnemyBoss: return 3;
			case CompassMarkerKind::EnemyHostile: return 2;
			case CompassMarkerKind::LocationDiscovered: return 1;
			case CompassMarkerKind::LocationUndiscovered: return 0;
			}
			return 0;
		}

		bool IsSameSpace(
			RE::TESObjectREFR*   a_ref,
			RE::TESWorldSpace*   a_playerWs,
			RE::TESObjectCELL*   a_playerCell,
			bool                 a_isInterior)
		{
			if (!a_ref) return false;
			if (a_isInterior) {
				return a_playerCell != nullptr && a_ref->GetParentCell() == a_playerCell;
			}
			return a_playerWs != nullptr && a_ref->GetWorldspace() == a_playerWs;
		}

		std::string FindObjectiveTextForTarget(RE::TESQuest* a_quest, const RE::TESQuestTarget* a_tgt)
		{
			if (!a_quest) return {};
			std::string fallbackText;
			for (const auto* obj : a_quest->objectives) {
				if (!obj) continue;
				if (!obj->state.any(RE::QUEST_OBJECTIVE_STATE::kDisplayed)) continue;
				if (obj->state.any(RE::QUEST_OBJECTIVE_STATE::kCompleted, RE::QUEST_OBJECTIVE_STATE::kFailed)) continue;

				const char* txt = obj->displayText.c_str();
				if (txt && txt[0] != '\0' && fallbackText.empty()) {
					fallbackText = txt;
				}
				if (a_tgt && obj->targets && obj->numTargets > 0) {
					for (std::uint32_t i = 0; i < obj->numTargets; ++i) {
						if (obj->targets[i] == a_tgt && txt && txt[0] != '\0') {
							return std::string(txt);
						}
					}
				}
			}
			return fallbackText;
		}
	}

	CompassTracker* CompassTracker::GetSingleton()
	{
		static CompassTracker instance;
		return &instance;
	}

	void CompassTracker::ResetOnLoad()
	{
		std::scoped_lock lk(mutex_);
		snapshot_ = {};
		cachedStatic_.clear();
		tickCounter_ = 0;
		forceRescan_ = true;
	}

	void CompassTracker::RebuildStaticTargets(
		RE::PlayerCharacter*       a_player,
		const HUD::CompassOptions& a_opts)
	{
		cachedStatic_.clear();
		if (!a_player) return;

		RE::TESObjectCELL* playerCell = a_player->GetParentCell();
		RE::TESWorldSpace* playerWs = a_player->GetWorldspace();
		const bool         isInterior = playerCell ? playerCell->IsInteriorCell() : (playerWs == nullptr);
		const RE::NiPoint3 playerPos = a_player->GetPosition();

		// 1. Active Quest Targets (copy pairs quickly under lock, then resolve outside lock)
		if (a_opts.showQuestMarkers) {
			struct QuestTargetPair
			{
				RE::TESQuest*       quest{ nullptr };
				RE::TESQuestTarget* target{ nullptr };
				RE::ObjectRefHandle door{};  // the first door on the way, taken while the lock is held
			};
			std::vector<QuestTargetPair> pairs;
			{
				RE::BSSpinLockGuard lk(a_player->GetQuestTargetsLock());
				// a stage of its own: after a fault in it the game's lock is still let go
				Utils::SafeStage("CompassTracker.QuestTargets", 0, [&]() {
				const auto& qMap = a_player->GetQuestTargets();
				for (const auto& entry : qMap) {
					RE::TESQuest* quest = entry.first;
					const auto*   arr = entry.second;
					if (!quest || !arr || !quest->IsActive() || !quest->IsRunning()) continue;
					for (RE::TESQuestTarget* tgt : *arr) {
						if (!tgt) continue;
						// the teleport path is rebuilt by the game (another thread) when the target moves:
						// read under the lock, kept as a handle
						RE::ObjectRefHandle door{};
						if (!tgt->teleportPath.teleportRefs.empty()) {
							if (auto* ref = tgt->teleportPath.teleportRefs[0].ref) door = ref->GetHandle();
						}
						pairs.push_back({ quest, tgt, door });
					}
				}
				});
			}

			for (const auto& pair : pairs) {
				RE::ObjectRefHandle refHandle{};
				RE::NiPoint3        pos{};
				bool                hasPos = false;
				bool                isDoor = false;

				if (const auto door = pair.door.get(); door && IsSameSpace(door.get(), playerWs, playerCell, isInterior)) {
					pos = door->GetPosition();
					refHandle = pair.door;
					isDoor = true;
					hasPos = true;
				}
				if (!hasPos) {
					pair.target->GetTrackingRef(refHandle, pair.quest);
					if (!refHandle) {
						refHandle = pair.quest->GetAliasedRef(pair.target->alias);
					}
					if (const auto ptr = refHandle.get(); ptr && IsSameSpace(ptr.get(), playerWs, playerCell, isInterior)) {
						pos = ptr->GetPosition();
						hasPos = true;
					}
				}
				if (!hasPos) continue;

				// Deduplicate quest markers pointing at the exact same spot
				bool duplicate = false;
				for (const auto& ex : cachedStatic_) {
					if ((ex.kind == CompassMarkerKind::QuestMain ||
						 ex.kind == CompassMarkerKind::QuestMisc ||
						 ex.kind == CompassMarkerKind::QuestDoor) &&
						ex.worldPos.GetSquaredDistance(pos) < (64.0f * 64.0f)) {
						duplicate = true;
						break;
					}
				}
				if (duplicate) continue;

				CachedStaticTarget st;
				const bool isMisc = (pair.quest->GetType() == RE::QUEST_DATA::Type::kMiscellaneous);
				st.kind = isDoor ? CompassMarkerKind::QuestDoor
				                 : (isMisc ? CompassMarkerKind::QuestMisc : CompassMarkerKind::QuestMain);
				st.refHandle = refHandle;
				st.worldPos = pos;
				st.isDoor = isDoor;
				st.questName = FormUtils::GetDisplayName(pair.quest);
				st.label = FindObjectiveTextForTarget(pair.quest, pair.target);
				if (st.label.empty()) st.label = st.questName.empty() ? "Quest Objective" : st.questName;
				cachedStatic_.push_back(std::move(st));
			}
		}

		// 2. Player Custom Map Waypoint
		if (a_opts.showCustomWaypoint) {
			if (const auto wpPtr = a_player->GetInfoRuntimeData().playerMapMarker.get(); wpPtr) {
				auto* wpRef = wpPtr.get();
				if (wpRef && IsSameSpace(wpRef, playerWs, playerCell, isInterior)) {
					CachedStaticTarget st;
					st.kind = CompassMarkerKind::CustomWaypoint;
					st.refHandle = wpRef->GetHandle();
					st.worldPos = wpRef->GetPosition();
					st.label = UI::Tr("Custom Waypoint", "Свой маркер");
					cachedStatic_.push_back(std::move(st));
				}
			}
		}

		// 3. Discovered / Undiscovered Map Markers in Exterior Worldspace
		if (a_opts.showLocations && !isInterior && playerWs) {
			const float maxLocD2 = a_opts.maxLocationDistance * a_opts.maxLocationDistance;
			const auto& markers = a_player->GetPlayerRuntimeData().currentMapMarkers;
			const std::uint32_t limit = std::min<std::uint32_t>(markers.size(), 512u);
			for (std::uint32_t i = 0; i < limit; ++i) {
				const auto ptr = markers[i].get();
				RE::TESObjectREFR* ref = ptr.get();
				if (!ref || ref->IsDisabled() || ref->GetWorldspace() != playerWs) continue;

				const auto* emm = ref->extraList.GetByType<RE::ExtraMapMarker>();
				if (!emm || !emm->mapData) continue;
				if (!emm->mapData->flags.any(RE::MapMarkerData::Flag::kVisible)) continue;

				const bool discovered = emm->mapData->flags.any(RE::MapMarkerData::Flag::kCanTravelTo);
				if (!discovered && !a_opts.showUndiscoveredLocations) continue;

				const RE::NiPoint3 mPos = ref->GetPosition();
				const float dx = mPos.x - playerPos.x;
				const float dy = mPos.y - playerPos.y;
				if ((dx * dx + dy * dy) > maxLocD2) continue;

				const char* fullName = emm->mapData->locationName.GetFullName();
				CachedStaticTarget st;
				st.kind = discovered ? CompassMarkerKind::LocationDiscovered : CompassMarkerKind::LocationUndiscovered;
				st.mapMarkerType = static_cast<std::uint16_t>(emm->mapData->type.get());
				st.worldPos = mPos;
				st.label = (fullName && fullName[0] != '\0') ? fullName : UI::Tr("Undiscovered Location", "Неоткрытая локация");
				st.discovered = discovered;
				cachedStatic_.push_back(std::move(st));
			}
		}
	}

	void CompassTracker::UpdateOnMainThread(
		const HUD::CompassOptions& a_opts,
		bool                       a_inGame,
		bool                       a_needsCompass)
	{
		if (!a_inGame || !a_needsCompass) return;

		CompassSnapshot next;
		bool            made = false;
		const bool      ok = Utils::SafeStage("CompassTracker.Update", 0, [&]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) return;

			const std::uint64_t tick = tickCounter_++;
			if (forceRescan_ || (tick % 12) == 5) {  // not on the frames the telemetry has its own on
				RebuildStaticTargets(player, a_opts);
				forceRescan_ = false;
			}

			float headingDeg = std::fmod(Utils::CameraHeadingRad(player) * kRadToDeg, 360.0f);
			if (headingDeg < 0.0f) headingDeg += 360.0f;

			const RE::NiPoint3 playerPos = player->GetPosition();
			const float        halfFov = a_opts.fovDeg * 0.5f;

			next.headingDeg = headingDeg;
			next.markers.reserve(cachedStatic_.size() + 12);

			auto pushProjected = [&](
				CompassMarkerKind  a_kind,
				std::uint16_t      a_mapType,
				const RE::NiPoint3& a_pos,
				const std::string& a_label,
				const std::string& a_questName,
				bool               a_isDoor,
				bool               a_discovered) {
				const float dx = a_pos.x - playerPos.x;
				const float dy = a_pos.y - playerPos.y;
				const float dz = a_pos.z - playerPos.z;
				const float distU = std::sqrt(dx * dx + dy * dy + dz * dz);

				float bearing = std::atan2(dx, dy) * kRadToDeg;
				if (bearing < 0.0f) bearing += 360.0f;
				const float rel = WrapAngle180(bearing - headingDeg);

				// Keep markers just outside visible FOV slightly clamped for focus/edge indicators, discard far behind
				if (std::abs(rel) > halfFov + 18.0f) return;

				CompassMarker m;
				m.kind = a_kind;
				m.mapMarkerType = a_mapType;
				m.label = a_label;
				m.questName = a_questName;
				m.bearingDeg = bearing;
				m.relAngleDeg = rel;
				m.distanceMeters = distU / kUnitsPerMeter;
				m.deltaZ = dz;
				m.isDoor = a_isDoor;
				m.discovered = a_discovered;
				next.markers.push_back(std::move(m));
			};

			for (auto& st : cachedStatic_) {
				RE::NiPoint3 pos = st.worldPos;
				if (st.refHandle) {
					if (const auto ptr = st.refHandle.get(); ptr) {
						pos = ptr->GetPosition();
						st.worldPos = pos;
					}
				}
				pushProjected(st.kind, st.mapMarkerType, pos, st.label, st.questName, st.isDoor, st.discovered);
			}

			// plugins' own markers (EleriumAPI v2): a reference they follow or a fixed point
			for (const auto& am : API::EleriumApiServer::GetSingleton()->CompassMarkers()) {
				RE::NiPoint3 pos(am.x, am.y, am.z);
				if (am.refFormId) {
					auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(am.refFormId);
					if (!ref || ref->IsDisabled() || ref->IsDeleted() || ref->GetWorldspace() != player->GetWorldspace() ||
					    (!ref->GetWorldspace() && ref->GetParentCell() != player->GetParentCell())) continue;
					pos = ref->GetPosition();
				}
				const std::size_t before = next.markers.size();
				pushProjected(CompassMarkerKind::CustomWaypoint, 0, pos, am.label, am.plugin, false, true);
				if (next.markers.size() > before) {
					next.markers.back().apiIcon = am.iconId;
					next.markers.back().apiColor = am.color;
				}
			}

			// Project hostile in-combat actors directly from ProcessLists (works independently of 3D bars)
			if (a_opts.showEnemies) {
				if (auto* pl = RE::ProcessLists::GetSingleton(); pl) {
					const float maxED2 = a_opts.maxEnemyDistance * a_opts.maxEnemyDistance;
					for (const auto& h : pl->highActorHandles) {
						const auto ptr = h.get();
						RE::Actor* actor = ptr.get();
						if (!actor || actor == player || actor->IsDisabled() || actor->IsDead()) continue;
						if (!actor->IsHostileToActor(player) || !actor->IsInCombat()) continue;

						const RE::NiPoint3 apos = actor->GetPosition();
						const float dx = apos.x - playerPos.x;
						const float dy = apos.y - playerPos.y;
						const float dz = apos.z - playerPos.z;
						if ((dx * dx + dy * dy + dz * dz) > maxED2) continue;

						const bool boss = CombatTracker::IsDragon(actor) || actor->IsEssential() ||
						                  (actor->GetLevel() >= player->GetLevel() + 8);
						pushProjected(
							boss ? CompassMarkerKind::EnemyBoss : CompassMarkerKind::EnemyHostile,
							0, apos, FormUtils::GetDisplayName(actor), "", false, true);
					}
				}
			}

			// Sort by priority desc, then proximity asc; cap at maxMarkers; reverse for painter's order (low prio drawn first, high prio on top)
			std::ranges::sort(next.markers, [](const CompassMarker& a, const CompassMarker& b) {
				const int pa = MarkerPriority(a.kind);
				const int pb = MarkerPriority(b.kind);
				if (pa != pb) return pa > pb;
				return a.distanceMeters < b.distanceMeters;
			});
			if (next.markers.size() > static_cast<std::size_t>(std::max(1, a_opts.maxMarkers))) {
				next.markers.resize(static_cast<std::size_t>(std::max(1, a_opts.maxMarkers)));
			}

			// Pick focused marker near center reticle (within +/- 16 deg)
			const CompassMarker* focus = nullptr;
			float                bestFocusScore = -1.0f;
			for (const auto& m : next.markers) {
				const float absRel = std::abs(m.relAngleDeg);
				if (absRel > 16.0f) continue;
				const float score = static_cast<float>(MarkerPriority(m.kind)) * 100.0f - absRel;
				if (!focus || score > bestFocusScore) {
					focus = &m;
					bestFocusScore = score;
				}
			}
			if (focus) {
				next.hasFocus = true;
				next.focusedKind = focus->kind;
				next.focusedDistMeters = focus->distanceMeters;
				if (!focus->questName.empty() && focus->label != focus->questName) {
					next.focusedTitle = focus->questName;
					next.focusedSubtitle = focus->label;
				} else {
					next.focusedTitle = focus->label;
				}
			}

			// Reverse so high-priority markers draw last (on top)
			std::ranges::reverse(next.markers);

			made = true;
		});
		if (!ok || !made) return;
		std::scoped_lock lk(mutex_);
		snapshot_ = std::move(next);
	}

	CompassSnapshot CompassTracker::GetSnapshotCopy() const
	{
		std::scoped_lock lk(mutex_);
		return snapshot_;
	}

	CompassSnapshot CompassTracker::BuildPreviewSnapshot(float a_headingDeg)
	{
		CompassSnapshot s;
		s.headingDeg = a_headingDeg;
		auto addPreview = [&](CompassMarkerKind k, std::uint16_t mt, float targetDeg, float distM, float dz, const char* lbl, const char* qn, bool disc) {
			CompassMarker m;
			m.kind = k;
			m.mapMarkerType = mt;
			m.bearingDeg = targetDeg;
			m.relAngleDeg = WrapAngle180(targetDeg - a_headingDeg);
			m.distanceMeters = distM;
			m.deltaZ = dz;
			m.label = lbl;
			m.questName = qn;
			m.discovered = disc;
			m.isDoor = (k == CompassMarkerKind::QuestDoor);
			if (std::abs(m.relAngleDeg) <= 78.0f) {
				s.markers.push_back(std::move(m));
			}
		};

		addPreview(CompassMarkerKind::LocationUndiscovered, static_cast<std::uint16_t>(RE::MARKER_TYPE::kNordicRuin), 315.0f, 340.0f, 0.0f, "Bleak Falls Barrow", "", false);
		addPreview(CompassMarkerKind::LocationDiscovered, static_cast<std::uint16_t>(RE::MARKER_TYPE::kCity), 40.0f, 185.0f, 0.0f, "Whiterun", "", true);
		addPreview(CompassMarkerKind::LocationDiscovered, static_cast<std::uint16_t>(RE::MARKER_TYPE::kDragonLair), 72.0f, 520.0f, 450.0f, "Shearpoint", "", true);
		addPreview(CompassMarkerKind::EnemyHostile, 0, 28.0f, 24.0f, 0.0f, "Bandit Marauder", "", true);
		addPreview(CompassMarkerKind::CustomWaypoint, 0, 342.0f, 92.0f, 0.0f, "Custom Waypoint", "", true);
		addPreview(CompassMarkerKind::QuestMain, 0, 12.0f, 142.0f, 260.0f, "Retrieve the Dragonstone", "Bleak Falls Barrow", true);

		s.hasFocus = true;
		s.focusedKind = CompassMarkerKind::QuestMain;
		s.focusedTitle = "Bleak Falls Barrow";
		s.focusedSubtitle = "Retrieve the Dragonstone";
		s.focusedDistMeters = 142.0f;
		return s;
	}
}
