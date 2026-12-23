#include "Game/PlayerPreview.h"
#include "Core/Config.h"
#include <RE/N/NiPointLight.h>
#include <RE/S/ShadowSceneNode.h>
#include <RE/B/BSShaderManager.h>

// Camera placement and body framing ported from Show Player In Inventory and FLICK (FUCK) by
// ItzIvy / Fuzzlesz, GPL-3.0: https://github.com/ItzIvy05/Show-Player-In-Inventory,
// https://github.com/Fuzzlesz/FUCK (src/Camera/Maths.h FrontView / MakeBodyPoints / FrameFullBody).

namespace Elerium::Game
{
	namespace
	{
		constexpr float kPi = 3.14159265f;
		constexpr float kDeg2Rad = kPi / 180.0f;

		// How far down the front view looks at the body, about what the game's camera does when the player looks level
		constexpr float kFrontPitch = 6.0f * kDeg2Rad;
		constexpr float kFrontBack = 300.0f;  // starting distance, until the framing sets it
		// how far above the head node the top of the head is taken to be, as a share of the node's height off the floor
		constexpr float kHeadRoom = 0.15f;
		// the room around a framed body, as a scale on its height
		constexpr float kMargin = 1.15f;

		using UEFlag = RE::ControlMap::UEFlag;
		constexpr UEFlag kLockFlags[] = { UEFlag::kPOVSwitch, UEFlag::kWheelZoom, UEFlag::kLooking };

		void CopyOut(const RE::BSFaceGenKeyframeMultiple& a_kf, std::vector<float>& a_out)
		{
			if (a_kf.values && a_kf.count > 0) {
				a_out.assign(a_kf.values, a_kf.values + a_kf.count);
			} else {
				a_out.clear();
			}
		}

		void CopyIn(RE::BSFaceGenKeyframeMultiple& a_kf, const std::vector<float>& a_in)
		{
			if (a_kf.values && !a_in.empty() && a_kf.count == a_in.size()) {
				std::memcpy(a_kf.values, a_in.data(), a_in.size() * sizeof(float));
				a_kf.isUpdated = true;
			}
		}

		void OpenEyes(RE::BSFaceGenAnimationData* a_face)
		{
			using Mod = RE::BSFaceGenKeyframeMultiple::Modifier;
			auto& mod = a_face->modifierKeyFrame;
			if (mod.values && mod.count > static_cast<std::uint32_t>(Mod::BlinkRight)) {
				mod.values[Mod::BlinkLeft] = 0.0f;
				mod.values[Mod::BlinkRight] = 0.0f;
			}
		}

		float SmoothFactor(float a_speed, float a_dt) { return 1.0f - std::exp(-a_speed * a_dt); }

		// Camera axes are the matrix columns: X right, Y forward, Z up
		RE::NiPoint3 RightAxis(const RE::NiMatrix3& r) { return { r.entry[0][0], r.entry[1][0], r.entry[2][0] }; }
		RE::NiPoint3 ForwardAxis(const RE::NiMatrix3& r) { return { r.entry[0][1], r.entry[1][1], r.entry[2][1] }; }
		RE::NiPoint3 UpAxis(const RE::NiMatrix3& r) { return { r.entry[0][2], r.entry[1][2], r.entry[2][2] }; }

		// A camera out in front of a subject heading the given way (from +y towards +x), looking back at the pivot, tilted down
		void FrontView(RE::NiPoint3& a_translate, RE::NiMatrix3& a_rotate, const RE::NiPoint3& a_pivot, float a_heading, float a_pitch)
		{
			const float        c = std::cos(a_pitch);
			const float        s = std::sin(a_pitch);
			const RE::NiPoint3 look{ -std::sin(a_heading), -std::cos(a_heading), 0.0f };
			const RE::NiPoint3 right{ look.y, -look.x, 0.0f };
			const RE::NiPoint3 forward{ look.x * c, look.y * c, -s };
			const RE::NiPoint3 up{ look.x * s, look.y * s, c };
			for (int row = 0; row < 3; ++row) {
				a_rotate.entry[row][0] = right[row];
				a_rotate.entry[row][1] = forward[row];
				a_rotate.entry[row][2] = up[row];
			}
			a_translate = a_pivot - forward * kFrontBack;
		}

		RE::NiAVObject* Node(RE::Actor* a_actor, const char* a_name)
		{
			auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
			return root ? root->GetObjectByName(a_name) : nullptr;
		}

		RE::NiPoint3 BodyMiddle(RE::Actor* a_actor)
		{
			auto* head = Node(a_actor, "NPC Head [Head]");
			auto* pelvis = Node(a_actor, "NPC Pelvis [Pelv]");
			if (head && pelvis) return (head->world.translate + pelvis->world.translate) * 0.5f;
			return a_actor->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 90.0f };
		}

		struct BodyPoints
		{
			RE::NiPoint3 centre;  // halfway up, over the pelvis
			RE::NiPoint3 top;     // top of the head
			RE::NiPoint3 bottom;  // floor under the pelvis
		};

		// From the floor to the top of the head, so crouching (pelvis drops more than the head) doesn't cut the head off.
		// The top follows the head when it leans; the rest is centred over the pelvis, so an idle that steps aside stays in frame.
		bool GetBodyPoints(RE::Actor* a_actor, BodyPoints& a_out)
		{
			auto* head = Node(a_actor, "NPC Head [Head]");
			auto* pelvis = Node(a_actor, "NPC Pelvis [Pelv]");
			if (!head || !pelvis) return false;
			const float floor = a_actor->GetPosition().z;
			const auto& h = head->world.translate;
			const auto& p = pelvis->world.translate;
			const float top = h.z + (h.z - floor) * kHeadRoom;
			a_out = { { p.x, p.y, (floor + top) * 0.5f }, { h.x, h.y, top }, { p.x, p.y, floor } };
			return true;
		}

