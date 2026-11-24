# Elerium UI — Development Roadmap

## Phase 1: Universal HUD Engine & WYSIWYG Visual Studio (v0.1.0 — Implemented)
- Zero-conflict DX11 `FastImGuiDX11` ring-buffer overlay & lock-free idle fast path (`OverlayRenderer`).
- Full in-game visual editor (`F8`): live mouse drag-and-drop, 8 resize handles, snap-to-grid, magnetic alignment guides, 9-point anchor reparenting without jump, Undo/Redo (`Ctrl+Z`/`Ctrl+Y`), keyboard pixel nudging, Preview Mode with live simulation sliders, Compact Studio Mode.
- 12 modular widget kinds (`Health`, `Magicka`, `Stamina`, `ShoutCooldown`, `TargetBar`, `CompassStrip`, `StealthIndicator`, `ActiveEffectsList`, `EquipmentSummary`, `PlayerInfoClock`, `CustomGlobalBar`, `PerfStats`).
- Non-destructive per-element `VanillaHudSuppressor` via `HUDMenu` `GFxValue`.
- 3 built-in presets (`EleriumDefault`, `MinimalistCenter`, `UltrawideSafe` with inward safe-zone margins) + custom PNG/DDS skin loading (`TextureManager`).

## Phase 2: Rich Custom Textures, 9-Slice Skins & Radial Layouts (v0.2.0)
- **9-Slice Textured Frames**: Stretchable ornate corners/borders (`borderLeft/Right/Top/Bottom`) for `.png`/`.dds` frames without pixel distortion on any bar size.
- **Circular / Arc / Radial Gauges**: Circular health orbs, arc stamina/magicka rings, and radial buff/shout dials rendered via `ImDrawList::PathArcTo`.
- **Custom Fonts & SVG/Icon Atlas Loader**: Per-widget font family selector + bundled FontAwesome/RPG glyph sheet.
- **Recent Loot Feed & Floating Damage Numbers**: Animated toast queue and 3D world-space damage popups.

## Phase 3: 3D World-Space Projected HUD (`WorldToScreen` via `CameraProj`) (v0.3.0)
- Integrate `DebugDraw3D::CameraProj` world-to-screen projection with smooth screen clamping and distance scaling.
- **Floating Actor Info Bars**: Hostile/friendly/boss floating HP/Stamina/Magicka/Level bars anchored to `NiNode` head bone (`NPC Head [Head]`), with occlusion/LOS awareness and TrueHUD-style stacking.
- **Contextual World Prompts & Quest Waypoints**: Distance-scaled world pins matching BTPS / CNO workflows.

## Phase 4: Public `EleriumAPI.h` C++ SDK & Declarative Data Extensions (v0.4.0)
- Export SKSE messaging API (`EleriumAPI.h`) modeled after `TrueHUDAPI.h` and `SKSEMenuFramework`, allowing third-party SKSE plugins to register live progress bars, counters, and badges directly inside Elerium's WYSIWYG layout studio.
- JSON Condition & Expression Engine: `ActorValue`, `Perk`, `Spell`, `FormID`, and global variable bindings usable by mod authors without writing C++.

## Phase 5: Full Gamepad Studio Navigation & Modpack Sharing UX (v0.5.0)
- Gamepad D-pad / analog stick cursor movement and snapping inside the Visual Editor.
- Preset diff/import preview and partial preset merge (e.g., import only compass or only target bar from another author's preset).
- Automatic mod-preset discovery (`Data\SKSE\Plugins\EleriumUI\Presets\*.json` inside MO2 mods/BSAs) + per-character / per-save profile binding.
