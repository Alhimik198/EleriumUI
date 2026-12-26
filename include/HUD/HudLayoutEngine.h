#pragma once

#include <span>

#include "HUD/HudTypes.h"

namespace Elerium::HUD
{
	struct PreviewTelemetryState
	{
		float hpPct{ 0.72f };
		float mpPct{ 0.58f };
		float spPct{ 0.84f };
		float shoutSec{ 12.0f };
		float targetPct{ 0.46f };
		float sneakLevel{ 65.0f };
		bool  targetBoss{ true };
		bool  targetHostile{ true };
	};

	struct PublishedPreset
	{
		HudPreset                preset;
		std::vector<std::size_t> sortedIndices;
		std::uint64_t            revision{ 0 };
		bool                     needsWorldActors{ false };
		bool                     needsCompanions{ false };
		bool                     needsBoss{ false };
		bool                     needsCompass{ false };
		CompassOptions           activeCompassOpts{};
	};

	class HudLayoutEngine
	{
	public:
		static HudLayoutEngine* GetSingleton();

		void EnsureBuiltInPresetsExist();
		void LoadActivePresetFromConfig();

		// Lock-free-ish shared snapshot copy (no deep preset clone, pre-sorted zOrder)
		std::shared_ptr<const PublishedPreset> GetPublished() const;
		HudPreset                              GetPresetCopy() const;
		void                                   WithPresetWrite(const std::function<void(HudPreset&)>& a_mutator, bool a_pushUndo = true);
		bool                                   HasCustomGlobalWidgets() const;
		std::vector<std::string>               GetCustomGlobalEdids() const;
		VanillaHudFlags                        GetVanillaFlags() const;
		TweenLayout                            GetTweenLayout() const;
		SleepWaitLayout                        GetSleepWaitLayout() const;

		// Undo / Redo
		void PushUndoSnapshot();
		bool Undo();
		bool Redo();
		bool CanUndo() const;
		bool CanRedo() const;

		// Selection & widget editing helpers
		std::string GetSelectedWidgetId() const;
		void        SetSelectedWidgetId(std::string_view a_id);
		std::string AddWidget(WidgetKind a_kind);
		std::string DuplicateSelectedWidget();
		bool        DeleteSelectedWidget();
		bool        MoveSelectedZOrder(int a_delta);
		bool        ReparentWidgetAnchor(std::string_view a_id, AnchorPoint a_newAnchor, ImVec2 a_dispSize);
		bool        NudgeSelectedWidget(float a_dx, float a_dy);
		bool        FlipSelectedOrientation();
		std::string ExportSelectedWidgetJson() const;
		bool        ImportWidgetFromJson(std::string_view a_json, std::string& a_outMsg);

		// Skins & Presets CRUD
		bool                     ApplySkinPack(std::string_view a_skinName, std::string& a_outMsg);
		// adds the widget kinds the active preset lacks (in its skin, off-screen-safe defaults); returns how many
		int                      AddMissingWidgets(std::string& a_outMsg);
		// things on the screen (health, compass...): drawn by Elerium's widgets of the kind or not, and the game's
		// own element hidden or not. One undo step for all of a_changes.
		struct ScreenChange
		{
			std::optional<WidgetKind> kind;  // null: Elerium has none of its own
			bool                      ours{ false };
			bool VanillaHudFlags::*   gameFlag{ nullptr };
			bool                      hideGame{ false };
		};
		void                     SetScreenElements(std::span<const ScreenChange> a_changes);
		bool                     SavePreset(std::string_view a_name, std::string& a_outMsg);
		bool                     LoadPreset(std::string_view a_name, std::string& a_outMsg);
		// a preset file read without making it active (the setup wizard's preview)
		bool                     PeekPreset(std::string_view a_name, HudPreset& a_out, std::string& a_outMsg) const;
		// a preset made ready to draw (sorted, its needs worked out), as the active one is published
		static std::shared_ptr<const PublishedPreset> BuildPublished(const HudPreset& a_preset);
		bool                     DeletePreset(std::string_view a_name);  // not a ready-made one
		bool                     IsStockPreset(std::string_view a_name) const;  // ready-made: never written over
		bool                     RestoreOriginal(std::string& a_outMsg);  // the active copy looks again as the preset it was made from
		bool                     CanResetWidget() const;                  // the selected widget is in the preset this one was made from
		bool                     ResetSelectedWidget();                   // ...and goes back to how it is there
		std::vector<std::string> ListPresets() const;
		void                     InvalidatePresetList();

