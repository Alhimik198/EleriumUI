#pragma once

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

	class HudLayoutEngine
	{
	public:
		static HudLayoutEngine* GetSingleton();

		void EnsureBuiltInPresetsExist();
		void LoadActivePresetFromConfig();

		HudPreset                    GetPresetCopy() const;
		void                         WithPresetWrite(const std::function<void(HudPreset&)>& a_mutator, bool a_pushUndo = true);
		bool                         HasCustomGlobalWidgets() const;
		std::vector<std::string>     GetCustomGlobalEdids() const;
		VanillaHudFlags              GetVanillaFlags() const;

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

		// Presets CRUD
		bool                     SavePreset(std::string_view a_name, std::string& a_outMsg);
		bool                     LoadPreset(std::string_view a_name, std::string& a_outMsg);
		bool                     DeletePreset(std::string_view a_name);
		std::vector<std::string> ListPresets() const;

		void                   SetPreviewMode(bool a_enabled) { previewMode_.store(a_enabled, std::memory_order_release); }
		bool                   IsPreviewMode() const noexcept { return previewMode_.load(std::memory_order_acquire); }
		PreviewTelemetryState  GetPreviewState() const;
		void                   SetPreviewState(const PreviewTelemetryState& a_state);

		void MarkPresetDirty();
		void MaybeAutoSavePreset();
		void FlushPresetIfDirty();

		static HudPreset             CreateDefaultPreset();
		static HudPreset             CreateMinimalistCenterPreset();
		static HudPreset             CreateUltrawideSafePreset();
		static HudWidgetConfig       CreateDefaultWidget(WidgetKind a_kind, std::string_view a_id, std::string_view a_label, int a_zOrder);
		static std::filesystem::path GetPresetsDirectory();

	private:
		HudLayoutEngine() = default;

		void PushUndoLocked();
		void UpdateCustomGlobalListLocked();

		mutable std::shared_mutex              mutex_;
		HudPreset                              preset_{};
		std::vector<HudPreset>                 undoStack_;
		std::vector<HudPreset>                 redoStack_;
		std::string                            selectedId_;
		std::vector<std::string>               cachedCustomEdids_;

		std::atomic<bool>                      previewMode_{ false };
		PreviewTelemetryState                  previewState_{};

		std::atomic<bool>                      dirty_{ false };
		std::chrono::steady_clock::time_point  lastDirtyAt_{};
	};
}
