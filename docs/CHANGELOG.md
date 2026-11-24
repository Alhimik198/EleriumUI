# Changelog

## [0.3.0] - 2026-11-24
### Added
- **Public C++ SDK (`EleriumAPI.h` + `API::EleriumApiServer`)**:
  - Standalone ABI-safe C++17+ interface `EleriumAPI::IVersion1` accessible via SKSE Messaging (`kMessageRequestAPI = 'ELUI'`) and exported `Elerium_RequestPluginAPI` entry point.
  - Supports third-party registration & live updates of custom widgets (`WidgetKind::ExternalPluginWidget = 21` inside preset JSONs), dynamic values/labels/colors/visibility, `NotificationFeed` push events, `SpawnFloatingDamage`, and `PinBossActor`.
  - Added live SDK inspector & interactive **Demo SDK Widget / Event** test triggers in **Settings & Perf**, plus `docs/SDK_GUIDE.md`.
- **Extended Compass with 3D Quest, Waypoint, Location & Hostile Markers (`Game::CompassTracker`, `HUD::CompassRenderer`)**:
  - Reads active quest targets (`PlayerCharacter::GetQuestTargets()` / `GetQuestTargetsLock()` + matched displayed `BGSQuestObjective` text and teleport doors), player custom map waypoint (`playerMapMarker`), discovered/undiscovered `currentMapMarkers` (`ExtraMapMarker`), and in-combat hostile/boss actors.
  - Renders distinct vector glyphs per category & `MARKER_TYPE`, elevation up/down indicators (`deltaZ`), distance in meters, and focused quest objective / location subtitles under the compass strip.
  - Added `CompassOptions` inspector panel and preset JSON schema v3 persistence (backwards-compatible with v1/v2).
- **Boolean Condition Engine (`Game::ConditionEvaluator`)**:
  - Multi-clause `AND`/`OR` + `NOT` condition builder (`ConditionGroup`) inside `VisibilityRule` with 17 condition types: Combat, WeaponDrawn, Sneaking, Swimming, Underwater, Mounted, Sprinting, Target/Boss/Companion state, `HasPerk`, `HasSpell`, `HasEquippedForm`, `EquippedWeaponCategory`, `ActorValueCompare`, `GlobalCompare`, and `HasKeywordOnPlayer`.
  - Real-time green/crimson `[PASS]`/`[FAIL]` and per-clause `[T]`/`[F]` indicators in Studio Inspector + cached form resolution.
- **Character & Combat-Build Auto-Profiles (`Game::ProfileAutoSwitcher`)**:
  - Persistent `Data\SKSE\Plugins\EleriumUI\AutoProfiles.json` mapping individual characters (`Bind Current Preset to Character`) and debounced combat builds (`Exploration`, `Melee`, `Archer`, `Mage`, `Stealth`, `Beastform`) to presets — paused cleanly while Studio Editor is open.
  - Two new built-in showcase presets: `MageArcane` and `StealthArcher` (demonstrating boolean weapon-category visibility conditions).

## [0.2.0] - 2026-11-24
### Added
- **21 Modular Widgets & Flexible Orientations**:
  - New widget kinds: `ActorValueBar`, `SurvivalBar`, `WeaponChargeBar`, `OxygenBar`, `XpProgressBar`, `EquipSlotWidget`, `CompanionBars`, `BossBar`, and `NotificationFeed`.
  - Vertical (`Bottom -> Top`, `Top -> Bottom`, `Vertical Center-Out`) and horizontal fill orientations + instant 1-click **Flip H/V** button in the inspector.
  - New bar silhouettes: `Chevron` (tapered), `RadialRing` (360° circle gauge with `PathArcTo`), `RadialArc` (240° open gauge), `Left` / `Right` text layouts, and 9-slice margin framing for `.png`/`.dds` borders.
- **Non-Vanilla Parameters, Survival Presets & Live Global Picker**:
  - `Game::DataBindingProvider` supports 6 binding sources: `TESGlobal` (with searchable in-editor catalog browser across all loaded globals + live values), `ActorValue` (raw or % of max across resists, combat/regen stats, skills, and `Variable01..Variable10`), `SurvivalPreset` (CC Survival Mode Hunger/Cold/Exhaustion, SunHelm, Frostfall Exposure/Wetness, Warmth Rating), `ComputedStat` (Encumbrance, Weapon Charge, Armor/Warmth, Dragon Souls, Gold, Ammo, XP, Oxygen, Speed/Crit/Resistances), and `InventoryItemCount`.
  - Customizable threshold stages (`ValueStage`) with automatic color/label transitions and multiple `ValueFormat` modes.
- **Equipment, Magic & Effect Thumbnails (`HUD::IconRenderer`)**:
  - Multi-layer icon pipeline: per-widget custom icon path -> per-FormID `Icons/form_<plugin>_<localFormID:08X>.png|.dds` -> category texture `Icons/<key>.png|.dds` -> crisp procedural anti-aliased `ImDrawList` vector silhouettes (48 icon types).
  - Rich equipment & magic inspection (`GameTelemetry::InspectHandSlot/InspectShoutSlot/InspectAmmoSlot`): weapon damage, enchantment charge bar, active poison charges, spell magicka cost & magic school badge, armor/shield rating, ammo count, shout recovery, plus `DisplayMode::DiamondCross` (4-way Souls/Elden-Ring loadout cross) and `IconOnly` grid mode for `ActiveEffectsList`.
- **Decoupled Theme / Skin Packs (`HUD::SkinManager`)**:
  - Separate visual styling (shapes, gradients, textures, borders, world bar colors) from widget coordinates/anchors/bindings with 5 built-in skins (`EleriumObsidian`, `NordicSlate`, `UntarnishedMinimal`, `TrueHudClassic`, `ArcaneSegmented`), single-widget JSON Copy/Paste export, and `VerticalSidebars` built-in preset.
