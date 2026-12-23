# Elerium UI — Development Roadmap

## Phase 1: Universal HUD Engine & WYSIWYG Visual Studio (v0.1.0 — Implemented)
- Zero-conflict DX11 `FastImGuiDX11` ring-buffer overlay & lock-free idle fast path (`OverlayRenderer`).
- Full in-game visual editor (`F8`): live mouse drag-and-drop, 8 resize handles, snap-to-grid, magnetic alignment guides, 9-point anchor reparenting without jump, Undo/Redo (`Ctrl+Z`/`Ctrl+Y`), keyboard pixel nudging, Preview Mode with live simulation sliders, Compact Studio Mode.
- 12 initial modular widgets, non-destructive `VanillaHudSuppressor`, `TextureManager`, and 3 built-in presets.

## Phase 2: Custom Skins, Vertical/Radial Gauges, Non-Vanilla Stats & Rich Icons (v0.2.0 — Implemented)
- **9-Slice Textured Frames & Per-Vertex Gradients (`BarPrimitives`)**: Stretchable ornate corners (`sliceMargin`) + smooth multi-stop gradients on `Rounded`, `Skewed`, `Chevron`, `Sharp`, `Segmented`, and radial shapes.
- **Vertical & Radial/Arc Bars**: Full vertical (`Bottom->Top`, `Top->Bottom`, `VerticalCenterOut`), `RadialRing` (360°), and `RadialArc` (240°) bars + 1-click **Flip H/V**.
- **Decoupled Skin Packs (`SkinManager`)**: 5 built-in theme skins applied without altering layout geometry, plus single-widget JSON Copy/Paste export and `VerticalSidebars` preset.
- **Non-Vanilla Parameters, Survival & Computed Stats (`DataBindingProvider`)**: Searchable live `TESGlobal` browser, arbitrary `ActorValue` (`0..163` + `Variable01..10`), CC Survival / SunHelm / Frostfall / Warmth presets with customizable threshold stages, inventory item counters, Oxygen & XP bars.
- **Equipment, Magic & Effect Icons (`IconRenderer`)**: 48 procedural/textured icons, per-FormID thumbnail override (`form_<plugin>_<id>.png`), weapon damage/enchantment/poison/ammo details, spell cost & school tags, Elden-Ring-style `DiamondCross`, icon-grid `ActiveEffectsList`, and `NotificationFeed`.

## Phase 3: 3D World-Space Projected HUD, Enemy Bars & Floating Damage (v0.2.0 — Implemented)
- **`WorldHudRenderer` (`CameraProj`)**: World-to-screen projection with distance scaling, vertical anti-overlap stacking, boss/level color-coding, and optional MP/SP sub-bars.
- **`CombatTracker`**: `Actor::HandleHealthDamage` (`0x104`) vtable hooks + `TESHitEvent` classification for physical, crit, sneak, power attack, blocked, elemental (`Fire`/`Frost`/`Shock`/`Poison`/`Magic`), healing, and player-taken floating numbers with ballistic arc physics, DoT aggregation, and reticle hit/crit/kill markers + `BossBar` & `CompanionBars`.

## Phase 4: Public `EleriumAPI.h` C++ SDK, Extended Compass & Boolean Rule Engine (v0.3.0 — Implemented)
- Exported ABI-safe SKSE messaging + direct DLL API (`EleriumAPI::IVersion1` / `Elerium_RequestPluginAPI`), allowing third-party SKSE plugins to register live widgets (`ExternalPluginWidget`), push notifications, spawn floating damage numbers, and pin boss bars (`docs/SDK_GUIDE.md`).
- Multi-clause boolean visibility engine (`AND`/`OR`/`NOT`) supporting 17 condition primitives (`HasPerk`, `HasSpell`, `HasEquippedForm`, `EquippedWeaponCategory`, `ActorValueCompare`, `GlobalCompare`, `HasKeywordOnPlayer`, combat/stance states) with live evaluation badges in Studio.
- Extended compass (`CompassTracker` + `CompassRenderer`) projecting active quest targets/doors, custom waypoints, discovered/undiscovered `MARKER_TYPE` locations, hostile NPCs, elevation arrows, distance meters, and focused objective titles.
- Character & debounced combat-build auto-profile switcher (`ProfileAutoSwitcher` -> `AutoProfiles.json`) plus `MageArcane` & `StealthArcher` showcase presets.

## Phase 5: Elerium Inventory & Real 3D Item Icons (v0.4.0 — Implemented)
- Grid inventory in an own engine menu, equipment doll, comparison tooltips, search/sort/filters, optional vanilla replacement.
- `ItemCapture`: engine-rendered 3D item thumbnails with two-backdrop alpha, disk cache, live rotating preview; HUD widgets reuse the icons.

## Phase 6: Containers, Barter & Quick Access (v0.5.0)
- The same grid for containers / corpses / pickpocketing and merchants (two panels, drag between them, Take All).
- Hotbar / cycling quick slots and a radial wheel (slow time while open), using the 3D icons.
- Gamepad navigation in the inventory.

## Phase 7: HUD additions (v0.6.0)
- TrueHUD-style special (stagger) bar & insufficient-resource flash, level-tier nameplates, detection meter, directional damage indicator, radar, low-health vignette, level/skill-up popups, container peek.

## Phase 8: Full Gamepad Studio Navigation & Modpack Sharing UX (v0.7.0)
- Gamepad D-pad / analog stick cursor movement, selection, and snapping inside the Visual Editor.
- Preset diff/partial merge browser & Modpack import wizard (`Presets\*.json` inside MO2 mods/BSAs).
- Interactive widget animations (bounce/shake/glow triggers on heal/crit/low-resource) and multi-line custom text templates (`{hp}`, `{armor}`, `{gold}`, `{global:EDID}`).
