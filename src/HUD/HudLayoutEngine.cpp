#include "HUD/HudLayoutEngine.h"
#include "Core/Config.h"
#include "Utils/FormUtils.h"

namespace Elerium::HUD
{
	namespace
	{
		constexpr std::size_t kMaxUndoDepth = 64;
	}

	HudLayoutEngine* HudLayoutEngine::GetSingleton()
	{
		static HudLayoutEngine instance;
		return &instance;
	}

	std::filesystem::path HudLayoutEngine::GetPresetsDirectory()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "Presets";
	}

	HudWidgetConfig HudLayoutEngine::CreateDefaultWidget(
		WidgetKind       a_kind,
		std::string_view a_id,
		std::string_view a_label,
		int              a_zOrder)
	{
		HudWidgetConfig w;
		w.id = std::string(a_id);
		w.label = std::string(a_label);
		w.kind = a_kind;
		w.zOrder = a_zOrder;
		w.enabled = true;

		switch (a_kind) {
		case WidgetKind::HealthBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -98.0f;
			w.width = 270.0f;
			w.height = 19.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.88f, 0.18f, 0.22f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.58f, 0.09f, 0.14f, 1.0f);
			w.style.pulseWhenLow = true;
			break;
		case WidgetKind::MagickaBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -68.0f;
			w.width = 235.0f;
			w.height = 17.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.20f, 0.56f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.11f, 0.30f, 0.68f, 1.0f);
			w.style.pulseWhenLow = true;
			break;
		case WidgetKind::StaminaBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -39.0f;
			w.width = 235.0f;
			w.height = 17.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.22f, 0.82f, 0.44f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.11f, 0.52f, 0.24f, 1.0f);
			w.style.pulseWhenLow = true;
			break;
		case WidgetKind::ShoutCooldown:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -126.0f;
			w.width = 220.0f;
			w.height = 14.0f;
			w.barShape = BarShape::Skewed;
			w.style.skewDeg = -14.0f;
			w.style.fillColorStart = ImVec4(0.28f, 0.88f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.14f, 0.55f, 0.78f, 1.0f);
			w.style.enablePhantom = false;
			w.visibility.mode = VisibilityMode::WhenDamaged;
			break;
		case WidgetKind::TargetBar:
			w.anchor = AnchorPoint::TopCenter;
			w.offsetX = 0.0f;
			w.offsetY = 82.0f;
			w.width = 360.0f;
			w.height = 20.0f;
			w.barShape = BarShape::Rounded;
			w.style.rounding = 4.0f;
			w.style.fillColorStart = ImVec4(0.88f, 0.22f, 0.22f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.56f, 0.10f, 0.14f, 1.0f);
			w.textLayout = TextLayout::InsideSplit;
			w.visibility.mode = VisibilityMode::HasTarget;
			break;
		case WidgetKind::CompassStrip:
			w.anchor = AnchorPoint::TopCenter;
			w.offsetX = 0.0f;
			w.offsetY = 22.0f;
			w.width = 440.0f;
			w.height = 42.0f;
			w.textLayout = TextLayout::InsideCenter;
			w.style.fillColorStart = ImVec4(0.22f, 0.80f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.96f, 0.66f, 0.22f, 1.0f);
			break;
		case WidgetKind::StealthIndicator:
			w.anchor = AnchorPoint::Center;
			w.offsetX = 0.0f;
			w.offsetY = 72.0f;
			w.width = 160.0f;
			w.height = 22.0f;
			w.textLayout = TextLayout::InsideCenter;
			w.style.fillColorStart = ImVec4(0.28f, 0.85f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.95f, 0.28f, 0.26f, 1.0f);
			w.visibility.mode = VisibilityMode::Sneaking;
			break;
		case WidgetKind::ActiveEffectsList:
			w.anchor = AnchorPoint::TopRight;
			w.offsetX = -26.0f;
			w.offsetY = 24.0f;
			w.width = 225.0f;
			w.height = 170.0f;
			w.style.fillColorStart = ImVec4(0.24f, 0.82f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.94f, 0.34f, 0.30f, 1.0f);
			w.visibility.mode = VisibilityMode::HasActiveEffects;
			break;
		case WidgetKind::EquipmentSummary:
			w.anchor = AnchorPoint::BottomRight;
			w.offsetX = -28.0f;
			w.offsetY = -36.0f;
			w.width = 260.0f;
			w.height = 68.0f;
			w.style.fillColorStart = ImVec4(0.24f, 0.82f, 0.96f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.96f, 0.66f, 0.22f, 1.0f);
			w.visibility.mode = VisibilityMode::WeaponDrawn;
			break;
		case WidgetKind::PlayerInfoClock:
			w.anchor = AnchorPoint::TopLeft;
			w.offsetX = 28.0f;
			w.offsetY = 24.0f;
			w.width = 230.0f;
			w.height = 64.0f;
			w.style.fillColorStart = ImVec4(0.96f, 0.72f, 0.26f, 1.0f);
			break;
		case WidgetKind::CustomGlobalBar:
			w.anchor = AnchorPoint::BottomLeft;
			w.offsetX = 42.0f;
			w.offsetY = -152.0f;
			w.width = 220.0f;
			w.height = 14.0f;
			w.style.fillColorStart = ImVec4(0.96f, 0.66f, 0.22f, 1.0f);
			w.style.fillColorEnd = ImVec4(0.75f, 0.38f, 0.10f, 1.0f);
			w.customGlobalEdid = "TimeScale";
			w.customMin = 0.0f;
			w.customMax = 40.0f;
			break;
		case WidgetKind::PerfStats:
			w.anchor = AnchorPoint::TopLeft;
			w.offsetX = 28.0f;
			w.offsetY = 98.0f;
			w.width = 230.0f;
			w.height = 46.0f;
			w.enabled = false;
			w.style.fillColorStart = ImVec4(0.34f, 0.85f, 0.52f, 1.0f);
			break;
		}
		return w;
	}

	HudPreset HudLayoutEngine::CreateDefaultPreset()
	{
		HudPreset p;
		p.name = "EleriumDefault";
		p.author = "Elerium UI";
		p.savedAt = FormUtils::FormatTimestampNow();
		p.widgets = {
			CreateDefaultWidget(WidgetKind::HealthBar, "player_hp", "Health", 10),
			CreateDefaultWidget(WidgetKind::MagickaBar, "player_mp", "Magicka", 11),
			CreateDefaultWidget(WidgetKind::StaminaBar, "player_sp", "Stamina", 12),
			CreateDefaultWidget(WidgetKind::ShoutCooldown, "player_shout", "Shout", 13),
			CreateDefaultWidget(WidgetKind::CompassStrip, "compass_main", "Compass", 20),
			CreateDefaultWidget(WidgetKind::TargetBar, "target_bar", "Target", 25),
			CreateDefaultWidget(WidgetKind::StealthIndicator, "stealth_eye", "Stealth", 30),
			CreateDefaultWidget(WidgetKind::ActiveEffectsList, "active_effects", "Active Effects", 35),
			CreateDefaultWidget(WidgetKind::EquipmentSummary, "equipped_gear", "Equipped", 40),
			CreateDefaultWidget(WidgetKind::PlayerInfoClock, "info_clock", "Character Info", 45),
			CreateDefaultWidget(WidgetKind::PerfStats, "perf_stats", "Performance", 50)
		};
		return p;
	}

	HudPreset HudLayoutEngine::CreateMinimalistCenterPreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "MinimalistCenter";
		p.vanillaHud.hideHealth = true;
		p.vanillaHud.hideMagicka = true;
		p.vanillaHud.hideStamina = true;
		p.vanillaHud.hideCompass = true;
		p.vanillaHud.hideStealth = true;

		for (auto& w : p.widgets) {
			w.barShape = BarShape::Sharp;
			w.style.skewDeg = 0.0f;
			w.style.rounding = 2.0f;
			if (w.kind == WidgetKind::HealthBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 0.0f;
				w.offsetY = -66.0f;
				w.width = 280.0f;
				w.height = 12.0f;
				w.fillDir = FillDirection::CenterOut;
				w.visibility.mode = VisibilityMode::InCombatOrDamaged;
			} else if (w.kind == WidgetKind::MagickaBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = -148.0f;
				w.offsetY = -44.0f;
				w.width = 210.0f;
				w.height = 10.0f;
				w.fillDir = FillDirection::RightToLeft;
				w.visibility.mode = VisibilityMode::InCombatOrDamaged;
			} else if (w.kind == WidgetKind::StaminaBar) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 148.0f;
				w.offsetY = -44.0f;
				w.width = 210.0f;
				w.height = 10.0f;
				w.visibility.mode = VisibilityMode::InCombatOrDamaged;
			} else if (w.kind == WidgetKind::ShoutCooldown) {
				w.anchor = AnchorPoint::BottomCenter;
				w.offsetX = 0.0f;
				w.offsetY = -24.0f;
				w.width = 180.0f;
				w.height = 8.0f;
			} else if (w.kind == WidgetKind::PlayerInfoClock || w.kind == WidgetKind::EquipmentSummary) {
				w.visibility.mode = VisibilityMode::WeaponDrawn;
			}
		}
		return p;
	}

	HudPreset HudLayoutEngine::CreateUltrawideSafePreset()
	{
		HudPreset p = CreateDefaultPreset();
		p.name = "UltrawideSafe";
		p.safeZoneMarginX = 0.14f;
		p.safeZoneMarginY = 0.03f;
		return p;
	}

	void HudLayoutEngine::EnsureBuiltInPresetsExist()
	{
		const auto dir = GetPresetsDirectory();
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);

		auto ensureFile = [&](const HudPreset& a_preset) {
			const auto path = dir / FormUtils::Utf8ToPath(a_preset.name + ".json");
			if (!std::filesystem::exists(path, ec)) {
				FormUtils::WriteTextFileAtomic(path, PresetToJson(a_preset).dump(2));
			}
		};

		ensureFile(CreateDefaultPreset());
		ensureFile(CreateMinimalistCenterPreset());
		ensureFile(CreateUltrawideSafePreset());
	}

	void HudLayoutEngine::LoadActivePresetFromConfig()
	{
		EnsureBuiltInPresetsExist();
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		std::string msg;
		if (!LoadPreset(cfg.activePreset, msg)) {
			std::unique_lock lk(mutex_);
			preset_ = CreateDefaultPreset();
			UpdateCustomGlobalListLocked();
		}
		logger::info("[HudLayoutEngine] Loaded preset '{}' ({} widgets).",
			preset_.name, preset_.widgets.size());
	}

	void HudLayoutEngine::UpdateCustomGlobalListLocked()
	{
		cachedCustomEdids_.clear();
		for (const auto& w : preset_.widgets) {
			if (w.enabled && w.kind == WidgetKind::CustomGlobalBar && !w.customGlobalEdid.empty()) {
				cachedCustomEdids_.push_back(w.customGlobalEdid);
			}
		}
	}

	void HudLayoutEngine::PushUndoLocked()
	{
		undoStack_.push_back(preset_);
		if (undoStack_.size() > kMaxUndoDepth) {
			undoStack_.erase(undoStack_.begin());
		}
		redoStack_.clear();
	}

	HudPreset HudLayoutEngine::GetPresetCopy() const
	{
		std::shared_lock lk(mutex_);
		return preset_;
	}

	void HudLayoutEngine::WithPresetWrite(const std::function<void(HudPreset&)>& a_mutator, bool a_pushUndo)
	{
		if (!a_mutator) return;
		{
			std::unique_lock lk(mutex_);
			if (a_pushUndo) PushUndoLocked();
			a_mutator(preset_);
			UpdateCustomGlobalListLocked();
		}
		MarkPresetDirty();
	}

	bool HudLayoutEngine::HasCustomGlobalWidgets() const
	{
		std::shared_lock lk(mutex_);
		return !cachedCustomEdids_.empty();
	}

	std::vector<std::string> HudLayoutEngine::GetCustomGlobalEdids() const
	{
		std::shared_lock lk(mutex_);
		return cachedCustomEdids_;
	}

	VanillaHudFlags HudLayoutEngine::GetVanillaFlags() const
	{
		std::shared_lock lk(mutex_);
		return preset_.vanillaHud;
	}

	void HudLayoutEngine::PushUndoSnapshot()
	{
		std::unique_lock lk(mutex_);
		PushUndoLocked();
	}

	bool HudLayoutEngine::Undo()
	{
		{
			std::unique_lock lk(mutex_);
			if (undoStack_.empty()) return false;
			redoStack_.push_back(preset_);
			preset_ = std::move(undoStack_.back());
			undoStack_.pop_back();
			UpdateCustomGlobalListLocked();
		}
		MarkPresetDirty();
		return true;
	}

	bool HudLayoutEngine::Redo()
	{
		{
			std::unique_lock lk(mutex_);
			if (redoStack_.empty()) return false;
			undoStack_.push_back(preset_);
			preset_ = std::move(redoStack_.back());
			redoStack_.pop_back();
			UpdateCustomGlobalListLocked();
		}
		MarkPresetDirty();
		return true;
	}

	bool HudLayoutEngine::CanUndo() const
	{
		std::shared_lock lk(mutex_);
		return !undoStack_.empty();
	}

	bool HudLayoutEngine::CanRedo() const
	{
		std::shared_lock lk(mutex_);
		return !redoStack_.empty();
	}

	std::string HudLayoutEngine::GetSelectedWidgetId() const
	{
		std::shared_lock lk(mutex_);
		return selectedId_;
	}

	void HudLayoutEngine::SetSelectedWidgetId(std::string_view a_id)
	{
		std::unique_lock lk(mutex_);
		selectedId_ = std::string(a_id);
	}

	std::string HudLayoutEngine::AddWidget(WidgetKind a_kind)
	{
		std::string newId;
		{
			std::unique_lock lk(mutex_);
			PushUndoLocked();
			int maxZ = 0;
			std::unordered_set<std::string> ids;
			for (const auto& w : preset_.widgets) {
				maxZ = std::max(maxZ, w.zOrder);
				ids.insert(w.id);
			}
			for (int n = 1; n < 999; ++n) {
				const auto cand = std::format("widget_{}_{}", static_cast<int>(a_kind), n);
				if (!ids.contains(cand)) {
					newId = cand;
					break;
				}
			}
			auto created = CreateDefaultWidget(a_kind, newId, WidgetKindName(a_kind), maxZ + 1);
			created.anchor = AnchorPoint::Center;
			created.offsetX = 0.0f;
			created.offsetY = 0.0f;
			created.enabled = true;
			preset_.widgets.push_back(std::move(created));
			selectedId_ = newId;
			UpdateCustomGlobalListLocked();
		}
		MarkPresetDirty();
		return newId;
	}

	std::string HudLayoutEngine::DuplicateSelectedWidget()
	{
		std::string newId;
		{
			std::unique_lock lk(mutex_);
			const auto it = std::ranges::find_if(preset_.widgets, [&](const HudWidgetConfig& w) {
				return w.id == selectedId_;
			});
			if (it == preset_.widgets.end()) return {};
			PushUndoLocked();

			std::unordered_set<std::string> ids;
			int maxZ = 0;
			for (const auto& w : preset_.widgets) {
				ids.insert(w.id);
				maxZ = std::max(maxZ, w.zOrder);
			}
			for (int n = 2; n < 999; ++n) {
				const auto cand = std::format("{}_{}", it->id, n);
				if (!ids.contains(cand)) {
					newId = cand;
					break;
				}
			}
			HudWidgetConfig copy = *it;
			copy.id = newId;
			copy.label += " Copy";
			copy.offsetX += 18.0f;
			copy.offsetY += 18.0f;
			copy.zOrder = maxZ + 1;
			preset_.widgets.push_back(std::move(copy));
			selectedId_ = newId;
			UpdateCustomGlobalListLocked();
		}
		MarkPresetDirty();
		return newId;
	}

	bool HudLayoutEngine::DeleteSelectedWidget()
	{
		bool deleted = false;
		{
			std::unique_lock lk(mutex_);
			const auto it = std::ranges::find_if(preset_.widgets, [&](const HudWidgetConfig& w) {
				return w.id == selectedId_;
			});
			if (it == preset_.widgets.end()) return false;
			PushUndoLocked();
			preset_.widgets.erase(it);
			selectedId_ = preset_.widgets.empty() ? std::string{} : preset_.widgets.front().id;
			UpdateCustomGlobalListLocked();
			deleted = true;
		}
		if (deleted) MarkPresetDirty();
		return deleted;
	}

	bool HudLayoutEngine::MoveSelectedZOrder(int a_delta)
	{
		bool moved = false;
		{
			std::unique_lock lk(mutex_);
			for (auto& w : preset_.widgets) {
				if (w.id == selectedId_) {
					PushUndoLocked();
					w.zOrder += a_delta;
					moved = true;
					break;
				}
			}
		}
		if (moved) MarkPresetDirty();
		return moved;
	}

	bool HudLayoutEngine::ReparentWidgetAnchor(std::string_view a_id, AnchorPoint a_newAnchor, ImVec2 a_dispSize)
	{
		if (a_dispSize.x <= 1.0f || a_dispSize.y <= 1.0f) return false;
		bool changed = false;
		{
			std::unique_lock lk(mutex_);
			for (auto& w : preset_.widgets) {
				if (w.id == a_id && w.anchor != a_newAnchor) {
					PushUndoLocked();
					const auto oldRect = ComputeWidgetRect(w, a_dispSize, preset_.safeZoneMarginX, preset_.safeZoneMarginY);
					w.anchor = a_newAnchor;
					const ImVec2 newOff = ComputeOffsetForTopLeft(
						w, oldRect.min, a_dispSize, preset_.safeZoneMarginX, preset_.safeZoneMarginY);
					w.offsetX = newOff.x;
					w.offsetY = newOff.y;
					changed = true;
					break;
				}
			}
		}
		if (changed) MarkPresetDirty();
		return changed;
	}

	bool HudLayoutEngine::NudgeSelectedWidget(float a_dx, float a_dy)
	{
		bool nudged = false;
		{
			std::unique_lock lk(mutex_);
			for (auto& w : preset_.widgets) {
				if (w.id == selectedId_ && !w.locked) {
					PushUndoLocked();
					w.offsetX += a_dx;
					w.offsetY += a_dy;
					nudged = true;
					break;
				}
			}
		}
		if (nudged) MarkPresetDirty();
		return nudged;
	}

	bool HudLayoutEngine::SavePreset(std::string_view a_name, std::string& a_outMsg)
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) {
			a_outMsg = "Empty preset name.";
			return false;
		}
		HudPreset copy;
		{
			std::unique_lock lk(mutex_);
			preset_.name = clean;
			preset_.savedAt = FormUtils::FormatTimestampNow();
			copy = preset_;
		}
		const auto path = GetPresetsDirectory() / FormUtils::Utf8ToPath(clean + ".json");
		if (!FormUtils::WriteTextFileAtomic(path, PresetToJson(copy).dump(2))) {
			a_outMsg = "Failed to save preset file.";
			return false;
		}
		Core::ConfigManager::GetSingleton()->Update([clean](Core::PluginConfig& c) {
			c.activePreset = clean;
		});
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
		dirty_.store(false, std::memory_order_release);
		a_outMsg = std::format("Saved '{}' ({} widgets).", clean, copy.widgets.size());
		return true;
	}

	bool HudLayoutEngine::LoadPreset(std::string_view a_name, std::string& a_outMsg)
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) {
			a_outMsg = "Empty preset name.";
			return false;
		}
		const auto path = GetPresetsDirectory() / FormUtils::Utf8ToPath(clean + ".json");
		std::ifstream ifs(path, std::ios::binary);
		if (!ifs.is_open()) {
			a_outMsg = std::format("Preset '{}' not found.", clean);
			return false;
		}
		std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
		const auto root = nlohmann::json::parse(raw, nullptr, false, true);
		if (!root.is_object()) {
			a_outMsg = std::format("Invalid JSON in preset '{}'.", clean);
			return false;
		}
		HudPreset loaded = PresetFromJson(root, clean);
		if (loaded.widgets.empty()) {
			a_outMsg = std::format("Preset '{}' has no widgets.", clean);
			return false;
		}
		{
			std::unique_lock lk(mutex_);
			PushUndoLocked();
			preset_ = std::move(loaded);
			selectedId_ = preset_.widgets.front().id;
			UpdateCustomGlobalListLocked();
		}
		Core::ConfigManager::GetSingleton()->Update([clean](Core::PluginConfig& c) {
			c.activePreset = clean;
		});
		dirty_.store(false, std::memory_order_release);
		a_outMsg = std::format("Loaded '{}' ({} widgets).", clean, preset_.widgets.size());
		return true;
	}

	bool HudLayoutEngine::DeletePreset(std::string_view a_name)
	{
		const std::string clean = FormUtils::SanitizeFilename(a_name);
		if (clean.empty()) return false;
		std::error_code ec;
		return std::filesystem::remove(GetPresetsDirectory() / FormUtils::Utf8ToPath(clean + ".json"), ec);
	}

	std::vector<std::string> HudLayoutEngine::ListPresets() const
	{
		std::vector<std::string> out;
		const auto dir = GetPresetsDirectory();
		std::error_code ec;
		if (!std::filesystem::exists(dir, ec)) return out;
		for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
			if (ec || !e.is_regular_file(ec)) continue;
			if (FormUtils::EndsWithIgnoreCase(FormUtils::PathToUtf8(e.path().extension()), ".json")) {
				out.push_back(FormUtils::PathToUtf8(e.path().stem()));
			}
		}
		std::ranges::sort(out, [](const std::string& a, const std::string& b) {
			return FormUtils::ToLower(a) < FormUtils::ToLower(b);
		});
		return out;
	}

	PreviewTelemetryState HudLayoutEngine::GetPreviewState() const
	{
		std::shared_lock lk(mutex_);
		return previewState_;
	}

	void HudLayoutEngine::SetPreviewState(const PreviewTelemetryState& a_state)
	{
		std::unique_lock lk(mutex_);
		previewState_ = a_state;
	}

	void HudLayoutEngine::MarkPresetDirty()
	{
		{
			std::unique_lock lk(mutex_);
			lastDirtyAt_ = std::chrono::steady_clock::now();
		}
		dirty_.store(true, std::memory_order_release);
	}

	void HudLayoutEngine::MaybeAutoSavePreset()
	{
		if (!dirty_.load(std::memory_order_acquire)) return;
		std::chrono::steady_clock::time_point last;
		{
			std::shared_lock lk(mutex_);
			last = lastDirtyAt_;
		}
		if (std::chrono::steady_clock::now() - last >= std::chrono::milliseconds(600)) {
			FlushPresetIfDirty();
		}
	}

	void HudLayoutEngine::FlushPresetIfDirty()
	{
		if (!dirty_.exchange(false, std::memory_order_acq_rel)) return;
		const auto p = GetPresetCopy();
		const std::string clean = FormUtils::SanitizeFilename(p.name.empty() ? "EleriumDefault" : p.name);
		const auto path = GetPresetsDirectory() / FormUtils::Utf8ToPath(clean + ".json");
		FormUtils::WriteTextFileAtomic(path, PresetToJson(p).dump(2));
	}
}