		void                   SetPreviewMode(bool a_enabled) { previewMode_.store(a_enabled, std::memory_order_release); }
		bool                   IsPreviewMode() const noexcept { return previewMode_.load(std::memory_order_acquire); }
		PreviewTelemetryState  GetPreviewState() const;
		void                   SetPreviewState(const PreviewTelemetryState& a_state);

		void MarkPresetDirty();  // the preset changed: saved shortly after (a ready-made one becomes the player's copy first)
		void MaybeAutoSavePreset();
		void FlushPresetIfDirty();

		static HudPreset             CreateDefaultPreset();
		static HudPreset             CreateMinimalistCenterPreset();
		static HudPreset             CreateUltrawideSafePreset();
		static HudPreset             CreateVerticalSidebarsPreset();
		static HudPreset             CreateMageArcanePreset();
		static HudPreset             CreateStealthArcherPreset();
		static HudPreset             CreateDiabloOrbsPreset();
		static HudPreset             CreateSoulsLikePreset();
		static HudPreset             CreateNeonPulsePreset();
		static HudPreset             CreateDwemerGaugesPreset();
		static HudPreset             CreateFrostAuroraPreset();
		static HudPreset             CreateRoyalGlassPreset();
		static HudPreset             CreateDaedricPreset();
		static HudPreset             CreateEmberSunsetPreset();
		static std::vector<HudPreset> CreateGameStylePresets();
		static void                   ArrangeGameStyleExtras(HudPreset& a_p, int a_layout, float a_otherW, float a_otherH, bool a_cross);
		static HudWidgetConfig       CreateDefaultWidget(WidgetKind a_kind, std::string_view a_id, std::string_view a_label, int a_zOrder);
		static std::filesystem::path GetPresetsDirectory();

	private:
		HudLayoutEngine() = default;

		void PushUndoLocked();
		// What of other mods is hidden or moved: the player's choice, the same with every preset. Kept in
		// other_huds.json in the player's folder; taken once from the presets, which carried it before.
		void PutOthersLocked();   // into preset_, after another preset has come
		void KeepOthersLocked();  // out of preset_, when it was changed there
		std::vector<std::string>       othersHidden_;
		std::vector<ExternalTransform> othersMoved_;
		bool                           othersRead_{ false };
		void PublishLocked();
		void ScheduleSave();
		void AfterStep(const HudPreset& a_from);  // an undo / redo step was taken
		std::string OwnCopyName(const std::string& a_base) const;
		void UseAsActive(const std::string& a_name);

		mutable std::shared_mutex               mutex_;
		HudPreset                               preset_{};
		std::shared_ptr<const PublishedPreset>  published_;
		std::uint64_t                           revision_{ 0 };
		std::vector<HudPreset>                  undoStack_;
		std::vector<HudPreset>                  redoStack_;
		std::string                             selectedId_;
		std::vector<std::string>                cachedCustomEdids_;

		mutable std::mutex                      listMutex_;
		mutable std::vector<std::string>        cachedPresetList_;
		mutable bool                            presetListValid_{ false };
		mutable std::map<std::string, bool>     stockKnown_;  // by lower-case name (reading every file is slow); listMutex_

		std::map<WidgetKind, std::vector<std::string>> parkedWidgets_;  // switched off by SetScreenElement: these come back; mutex_

		// the copy the last change made of a ready-made preset (base, copy): undoing that change and making
		// another goes on with the same copy. Cleared by a load. mutex_
		std::string                             copyBase_, copyName_;
		mutable std::string                     originName_;  // basedOn, read once for ResetSelectedWidget; mutex_
		mutable std::shared_ptr<const HudPreset> origin_;

		std::atomic<bool>                       previewMode_{ false };
		PreviewTelemetryState                   previewState_{};

		std::atomic<bool>                       dirty_{ false };
		std::chrono::steady_clock::time_point   lastDirtyAt_{};
	};
}
