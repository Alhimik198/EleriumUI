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

## Phase 4: Public `EleriumAPI.h` C++ SDK & Expression Rules (v0.3.0)
- Export SKSE messaging API (`EleriumAPI.h`) modeled after `TrueHUDAPI.h` and `SKSEMenuFramework`, allowing third-party SKSE plugins to register live widgets, custom progress meters, and status badges directly inside Elerium's WYSIWYG layout studio.
- Multi-condition boolean rules (`AND`/`OR` combinations of `Perk`, `Spell`, `FormID`, `ActorValue`, `TESGlobal`) in JSON without writing C++.
- Compass world/quest marker projection along `CompassStrip` (inspired by `Compass Navigation Overhaul`).

## Phase 5: Full Gamepad Studio Navigation & Modpack Sharing UX (v0.4.0)
- Gamepad D-pad / analog stick cursor movement and snapping inside the Visual Editor.
- Per-character / per-save auto-profile binding and preset diff/partial merge browser (`Presets\*.json` inside MO2 mods/BSAs).