		// Screen area as -1..1 from the bottom/left up: centreX across the width, centreY and halfHeight up the height
		struct ScreenRect
		{
			float centreX;
			float centreY;
			float halfHeight;
		};

		// Solved in perspective so the top lands on the area's top edge and the bottom on its bottom edge.
		std::optional<RE::NiPoint3> FrameFullBody(const BodyPoints& a_body, const RE::NiMatrix3& a_rot, float a_tanHalfV, float a_tanHalfH,
			float a_margin, const ScreenRect& a_rect)
		{
			const float halfHeight = a_rect.halfHeight / std::max(a_margin, 0.01f);
			if (halfHeight < 0.01f) return std::nullopt;
			const auto  forward = ForwardAxis(a_rot);
			const auto  up = UpAxis(a_rot);
			const auto  right = RightAxis(a_rot);
			const float topUp = (a_body.top - a_body.centre).Dot(up);
			const float topFwd = (a_body.top - a_body.centre).Dot(forward);
			const float botUp = (a_body.bottom - a_body.centre).Dot(up);
			const float botFwd = (a_body.bottom - a_body.centre).Dot(forward);
			if (topUp - botUp < 1.0f) return std::nullopt;
			const float topEdge = (a_rect.centreY + halfHeight) * a_tanHalfV;
			const float botEdge = (a_rect.centreY - halfHeight) * a_tanHalfV;
			if (topEdge - botEdge < 1e-4f) return std::nullopt;
			const float depth = ((topUp - botUp) - topEdge * topFwd + botEdge * botFwd) / (topEdge - botEdge);
			if (depth < 1.0f) return std::nullopt;
			const float lift = topEdge * (topFwd + depth) - topUp;
			return a_body.centre - forward * depth - up * lift - right * (a_rect.centreX * depth * a_tanHalfH);
		}

		// --- sight lines (FLICK's Obstructions::IsLineClear / CastRay) ---
		constexpr int   kRayHits = 6;      // one sight line is followed through this many things
		constexpr float kRayStep = 1.0f;   // and carries on this far past each hit
		constexpr float kStopGap = 40.0f;  // sight lines stop this far before the body, so what touches it stays
		constexpr float kFrontReach = 170.0f;          // how far in front must be clear, about where a chest-up framing stands
		constexpr float kFrontCorner = kPi / 4.0f;     // a front corner, from straight ahead

		template <class Fn>
		void CastRay(RE::bhkWorld& a_world, RE::CFilter a_filter, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, Fn a_onHit)
		{
			auto* havok = a_world.GetWorld1();
			if (!havok) return;
			const float  scale = RE::bhkWorld::GetWorldScale();
			RE::NiPoint3 start = a_from;
			for (int i = 0; i < kRayHits; ++i) {
				const RE::NiPoint3 left = a_to - start;
				const float        length = left.Length();
				if (length <= kRayStep) return;
				RE::hkpWorldRayCastInput input;
				input.from = RE::hkVector4(start * scale);
				input.to = RE::hkVector4(a_to * scale);
				input.filterInfo = a_filter;
				RE::hkpWorldRayCastOutput output;
				{
					RE::BSReadLockGuard lock(a_world.worldLock);
					havok->CastRay(input, output);
				}
				if (!output.HasHit()) return;
				a_onHit(output.rootCollidable ? RE::TESHavokUtilities::FindCollidableRef(*output.rootCollidable) : nullptr);
				start = start + left * output.hitFraction + left * (kRayStep / length);
			}
		}

		RE::CFilter SightFilter()
		{
			RE::CFilter filter{};
			filter.SetSystemGroup(RE::bhkCollisionFilter::GetSingleton()->GetNewSystemGroup());
			filter.SetCollisionLayer(RE::COL_LAYER::kLOS);
			return filter;
		}

		bool IsLineClear(RE::TESObjectREFR* a_around, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			auto* cell = a_around ? a_around->GetParentCell() : nullptr;
			auto* world = cell ? cell->GetbhkWorld() : nullptr;
			if (!world) return true;
			bool clear = true;
			CastRay(*world, SightFilter(), a_from, a_to, [&](RE::TESObjectREFR* a_ref) {
				if (a_ref != a_around) clear = false;
			});
			return clear;
		}

		// --- View switch fix (Show Player In Inventory's ViewSwitchFix) ---
		// Switching between first and third person with a weapon drawn (which the character view
		// does on open and close) can leave the weapon sheathed on the hip or the shield hidden.
		// The next unpaused frame after a switch puts the attachment back.
		constexpr std::size_t kPlayerUpdate = 0xAD;
		constexpr std::size_t kSetWeaponAttached = 0xB4;
		constexpr std::size_t kFinishWeaponTransition = 0x15;
		bool g_lastThirdPerson = false;
		bool g_perspectiveSeeded = false;

		std::int16_t GetEquippedItemTypeId(RE::TESForm* a_form)
		{
			using func_t = decltype(&GetEquippedItemTypeId);
			static REL::Relocation<func_t> func{ RELOCATION_ID(14125, 14220) };  // TESForm::GetEquippedItemTypeId
			return func(a_form);
		}

		void SetHandGraphVariables(RE::PlayerCharacter* a_player)
		{
			static const RE::BSFixedString magicEquipped{ "iMagicEquipped" };
			auto& rd = a_player->GetActorRuntimeData();
			a_player->SetGraphVariableInt(magicEquipped, rd.selectedSpells[RE::Actor::SlotTypes::kLeftHand] || rd.selectedSpells[RE::Actor::SlotTypes::kRightHand]);
			a_player->SetGraphVariableInt(RE::FixedStrings::GetSingleton()->iLeftHandEquipped, GetEquippedItemTypeId(a_player->GetEquippedObject(true)));
			a_player->SetGraphVariableInt(RE::FixedStrings::GetSingleton()->iRightHandEquipped, GetEquippedItemTypeId(a_player->GetEquippedObject(false)));
		}