- **3D World Actor Bars, Floating Damage & Hit Marker (`Game::CombatTracker`, `HUD::WorldHudRenderer`)**:
  - World-to-screen camera projection (`BuildCameraProj` / `ProjectPoint`) for floating enemy/ally/neutral HP bars with optional MP/SP sub-bars, level coloring, distance scaling, anti-overlap stacking, and throttled LOS culling.
  - VTable hook on `Character::HandleHealthDamage` and `PlayerCharacter::HandleHealthDamage` (vtable index `0x104`) + `TESHitEvent` / `TESContainerChangedEvent` sinks for real-time physical, crit, sneak, power attack, blocked, elemental (Fire/Frost/Shock/Poison/Magic), healing popups, reticle hit/crit/kill markers, and recent loot feed.

### Performance & Architecture Fixes
- **Lock-Free Config & Localization (`Core::ConfigManager`, `UI::Localization`)**: Replaced per-frame `shared_lock` + full `PluginConfig` copy inside `Tr()`, `snapToGrid`, `showGuides`, and `gridSize` with lock-free atomics.
- **Copy-on-Write Published Presets (`HUD::HudLayoutEngine::GetPublished`)**: Replaced per-frame `HudPreset` deep copy and per-frame `zOrder` `stable_sort` with an immutable `std::shared_ptr<const PublishedPreset>` rebuilt only on edits.
- **Double-Buffered Zero-Alloc Telemetry (`Game::GameTelemetry`)**: Switched to pre-allocated double buffers, replaced 17 per-frame `IsMenuOpen()` lookups with lock-free `MenuOpenCloseEvent` bitmask, and reused cached strings/vectors across frames.
- **Zero-Alloc Case-Insensitive Texture Cache (`HUD::TextureManager`)**: Replaced `std::mutex` + per-frame lowercased string allocations with `std::shared_mutex` and transparent `std::string_view` lookup (`TransparentIHash`/`TransparentIEqual`), plus negative caching in `IconRenderer`.
- **Cached Scaleform Handles (`Game::VanillaHudSuppressor`)**: Cached `RE::GFxValue` clips per `GFxMovieView*` and periodically re-asserted hidden flags (`_visible = false`, `_alpha = 0`) against ActionScript resets without string path resolution.
- **Per-Vertex Smooth Gradients (`BarPrimitives::ShadeVerticesGradient`)**: Applied 2-stop gradients across rounded, skewed, chevron, and radial bars without clip-rect draw-call splits.
- **Per-Stage Profiler (`Core::PerfMonitor`, `EditorWindow::RenderSettingsTab`)**: Added microsecond timing breakdown for `Telemetry+CombatTracker`, `3D World HUD`, `2D Canvas HUD`, `Editor UI`, `DX11 Submit`, vertex/draw command counts, and active 3D bar/popup counters.

## [0.1.0] - 2026-11-24
### Added
- **Initial Elerium UI ("Visual HUD Studio") release**: Standalone native SKSE64 plugin (`EleriumUI.dll`, C++23, `/MT`, SE 1.5.97 + AE 1.6.x / 1.7.x) in isolated `D:\SKSE_dev\EleriumUI` with local bare remote `D:\SKSE_dev\git_local\EleriumUI.git`.
- **Research Protocol & Architecture Docs**: Documented survey of modern Skyrim open-source UI/HUD mods (`docs/research/01_MODERN_UI_SOURCES.md`), community wishlists/complaints (`02_USER_WISHLIST_AND_PAIN_POINTS.md`), donor audit of `X-ray` v2.14.0 and `MCMPrototype` v1.0.1 (`03_DONOR_CODE_AUDIT.md`), `DESIGN_SPEC.md`, `ARCHITECTURE.md`, and `ROADMAP.md`.
- **DX11 Ring-Buffer Renderer & Chaining Safety**: Adapted `FastImGuiDX11` circular buffer backend + render-thread-only `RequestSaveUiIni()` + `VirtualQuery`-validated `PatchGuard` for safe trampoline chaining ahead of `MCMPrototype` and `X-ray`, plus `PerfMonitor` frame timing.
- **WYSIWYG Visual HUD Editor (`F8`)**: Real-time drag-and-drop widget placement, 8 resize handles, snap-to-grid, magnetic alignment guides to viewport center and sibling widgets, 9-point anchors with jump-free anchor reparenting, Ultrawide safe-zone margins, Undo/Redo (`Ctrl+Z`/`Ctrl+Y`, up to 64 states), arrow-key nudging, Preview Mode with test value sliders, Compact bar toggle, and immediate `[Window]` geometry saving.
- **12 Built-in Modular Widgets**: `HealthBar`, `MagickaBar`, `StaminaBar` (with phantom damage trail & low-value pulse), `ShoutCooldown`, `TargetBar`, `CompassStrip`, `StealthIndicator`, `ActiveEffectsList`, `EquipmentSummary`, `PlayerInfoClock`, `CustomGlobalBar` (arbitrary `TESGlobal` EditorID binding), and `PerfStats`.
- **Non-Destructive Vanilla HUD Suppressor**: Runtime `GFxValue` `_visible` control per element inside `HUDMenu` (`_level0.HUDMovieBaseInstance`) without modifying `.swf` files.
- **Texture Skin Support & Presets**: `TextureManager` (`Microsoft::DirectXTK` DDS + WIC PNG/JPG loader) and built-in presets `EleriumDefault`, `MinimalistCenter`, and `UltrawideSafe`.
- **Localization**: Default English UI (`language = en`) with live Russian toggle in Studio Settings.
