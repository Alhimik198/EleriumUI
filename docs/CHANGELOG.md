# Changelog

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