		void ReapplyAttachment(RE::PlayerCharacter* a_player, RE::WEAPON_STATE a_state)
		{
			const bool drawn = a_state != RE::WEAPON_STATE::kWantToSheathe && a_state != RE::WEAPON_STATE::kSheathing;
			bool       weapon = false;
			for (const bool leftHand : { false, true }) {
				auto* object = a_player->GetEquippedObject(leftHand);
				if (object && object->IsWeapon()) {
					REL::RelocateVirtual<void(RE::PlayerCharacter*, RE::TESForm*, bool, bool)>(kSetWeaponAttached, kSetWeaponAttached, a_player, object, drawn, leftHand);
					weapon = true;
				}
			}
			// finishing the transition readies a spell again too (replaying its sound), so a finished draw only gets its hand variables back
			if (weapon && a_state == RE::WEAPON_STATE::kDrawn) {
				SetHandGraphVariables(a_player);
			} else if (weapon) {
				REL::RelocateVirtual<void(RE::ActorState*, bool)>(kFinishWeaponTransition, kFinishWeaponTransition, a_player->AsActorState(), drawn);
			}
			if (!drawn) return;
			for (const bool firstPerson : { false, true }) {
				const auto& biped = a_player->GetBiped(firstPerson);
				auto*       shield = biped ? biped->GetShieldObject() : nullptr;
				if (shield && shield->item && shield->partClone && shield->item->Is(RE::FormType::Armor, RE::FormType::Light)) {
					shield->partClone->SetAppCulled(false);
				}
			}
		}

		struct PlayerUpdateHook
		{
			static void thunk(RE::PlayerCharacter* a_this, float a_delta)
			{
				orig(a_this, a_delta);
				const bool thirdPerson = a_this->GetPlayerRuntimeData().playerFlags.isInThirdPersonMode;
				const bool switched = g_perspectiveSeeded && thirdPerson != g_lastThirdPerson;
				g_perspectiveSeeded = true;
				g_lastThirdPerson = thirdPerson;
				if (!switched) return;
				const auto state = a_this->AsActorState()->GetWeaponState();
				if (state == RE::WEAPON_STATE::kSheathed) return;
				ReapplyAttachment(a_this, state);
			}
			static inline REL::Relocation<decltype(thunk)> orig;
		};

		// How far along a_from -> a_to the first thing (not a_ignore) is, 0..1; 1 when clear.
		float FirstHit(RE::TESObjectREFR* a_ignore, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			auto* cell = a_ignore ? a_ignore->GetParentCell() : nullptr;
			auto* world = cell ? cell->GetbhkWorld() : nullptr;
			auto* havok = world ? world->GetWorld1() : nullptr;
			if (!havok) return 1.0f;
			const float        scale = RE::bhkWorld::GetWorldScale();
			const RE::NiPoint3 full = a_to - a_from;
			const float        total = full.Length();
			if (total < 1.0f) return 1.0f;
			const RE::CFilter filter = SightFilter();
			RE::NiPoint3      start = a_from;
			for (int i = 0; i < kRayHits; ++i) {
				const RE::NiPoint3 left = a_to - start;
				const float        length = left.Length();
				if (length <= kRayStep) return 1.0f;
				RE::hkpWorldRayCastInput input;
				input.from = RE::hkVector4(start * scale);
				input.to = RE::hkVector4(a_to * scale);
				input.filterInfo = filter;
				RE::hkpWorldRayCastOutput output;
				{
					RE::BSReadLockGuard lock(world->worldLock);
					havok->CastRay(input, output);
				}
				if (!output.HasHit()) return 1.0f;
				const RE::NiPoint3 hit = start + left * output.hitFraction;
				auto* ref = output.rootCollidable ? RE::TESHavokUtilities::FindCollidableRef(*output.rootCollidable) : nullptr;
				// what is passed: the subject, and small loose things (clutter is hidden instead)
				bool pass = ref == a_ignore;
				if (!pass && ref && ref->GetFormType() != RE::FormType::ActorCharacter) {
					if (auto* obj3d = ref->Get3D(); obj3d && obj3d->worldBound.radius < 40.0f) pass = true;
				}
				if (!pass) return std::clamp((hit - a_from).Length() / total, 0.0f, 1.0f);
				start = hit + left * (kRayStep / length);
			}
			return 1.0f;
		}

