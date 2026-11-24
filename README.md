# Elerium UI v0.1.0

Universal, non-destructive **Skyrim SE/AE HUD Compositor & Live WYSIWYG Layout Studio** (SKSE64 C++23 / `CommonLibSSE-NG` / Ring-Buffered DX11 ImGui).

Elerium UI lets you design, style, recolor, texture, condition-fade, resize, and drag-and-drop every HUD indicator anywhere on screen **live inside Skyrim** — without `.swf` file overwrites, MCM coordinate guessing, or game restarts.

## Key Capabilities (v0.1.0)
- **Live WYSIWYG Canvas Editor (`F8`)**:
  - Drag any HUD widget directly in the game viewport; resize via **8 handles**; nudge `1 px` / `10 px` with Arrow keys (`Shift` + Arrows).
  - **Snap Grid & Magnetic Alignment Guides** to screen centers and sibling widget edges.
  - **9-Point Anchoring + Ultrawide Safe-Zone Margins**: `TL`..`BR` anchors reparent cleanly without visual jumps, and inward `safeZoneMarginX/Y` keeps `21:9` / `32:9` HUDs centered.
  - **Preview Mode & Undo/Redo (`Ctrl+Z`/`Ctrl+Y`)**: Force conditional bars/effects/boss meters visible with live simulation sliders while building your layout.
- **12 Modular Widgets**:
  - Player `Health`, `Magicka`, `Stamina` (2-stop gradients, skew/rounded/sharp/segmented shapes, lagging phantom trail, low-resource pulse).
  - `ShoutCooldown`, `TargetBar` (crosshair / combat target + hostility/boss tinting + phantom trail), `CompassStrip`, `StealthIndicator`, `ActiveEffectsList`, `EquipmentSummary`, `PlayerInfoClock` (time/date, gold, carry weight, level), `CustomGlobalBar` (`TESGlobal` EditorID support for survival/modded bars), and `PerfStats`.
- **Non-Destructive Vanilla HUD Suppressor**: Selectively hide vanilla `HUDMenu` clips (`Health`, `Magicka`, `Stamina`, `Compass`, `Shout`, `Stealth`, `Crosshair`, `EnemyHealth`, `ChargeMeters`) at runtime via `GFxValue` without replacing `.swf` files.
- **Custom Textures & Portable JSON Presets**: Load `.dds` and `.png`/`.jpg` bar backgrounds/frames (`Data\SKSE\Plugins\EleriumUI\Textures\`), switch between `EleriumDefault`, `MinimalistCenter`, and `UltrawideSafe`, or save/share presets in `Data\SKSE\Plugins\EleriumUI\Presets\`.
- **Performance & ENB Friendly**: Circular ring-buffer `FastImGuiDX11` backend, lock-free exit when idle, English UI by default (`language = en`) with live Russian switch.

## Default Controls
- **`F8`** — Open / close Elerium UI Visual Studio (`[Hotkeys] toggle_editor` in `EleriumUI.ini`).
- **`Shift+F8`** (or customizable `toggle_hud`) — Master toggle Elerium HUD overlay on/off.
- **`Esc`** — Close Visual Studio.
- **`Ctrl+Z` / `Ctrl+Y`** — Undo / Redo layout edits.
- **`Arrow Keys` / `Shift+Arrows`** — Nudge selected widget `1 px` / `10 px`.

## Build & Deployment
```bat
build.bat          :: Incremental Release x64 build (/MT single DLL)
build.bat clean    :: Clean rebuild
```
Default MO2 deploy target: `X:\LastriumApp\legacy-build-9\modpack\mods\Elerium UI\SKSE\Plugins\EleriumUI.dll` & `EleriumUI.ini`. Log path: `Documents\My Games\Skyrim Special Edition\SKSE\EleriumUI.log`.

## Documentation & Research Protocol
- [docs/research/01_MODERN_UI_SOURCES.md](docs/research/01_MODERN_UI_SOURCES.md) — Survey of modern Skyrim UI/HUD repositories and borrowed patterns
- [docs/research/02_USER_WISHLIST_AND_PAIN_POINTS.md](docs/research/02_USER_WISHLIST_AND_PAIN_POINTS.md) — Community wishlists, Ultrawide issues & pain points
- [docs/research/03_DONOR_CODE_AUDIT.md](docs/research/03_DONOR_CODE_AUDIT.md) — Technical audit of read-only donors (`X-ray` v2.14.0 & `MCMPrototype` v1.0.1)
- [docs/DESIGN_SPEC.md](docs/DESIGN_SPEC.md) — Coordinate system, widget catalogue & preset schema
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Threading, DX11 backend, SEH safety & modules
- [docs/ROADMAP.md](docs/ROADMAP.md) — Multi-phase roadmap (`v0.1.0` -> `v0.5.0`)
- [docs/CHANGELOG.md](docs/CHANGELOG.md) — Version history
