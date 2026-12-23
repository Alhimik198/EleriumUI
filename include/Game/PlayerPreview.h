#pragma once

// Shows the player character in the centre of the Elerium inventory.
// The world keeps rendering behind our (paused) menu, so the camera is placed in front of the
// player and framed so the body lands exactly in the window's "stage" rect. The camera pose is
// solved in closed form from the head/pelvis/floor points and the view frustum (the body framing
// of Show Player In Inventory / FLICK, GPL-3, ported) and written to the camera root, so there is
// no feedback loop to oscillate. Everything is restored when the menu closes. Main thread only.

namespace Elerium::Game
{
	class PlayerPreview
	{
	public:
		static PlayerPreview* GetSingleton();

		// Third-person camera update hook: re-applies the framed pose after the game places the
		// camera (only matters while time runs under the menu, e.g. with Skyrim Souls).
		static void InstallHooks();

		void Begin();           // menu shown
		void End();             // menu hidden (restores the camera)
		void Tick(float a_dt);  // every menu frame (AdvanceMovie)
		// Something was put on or taken off: with the game paused the new piece's model is not
		// always attached (or the body part it covers stays hidden), so the 3D is rebuilt shortly after.
		void OnEquipChanged() noexcept { if (active_) modelRefreshIn_ = std::max(modelRefreshIn_, 0.15f); }

		// Stage rect in screen pixels and the display size (from the ImGui window).
		void SetTarget(const ImVec4& a_rect, ImVec2 a_display);
		// Drag on the stage turns the character (not the camera), as in the original mod.
		void AddYaw(float a_rad) noexcept { userYaw_ += a_rad; }
		void ResetYaw() noexcept
		{
			userYaw_ = 0.0f;
			userZoom_ = 1.0f;
			userLift_ = 0.0f;
		}
		// Wheel over the stage: > 1 shows the character bigger. Lift moves them up/down (stage fraction).
		void AddZoom(float a_steps) noexcept { userZoom_ = std::clamp(userZoom_ * (1.0f + a_steps * 0.08f), 0.6f, 2.6f); }
		void AddLift(float a_frac) noexcept { userLift_ = std::clamp(userLift_ + a_frac, -0.6f, 0.6f); }

		// True while the camera is (being) pointed at the player; the window then leaves the
		// stage transparent.
		bool IsActive() const noexcept { return active_; }
		bool IsSettled() const noexcept { return active_ && settled_; }

		void OnThirdPersonUpdate(RE::TESCameraState* a_state);

	private:
		PlayerPreview() = default;

		bool Eligible(const char** a_why) const;
		void PrepareActor();
		void RestoreActor();
		void AnimateWhilePaused(float a_dt);
		void TurnActor();
		void PlaceBase();
		bool SolveFraming(const RE::NiMatrix3& a_rot, RE::NiPoint3& a_outDelta);
		void ChooseView();
		RE::NiPoint3 ClampToWalls(const RE::NiPoint3& a_pos);
		void ApplyNode(float a_dt);
		void RevertNode();
		void UpdateObstructions(float a_dt);
		void RestoreObstructions();
		// A soft light next to the camera, so the character is not in the dark at night.
		void AddPreviewLight();
		void UpdatePreviewLight(float a_dt);
		void RemovePreviewLight();

		std::uint64_t lastRebuild_{ 0 };
		int           rebuilds_{ 0 };
		bool  active_{ false };
		std::recursive_mutex mtx_;  // End() updates the camera, whose hook comes back here on the same thread
		bool  settled_{ false };
		bool  wasFirstPerson_{ false };
		int   ticks_{ 0 };
		int   framedTicks_{ 0 };
		float logTimer_{ 0.0f };

		// the actor as the menu found them
		float savedAngleX_{ 0.0f };
		float savedAngleZ_{ 0.0f };
		float savedFOV_{ 0.0f };
		bool  actorPrepared_{ false };
		bool  headTrackingSaved_{ false };

		// Face as it was when the menu opened. Expression mods run on Papyrus, which stops while
		// paused, so a face caught mid-blink would hold; it is made neutral for the menu instead.
		std::vector<float> faceExpression_;
		std::vector<float> faceModifier_;
		std::vector<float> facePhoneme_;
		bool               faceExprOverride_{ false };
		bool               faceSaved_{ false };

		// controls we switched off (POV switch / wheel zoom / looking)
		std::uint32_t lockedControls_{ 0 };

		// held camera: rotation fixed in front of the player as the menu opened, position solved by
		// the framing relative to where the player stands (anchor), eased towards each new solution
		bool          haveBase_{ false };
		RE::NiMatrix3 baseRotate_{};
		RE::NiPoint3  baseTranslate_{};
		bool          haveFraming_{ false };
		bool          viewChosen_{ false };
		RE::NiPoint3  camDelta_{};
		RE::NiPoint3  targetDelta_{};
		ImVec4        solvedRect_{ 0, 0, 0, 0 };
		float         solvedZoom_{ 1.0f };
		float         solvedLift_{ 0.0f };
		float         solvedYaw_{ 0.0f };
		float         wallClamp_{ 0.0f };  // eased distance the camera is pulled in by a wall

		// what the game had in the camera root, put back before every apply and on close
		RE::NiAVObject* modifiedRoot_{ nullptr };
		RE::NiPoint3    nodeOriginalT_{};
		RE::NiMatrix3   nodeOriginalR_{};
		RE::NiPoint3    nodeAppliedT_{};
		RE::NiMatrix3   nodeAppliedR_{};

		float  userYaw_{ 0.0f };
		float  appliedYaw_{ 0.0f };
		float  baseFacing_{ 0.0f };  // which way the player faces the camera (front, or a clear front corner)
		bool   facingDirty_{ true };

		// what stood between the camera and the player, culled for the menu and shown again after
		struct Hidden
		{
			RE::ObjectRefHandle           ref;
			RE::NiPointer<RE::NiAVObject> node;
			bool                          wasCulled{ false };
		};
		std::vector<Hidden> hidden_;
		float               obstructionTimer_{ 0.0f };
		int                 openingChecks_{ 0 };
		float  userZoom_{ 1.0f };
		float  userLift_{ 0.0f };
		ImVec4 target_{ 0, 0, 0, 0 };
		ImVec2 display_{ 0, 0 };
		float  lastDt_{ 0.016f };
		float  modelRefreshIn_{ -1.0f };

		RE::NiPointer<RE::NiPointLight> light_;
		float                           lightIntensity_{ 0.0f };  // eased towards the setting
		float                           lightCfgTimer_{ 0.0f };
		float                           lightTarget_{ 0.0f };
	};
}