		struct ThirdPersonUpdateHook
		{
			static void thunk(RE::TESCameraState* a_this, RE::BSTSmartPointer<RE::TESCameraState>& a_next)
			{
				orig(a_this, a_next);
				PlayerPreview::GetSingleton()->OnThirdPersonUpdate(a_this);
			}
			static inline REL::Relocation<decltype(thunk)> orig;
		};
	}

	PlayerPreview* PlayerPreview::GetSingleton()
	{
		static PlayerPreview instance;
		return &instance;
	}

	void PlayerPreview::InstallHooks()
	{
		static bool installed = false;
		if (installed) return;
		installed = true;
		// TESCameraState::Update is vfunc 0x03; ours runs after the game (and SmoothCam etc. if they hooked first) placed the camera.
		REL::Relocation<std::uintptr_t> vt{ RE::ThirdPersonState::VTABLE[0] };
		ThirdPersonUpdateHook::orig = vt.write_vfunc(0x03, ThirdPersonUpdateHook::thunk);
		REL::Relocation<std::uintptr_t> pc{ RE::PlayerCharacter::VTABLE[0] };
		PlayerUpdateHook::orig = pc.write_vfunc(kPlayerUpdate, PlayerUpdateHook::thunk);
		logger::info("[PlayerPreview] hooked ThirdPersonState::Update and the player update (view switch fix).");
	}

	bool PlayerPreview::Eligible(const char** a_why) const
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cam = RE::PlayerCamera::GetSingleton();
		if (!player || !cam || !cam->currentState || !player->Is3DLoaded()) {
			*a_why = "no player/camera";
			return false;
		}
		if (player->IsOnMount()) {
			*a_why = "mounted";
			return false;
		}
		if (player->IsInKillMove()) {
			*a_why = "kill move";
			return false;
		}
		if (player->IsDead() || player->IsInRagdollState()) {
			*a_why = "dead / ragdoll";
			return false;
		}
		if (const auto* st = player->AsActorState(); st && (st->IsBleedingOut() || st->IsSwimming())) {
			*a_why = "bleeding out / swimming";
			return false;
		}
		if (player->GetOccupiedFurniture()) {
			*a_why = "using furniture";
			return false;
		}
		const auto id = cam->currentState->id;
		if (id != RE::CameraState::kThirdPerson && id != RE::CameraState::kFirstPerson) {
			*a_why = "camera is in a special state (furniture, vanity, dragon...)";
			return false;
		}
		return true;
	}

	void PlayerPreview::Begin()
	{
		std::scoped_lock lk(mtx_);  // the menu thread (Begin / End / Tick) and the camera hook
		active_ = false;
		settled_ = false;
		haveBase_ = haveFraming_ = viewChosen_ = false;
		wallClamp_ = 0.0f;
		modifiedRoot_ = nullptr;
		ticks_ = framedTicks_ = 0;
		logTimer_ = 0.0f;
		userYaw_ = appliedYaw_ = 0.0f;
		facingDirty_ = true;
		hidden_.clear();
		obstructionTimer_ = 0.0f;
		modelRefreshIn_ = -1.0f;
		rebuilds_ = 0;
		openingChecks_ = 8;
		target_ = ImVec4(0, 0, 0, 0);
		if (!Core::ConfigManager::GetSingleton()->Get().inventoryShowCharacter) return;

		const char* why = "";
		if (!Eligible(&why)) {
			logger::info("[PlayerPreview] character view skipped: {}.", why);
			return;
		}
		auto* cam = RE::PlayerCamera::GetSingleton();
		wasFirstPerson_ = cam->currentState->id == RE::CameraState::kFirstPerson;
		savedFOV_ = cam->GetRuntimeData2().worldFOV;
		PrepareActor();
		if (wasFirstPerson_) {
			// Straight into the third-person state: ForceThirdPerson also resets the zoom and
			// takes a few frames to get there.
			if (auto& tp = cam->GetRuntimeData().cameraStates[RE::CameraState::kThirdPerson]; tp) {
				cam->SetState(tp.get());
				cam->Update();
			} else {
				cam->ForceThirdPerson();
			}
		}
		active_ = true;
		PlaceBase();
		AddPreviewLight();
		logger::info("[PlayerPreview] character view on (was first person: {}).", wasFirstPerson_);
	}

	void PlayerPreview::End()
	{
		std::scoped_lock lk(mtx_);  // the menu thread (Begin / End / Tick) and the camera hook
		if (!active_) return;
		active_ = false;
		RemovePreviewLight();
		RevertNode();
		RestoreObstructions();
		auto* cam = RE::PlayerCamera::GetSingleton();
		if (cam) cam->GetRuntimeData2().worldFOV = savedFOV_;
		RestoreActor();
		if (cam && wasFirstPerson_) cam->ForceFirstPerson();
		if (cam) cam->Update();
		haveBase_ = haveFraming_ = false;
		logger::info("[PlayerPreview] character view off, camera restored.");
	}

	// ------------------------------------------------------------------ preview light
	// A point light (no shadows) is added to the scene for the menu, a little above and beside the
	// camera, and taken out again when the menu closes. "Only when dark": outdoors by day it stays off.

	namespace
	{
		constexpr float kLightRadius = 420.0f;

		float WantedLight()
		{
			const auto cfg = Core::ConfigManager::GetSingleton()->Get();
			if (cfg.inventoryCharLight <= 0.0f) return 0.0f;
			if (cfg.inventoryCharLightAuto) {
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* cell = player ? player->GetParentCell() : nullptr;
				auto* cal = RE::Calendar::GetSingleton();
				if (cell && cell->IsExteriorCell() && cal) {
					const float h = cal->GetHour();
					if (h >= 7.0f && h <= 19.0f) return 0.0f;
				}
			}
			return cfg.inventoryCharLight;
		}

		RE::ShadowSceneNode* SceneLights() { return RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0]; }
	}

	void PlayerPreview::AddPreviewLight()
	{
		RemovePreviewLight();
		lightTarget_ = WantedLight();
		lightCfgTimer_ = 0.0f;
		lightIntensity_ = 0.0f;
		auto* ssn = SceneLights();
		if (!ssn) return;
		RE::NiPointer<RE::NiPointLight> l{ RE::NiPointLight::Create() };
		if (!l) return;
		auto& ld = l->GetLightRuntimeData();
		ld.ambient = RE::NiColor{ 0.0f, 0.0f, 0.0f };
		ld.diffuse = RE::NiColor{ 1.0f, 0.95f, 0.87f };
		ld.radius = RE::NiPoint3{ kLightRadius, kLightRadius, kLightRadius };
		ld.fade = 0.0f;
		l->SetLightAttenuation(kLightRadius);
		light_ = l;
		UpdatePreviewLight(0.0f);
		RE::ShadowSceneNode::LIGHT_CREATE_PARAMS p{};
		p.dynamic = true;
		p.shadowLight = false;
		p.portalStrict = false;
		p.affectLand = true;
		p.affectWater = false;
		p.neverFades = true;
		p.fov = 1.0f;
		p.falloff = 1.0f;
		p.nearDistance = 5.0f;
		p.depthBias = 1.0f;
		p.sceneGraphIndex = 0;
		p.restrictedNode = nullptr;
		p.lensFlareData = nullptr;
		if (!ssn->AddLight(light_.get(), p)) {
			logger::warn("[PlayerPreview] the preview light could not be added.");
			light_.reset();
			return;
		}
		logger::info("[PlayerPreview] preview light on (strength {:.2f}).", lightTarget_);
	}

	void PlayerPreview::UpdatePreviewLight(float a_dt)
	{
		if (!light_) return;
		if ((lightCfgTimer_ -= a_dt) <= 0.0f) {
			lightCfgTimer_ = 0.25f;
			lightTarget_ = WantedLight();
		}
		// fade in / follow the slider smoothly
		const float k = a_dt > 0.0f ? std::min(1.0f, a_dt * 6.0f) : 1.0f;
		lightIntensity_ += (lightTarget_ - lightIntensity_) * k;
		auto& ld = light_->GetLightRuntimeData();
		ld.fade = lightIntensity_;
		auto* cam = RE::PlayerCamera::GetSingleton();
		auto* root = cam ? cam->cameraRoot.get() : nullptr;
		if (!root) return;
		// camera axes are the matrix columns: X right, Y forward, Z up
		const auto&        m = root->world.rotate;
		const RE::NiPoint3 right{ m.entry[0][0], m.entry[1][0], m.entry[2][0] };
		const RE::NiPoint3 fwd{ m.entry[0][1], m.entry[1][1], m.entry[2][1] };
		RE::NiPoint3       pos = root->world.translate + right * 45.0f + fwd * 20.0f;
		pos.z += 40.0f;
		light_->local.translate = pos;
		light_->world.translate = pos;
		light_->worldBound.center = pos;
		light_->worldBound.radius = kLightRadius;
	}

	void PlayerPreview::RemovePreviewLight()
	{
		if (!light_) return;
		if (auto* ssn = SceneLights()) ssn->RemoveLight(light_.get());
		light_.reset();
		logger::info("[PlayerPreview] preview light off.");
	}

	void PlayerPreview::SetTarget(const ImVec4& a_rect, ImVec2 a_display)
	{
		std::scoped_lock lk(mtx_);  // the menu thread (Begin / End / Tick) and the camera hook
		target_ = a_rect;
		display_ = a_display;
	}

	// The camera turned to the front of the player, at the chest, looking a little down. Fixed for the
	// whole menu; turning the character (drag) rotates them, not this.
	void PlayerPreview::PlaceBase()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) return;
		// A front view up against a wall (a shelf, a bookcase) comes round to a clear front corner.
		const RE::NiPoint3 chest = BodyMiddle(player);
		const float        facing = savedAngleZ_;
		float              out = facing;
		for (const float offset : { 0.0f, kFrontCorner, -kFrontCorner }) {
			const float        a = facing + offset;
			const RE::NiPoint3 reach = chest + RE::NiPoint3{ std::sin(a), std::cos(a), 0.0f } * kFrontReach;
			if (IsLineClear(player, chest, reach)) {
				out = a;
				break;
			}
		}
		if (out != facing) logger::info("[PlayerPreview] wall in front; framing from a front corner ({:.0f} deg).", (out - facing) / kDeg2Rad);
		baseFacing_ = out;
		facingDirty_ = true;
		FrontView(baseTranslate_, baseRotate_, chest, out, kFrontPitch);
		haveBase_ = true;
	}

	void PlayerPreview::Tick(float a_dt)
	{
		std::scoped_lock lk(mtx_);  // the menu thread (Begin / End / Tick) and the camera hook
		if (!active_) return;
		auto* cam = RE::PlayerCamera::GetSingleton();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!cam || !player) return;
		++ticks_;
		lastDt_ = std::clamp(a_dt, 0.0f, 0.1f);
		// the game may run on under the menu (Skyrim Souls and the like): a fight, a fall, death, a horse...
		// the character view lets go as it would not have begun (checked a few times a second)
		if (const char* why = ""; ticks_ % 15 == 0 && !Eligible(&why) &&
		    !(cam->currentState && cam->currentState->id != RE::CameraState::kThirdPerson && cam->currentState->id != RE::CameraState::kFirstPerson)) {
			logger::info("[PlayerPreview] character view ended: {}.", why);
			End();
			return;
		}

		if (!cam->currentState || cam->currentState->id != RE::CameraState::kThirdPerson) {
			if (ticks_ > 90) {
				logger::warn("[PlayerPreview] camera never reached third person; character view disabled for this menu.");
				End();
				return;
			}
			cam->Update();
			return;
		}

		cam->GetRuntimeData2().idleTimer = 0.0f;  // no auto-vanity while the menu sits open
		UpdatePreviewLight(lastDt_);

		// A mod or a scripted event may hand the controls back; keep them off.
		if (lockedControls_) {
			auto* cm = RE::ControlMap::GetSingleton();
			for (const auto f : kLockFlags) {
				if ((lockedControls_ & static_cast<std::uint32_t>(f)) && cm->AreControlsEnabled(f)) cm->ToggleControls(f, false, false);
			}
		}
		// head tracking would pull the head round to whatever it looked at before
		if (auto* proc = player->GetActorRuntimeData().currentProcess; proc && proc->high) {
			using HT = RE::HighProcessData::HEAD_TRACK_TYPE;
			for (std::uint32_t i = 0; i < HT::kTotal; ++i) {
				if (proc->high->headTrackTarget[i]) proc->high->ClearHeadtrackTarget(static_cast<HT>(i), false);
			}
		}

		if (modelRefreshIn_ >= 0.0f) {
			modelRefreshIn_ -= lastDt_;
			if (modelRefreshIn_ < 0.0f && Core::ConfigManager::GetSingleton()->Get().inventoryRefreshModel) {
				// what RaceMenu does in its (paused) menu: the biped is rebuilt from what is worn now and
				// physics mods (SMP / CBPC) re-bind to the new skeleton. A rebuild drops the animation graph,
				// and the engine may still be loading animation files for it: rebuilds are kept at least
				// 1.5 s apart (several equips in a row make one), so a graph lives long enough to settle.
				const std::uint64_t now = ::GetTickCount64();
				if (now - lastRebuild_ < 1500) {
					modelRefreshIn_ = static_cast<float>(1500 - (now - lastRebuild_)) / 1000.0f;
				} else {
					lastRebuild_ = now;
					player->Update3DModel();
					++rebuilds_;
					logger::info("[PlayerPreview] model rebuilt after an equip change ({} this time).", rebuilds_);
				}
			}
		}
		TurnActor();
		// A paused world skips the player's animation and scene-graph update, so they would stand
		// frozen mid-step. Run them here, before the camera frames this frame's pose.
		AnimateWhilePaused(a_dt);
		if (!haveBase_) PlaceBase();
		ApplyNode(lastDt_);
		UpdateObstructions(lastDt_);
	}

	// What stands between the camera and the player is hidden while the menu is open (FLICK's
	// kHideObstructions, simplified: sight lines from the camera to points across the body, every
	// tenth of a second; anything they hit stays hidden until the menu closes, so nothing flickers).
	void PlayerPreview::UpdateObstructions(float a_dt)
	{
		if (!haveFraming_) return;
		obstructionTimer_ += a_dt;
		if (openingChecks_ > 0) {
			--openingChecks_;
		} else if (obstructionTimer_ < 0.1f) {
			return;
		}
		obstructionTimer_ = 0.0f;

		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cam = RE::PlayerCamera::GetSingleton();
		auto* root = cam ? cam->cameraRoot.get() : nullptr;
		auto* cell = player ? player->GetParentCell() : nullptr;
		auto* world = cell ? cell->GetbhkWorld() : nullptr;
		if (!root || !world) return;
		const RE::NiPoint3 eye = root->world.translate;
		const RE::NiPoint3 right = RightAxis(root->world.rotate);

		std::vector<RE::NiPoint3> targets;
		for (const char* bone : { "NPC Head [Head]", "NPC Spine2 [Spn2]", "NPC Pelvis [Pelv]", "NPC L Calf [LClf]", "NPC R Calf [RClf]" }) {
			if (auto* n = Node(player, bone)) targets.push_back(n->world.translate);
		}
		if (targets.empty()) return;
		// and either side of the chest, so the lines widen like the view does
		const RE::NiPoint3 mid = targets.size() > 1 ? targets[1] : targets[0];
		targets.push_back(mid + right * 30.0f);
		targets.push_back(mid - right * 30.0f);

		const RE::CFilter filter = SightFilter();
		for (const auto& t : targets) {
			RE::NiPoint3 dir = t - eye;
			const float  len = dir.Length();
			if (len <= kStopGap + 1.0f) continue;
			dir = dir / len;
			const RE::NiPoint3 stop = eye + dir * (len - kStopGap);
			CastRay(*world, filter, eye, stop, [&](RE::TESObjectREFR* a_ref) {
				if (!a_ref || a_ref == player || a_ref->IsPlayerRef()) return;
				for (const auto& h : hidden_) {
					if (h.ref.get().get() == a_ref) return;
				}
				auto* obj = a_ref->Get3D();
				if (!obj) return;
				Hidden h;
				h.ref = a_ref->GetHandle();
				h.node.reset(obj);
				h.wasCulled = obj->GetAppCulled();
				obj->SetAppCulled(true);
				hidden_.push_back(std::move(h));
			});
		}
	}

	void PlayerPreview::RestoreObstructions()
	{
		for (auto& h : hidden_) {
			if (h.node && !h.wasCulled) h.node->SetAppCulled(false);
		}
		if (!hidden_.empty()) logger::info("[PlayerPreview] {} obstruction(s) shown again.", hidden_.size());
		hidden_.clear();
	}

	void PlayerPreview::OnThirdPersonUpdate(RE::TESCameraState* a_state)
	{
		std::scoped_lock lk(mtx_);  // the menu thread (Begin / End / Tick) and the camera hook
		if (!active_) return;
		auto* cam = RE::PlayerCamera::GetSingleton();
		if (!cam || cam->currentState.get() != a_state) return;
		// the game has just placed the camera, replacing ours: that is the new original
		modifiedRoot_ = nullptr;
		ApplyNode(0.0f);
	}

	void PlayerPreview::TurnActor()
	{
		if (!facingDirty_ && std::fabs(userYaw_ - appliedYaw_) < 1e-4f) return;
		auto* player = RE::PlayerCharacter::GetSingleton();
		player->data.angle.z = baseFacing_ + userYaw_;
		player->Update3DPosition(true);
		appliedYaw_ = userYaw_;
		facingDirty_ = false;
	}

	bool PlayerPreview::SolveFraming(const RE::NiMatrix3& a_rot, RE::NiPoint3& a_outDelta)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* worldCam = RE::Main::WorldRootCamera();
		const float tw = target_.z - target_.x;
		const float th = target_.w - target_.y;
		if (!worldCam || tw < 20.0f || th < 20.0f || display_.x < 1.0f || display_.y < 1.0f) return false;
		const auto& fr = worldCam->GetRuntimeData2().viewFrustum;
		if (fr.fTop <= 0.01f || fr.fRight <= 0.01f) return false;

		BodyPoints body;
		if (!GetBodyPoints(player, body)) return false;

		ScreenRect rect;
		rect.centreX = ((target_.x + target_.z) * 0.5f / display_.x) * 2.0f - 1.0f;
		rect.centreY = 1.0f - ((target_.y + target_.w) * 0.5f / display_.y) * 2.0f + userLift_ * (th / display_.y) * 2.0f;
		rect.halfHeight = th / display_.y;
		const float margin = kMargin / std::max(userZoom_, 0.1f);

		const auto pos = FrameFullBody(body, a_rot, fr.fTop, fr.fRight, margin, rect);
		if (!pos) return false;
		// relative to where the player stands, so neither idle sway nor the game's camera drags it about
		a_outDelta = *pos - player->GetPosition();
		return true;
	}

	// Picks where the camera stands: in front of the player, else the nearest heading round them
	// whose whole sight line to the framed camera spot is clear of walls. The player turns to face it.
	void PlayerPreview::ChooseView()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) return;
		const RE::NiPoint3 chest = BodyMiddle(player);
		auto*              headNode = Node(player, "NPC Head [Head]");
		const RE::NiPoint3 head = headNode ? headNode->world.translate : chest;
		const float        facing = savedAngleZ_;
		constexpr float    kDeg = kDeg2Rad;
		const float        offsets[] = { 0.0f, 30 * kDeg, -30 * kDeg, 60 * kDeg, -60 * kDeg, 90 * kDeg, -90 * kDeg, 125 * kDeg, -125 * kDeg, 180 * kDeg };

		float bestHeading = facing;
		float bestClear = -1.0f;
		bool  solvable = false;
		for (const float off : offsets) {
			const float   h = facing + off;
			RE::NiPoint3  t;
			RE::NiMatrix3 r;
			FrontView(t, r, chest, h, kFrontPitch);
			RE::NiPoint3 delta;
			if (!SolveFraming(r, delta)) continue;
			solvable = true;
			const RE::NiPoint3 cam = player->GetPosition() + delta;
			// the camera's own width too: a little either side and above
			const RE::NiPoint3 right = RightAxis(r) * 18.0f;
			const RE::NiPoint3 up = UpAxis(r) * 12.0f;
			float clear = std::min({ FirstHit(player, chest, cam), FirstHit(player, head, cam + up), FirstHit(player, chest, cam + right),
				FirstHit(player, chest, cam - right) });
			if (clear >= 0.999f) {
				bestHeading = h;
				bestClear = 1.0f;
				break;
			}
			if (clear > bestClear + 0.05f) {
				bestClear = clear;
				bestHeading = h;
			}
		}
		if (!solvable) return;  // the stage is not known yet; try next frame
		viewChosen_ = true;
		if (bestHeading != facing) {
			logger::info("[PlayerPreview] wall in the way; camera from {:.0f} deg round the player ({}).", (bestHeading - facing) / kDeg,
				bestClear >= 0.999f ? "clear" : "pulled in");
		}
		baseFacing_ = bestHeading;
		facingDirty_ = true;
		FrontView(baseTranslate_, baseRotate_, chest, bestHeading, kFrontPitch);
		TurnActor();
		haveFraming_ = false;  // frame again from the new side
	}

	// Never behind a wall: the camera comes in along its sight line to just short of whatever is in
	// the way (the body is then framed closer, which crops it rather than showing the wall's back).
	RE::NiPoint3 PlayerPreview::ClampToWalls(const RE::NiPoint3& a_pos)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		const RE::NiPoint3 chest = BodyMiddle(player);
		const RE::NiPoint3 to = a_pos - chest;
		const float        len = to.Length();
		if (len < 30.0f) return a_pos;
		float frac = FirstHit(player, chest, a_pos);
		float want = 0.0f;
		if (frac < 1.0f) want = std::max(0.0f, len - std::max(30.0f, frac * len - 15.0f));
		// eased, so it doesn't snap as the camera passes a corner
		wallClamp_ += (want - wallClamp_) * (want > wallClamp_ ? 1.0f : SmoothFactor(6.0f, lastDt_));
		if (wallClamp_ < 0.5f) return a_pos;
		return chest + to * ((len - wallClamp_) / len);
	}

	void PlayerPreview::ApplyNode(float a_dt)
	{
		auto* cam = RE::PlayerCamera::GetSingleton();
		auto* node = cam ? cam->cameraRoot.get() : nullptr;
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!node || !player || !haveBase_) return;

		// composed from where the game left the camera, so frames never stack
		RevertNode();

		if (!viewChosen_) ChooseView();

		// The framing is solved again only when something asks for it (zoom, lift, turn, the stage
		// moving), so the camera holds still instead of following every sway of the idle.
		const bool asked = !haveFraming_ || std::fabs(userZoom_ - solvedZoom_) > 1e-4f || std::fabs(userLift_ - solvedLift_) > 1e-4f ||
		                   std::fabs(userYaw_ - solvedYaw_) > 1e-4f || std::fabs(target_.x - solvedRect_.x) > 0.5f ||
		                   std::fabs(target_.y - solvedRect_.y) > 0.5f || std::fabs(target_.z - solvedRect_.z) > 0.5f ||
		                   std::fabs(target_.w - solvedRect_.w) > 0.5f || framedTicks_ < 10;
		RE::NiPoint3 delta;
		if (asked && SolveFraming(baseRotate_, delta)) {
			targetDelta_ = delta;
			solvedZoom_ = userZoom_;
			solvedLift_ = userLift_;
			solvedYaw_ = userYaw_;
			solvedRect_ = target_;
			if (!haveFraming_) {
				camDelta_ = delta;
				haveFraming_ = true;
			}
			++framedTicks_;
			if (framedTicks_ >= 3) settled_ = true;
		}
		if (!haveFraming_) {
			if (ticks_ > 90) settled_ = true;  // show whatever there is rather than a black stage
			return;
		}
		if (a_dt > 0.0f) camDelta_ += (targetDelta_ - camDelta_) * SmoothFactor(12.0f, a_dt);

		const RE::NiPoint3 t = ClampToWalls(player->GetPosition() + camDelta_);
		nodeOriginalT_ = node->local.translate;
		nodeOriginalR_ = node->local.rotate;
		node->local.translate = t;
		node->local.rotate = baseRotate_;
		nodeAppliedT_ = t;
		nodeAppliedR_ = baseRotate_;
		modifiedRoot_ = node;
		// the whole branch, so the camera under the root moves even when nothing else updates the scene (paused menu)
		RE::NiUpdateData ctx{};
		node->Update(ctx);

		logTimer_ += a_dt;
		if (logTimer_ > 3.0f) {
			logTimer_ = 0.0f;
			logger::debug("[PlayerPreview] framed: delta=({:.0f},{:.0f},{:.0f}) zoom={:.2f} lift={:.2f}", camDelta_.x, camDelta_.y, camDelta_.z,
				userZoom_, userLift_);
		}
	}

	void PlayerPreview::RevertNode()
	{
		auto* applied = std::exchange(modifiedRoot_, nullptr);
		auto* cam = RE::PlayerCamera::GetSingleton();
		auto* node = cam ? cam->cameraRoot.get() : nullptr;
		if (!applied || node != applied) return;
		// the engine can replace position and rotation separately during a camera transition
		const bool restoreT = node->local.translate == nodeAppliedT_;
		const bool restoreR = node->local.rotate == nodeAppliedR_;
		if (restoreT) node->local.translate = nodeOriginalT_;
		if (restoreR) node->local.rotate = nodeOriginalR_;
		if (restoreT || restoreR) {
			RE::NiUpdateData ctx{};
			node->Update(ctx);
		}
	}

	void PlayerPreview::PrepareActor()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cm = RE::ControlMap::GetSingleton();
		if (!player) return;

		savedAngleX_ = player->data.angle.x;
		savedAngleZ_ = player->data.angle.z;
		// Level the look so the head does not stay tilted up or down.
		player->data.angle.x = 0.1f;
		player->Update3DPosition(true);

		if (auto* st = player->AsActorState()) {
			headTrackingSaved_ = st->actorState2.headTracking;
			st->actorState2.headTracking = false;
		}
		if (auto* proc = player->GetActorRuntimeData().currentProcess) proc->ClearActionHeadtrackTarget(true);

		// Neutral face with the eyes open; put back on close.
		faceSaved_ = false;
		if (auto* face = player->GetFaceGenAnimationData()) {
			CopyOut(face->expressionKeyFrame, faceExpression_);
			CopyOut(face->modifierKeyFrame, faceModifier_);
			CopyOut(face->phenomeKeyFrame, facePhoneme_);
			faceExprOverride_ = face->exprOverride;
			faceSaved_ = true;
			// an expression mod's override would stop the reset, so it's lifted for the menu and handed back after
			face->ClearExpressionOverride();
			face->Reset(0.25f, true, true, false, false);
			OpenEyes(face);
			face->eyesBlinkingTimer = 3.0f;
		}

		lockedControls_ = 0;
		if (cm) {
			for (const auto f : kLockFlags) {
				if (cm->AreControlsEnabled(f)) {
					cm->ToggleControls(f, false, false);
					lockedControls_ |= static_cast<std::uint32_t>(f);
				}
			}
		}
		actorPrepared_ = true;
	}

	void PlayerPreview::RestoreActor()
	{
		if (!actorPrepared_) return;
		actorPrepared_ = false;
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (auto* cm = RE::ControlMap::GetSingleton(); cm && lockedControls_) {
			for (const auto f : kLockFlags) {
				if (lockedControls_ & static_cast<std::uint32_t>(f)) cm->ToggleControls(f, true, false);
			}
		}
		lockedControls_ = 0;
		if (!player) return;
		if (auto* face = player->GetFaceGenAnimationData(); face && faceSaved_) {
			CopyIn(face->expressionKeyFrame, faceExpression_);
			CopyIn(face->modifierKeyFrame, faceModifier_);
			CopyIn(face->phenomeKeyFrame, facePhoneme_);
			// never a saved blink, which would leave the eyes half shut until the next one
			OpenEyes(face);
			face->exprOverride = faceExprOverride_;
		}
		faceSaved_ = false;
		if (auto* st = player->AsActorState()) st->actorState2.headTracking = headTrackingSaved_;
		player->data.angle.x = savedAngleX_;
		player->data.angle.z = savedAngleZ_;
		player->Update3DPosition(true);
	}

	void PlayerPreview::AnimateWhilePaused(float a_dt)
	{
		auto* ui = RE::UI::GetSingleton();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!ui || !player || !ui->GameIsPaused()) return;
		if (!Core::ConfigManager::GetSingleton()->Get().inventoryAnimateCharacter) return;
		// cap so one long frame cannot skip the idle far ahead
		player->UpdateAnimation(std::clamp(a_dt, 0.0f, 0.1f));
		if (auto* root = player->Get3D(false)) {
			RE::NiUpdateData data{};
			root->Update(data);
		}
	}
}
