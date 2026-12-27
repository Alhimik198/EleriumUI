# Elerium UI v0.7.0

Universal, non-destructive **Skyrim SE/AE HUD Compositor, Extended Compass, 3D World Combat HUD, Public SDK & Live WYSIWYG Layout Studio** (SKSE64 C++23 / `CommonLibSSE-NG` / Ring-Buffered DX11 ImGui).

Elerium UI lets you design, style, recolor, texture, condition-gate (`AND`/`OR`), resize, flip vertical/horizontal, and drag-and-drop every HUD indicator anywhere on screen **live inside Skyrim** — alongside quest/location/enemy compass projection, 3D floating enemy bars, floating damage numbers, Survival/modded global bindings, auto-switching character/build profiles, and a public C++ SDK (`EleriumAPI.h`) — without `.swf` file overwrites or game restarts.

## Key Capabilities
- **Elerium Inventory (optional, `F7`)**: old-school grid inventory with **real 3D item icons** rendered from each item's own model (true transparency, disk cache, every modded item supported), live rotating 3D preview, equipment doll with drag-and-drop, comparison tooltips, search by name or effect, 7 sort modes, rarity glow / new / stolen / favourite marks, carry-weight bar. Can replace the vanilla inventory (`[Inventory] replace_vanilla_inventory`).
- **14 UI languages**: English and Russian built in; German, French, Spanish, Italian, Polish, Portuguese (BR), Turkish, Ukrainian, Japanese, Korean, Chinese (Simplified / Traditional) from `Data/SKSE/Plugins/EleriumUI/Lang/<code>.json` (Settings > General > UI Language, or `[General] language`). Strings missing from a file stay English; `Lang/template.json` lists them all (`tools/export_strings.py`). Chinese, Japanese and Korean use the system fonts (YaHei / JhengHei / Yu Gothic / Malgun Gothic), the UI language's own first.
- **Public C++ SDK (`EleriumAPI.h` / `Elerium_RequestPluginAPI`)**:
  - Third-party SKSE plugins can register custom bars/badges/radial gauges (`WidgetKind::ExternalPluginWidget`), update values/labels/colors, push `NotificationFeed` entries, spawn `SpawnFloatingDamage`, and pin boss actors directly inside Elerium Studio ([docs/SDK_GUIDE.md](docs/SDK_GUIDE.md)).
- **Extended Compass with 3D Markers (`CompassTracker` + `CompassRenderer`)**:
  - Projects active quest targets & teleport doors, custom player waypoints, discovered/undiscovered `MARKER_TYPE` locations, and in-combat hostile NPCs onto `CompassStrip`, complete with elevation arrows, distance meters, and focused quest objective banners.
- **Boolean Condition Engine & Auto-Profiles**:
  - Visual `AND`/`OR`/`NOT` condition builder (perks, spells, equipped items/weapon categories, keywords, `ActorValue`, `TESGlobal`, combat/stealth states) with live `[PASS]`/`[FAIL]` feedback.
  - Per-character save preset binding and debounced combat-build auto-switching (`Exploration`, `Melee`, `Archer`, `Mage`, `Stealth`, `Beastform`) stored in `AutoProfiles.json`, plus built-in `MageArcane` and `StealthArcher` presets.
- **Live WYSIWYG Canvas Editor (`F8`)**:
  - Drag any HUD widget directly in the viewport; resize via **8 handles**; nudge `1 px` / `10 px` with Arrow keys (`Shift` + Arrows); **Flip H <-> V**; Copy/Paste single widgets as JSON; **Undo/Redo (`Ctrl+Z`/`Ctrl+Y`)**.
  - **Snap Grid, Magnetic Alignment Guides, 9-Point Anchoring & Ultrawide (`21:9`/`32:9`) Safe Zones**.
  - **Preview Mode** with live simulation sliders, compass preview markers, SDK Demo trigger & 3D damage-burst test.
- **22 Modular Widgets & All Orientations**:
  - Core combat: `Health`, `Magicka`, `Stamina`, `ShoutCooldown`, `OxygenBar`, `XpProgressBar`, `TargetBar`, `BossBar`, `CompanionBars`, `CompassStrip`, `StealthIndicator`, `ExternalPluginWidget`.
  - Shapes & Directions: Horizontal (`Left->Right`, `Right->Left`, `Center-Out`), **Vertical** (`Bottom->Top`, `Top->Bottom`, `Vertical Center-Out`), **Radial** (`RadialRing` 360°, `RadialArc` 240°), plus `Rounded`, `Skewed`, `Sharp`, `Segmented`, and `Chevron` with smooth per-vertex 2-stop gradients and 9-slice textures.
- **Non-Vanilla Parameters, Survival Presets & Live Global Picker**:
  - `ActorValueBar`, `SurvivalBar`, `CustomGlobalBar`, `WeaponChargeBar`: bind any `TESGlobal` (with searchable live EditorID picker), any `ActorValue` (`0..163` + `Variable01..10`), CC Survival Mode / SunHelm / Frostfall / Warmth presets with color stages, computed character stats, or inventory item counts.
- **Equipment, Magic & Effects Thumbnails (`IconRenderer`)**:
  - `EquipSlotWidget`, `EquipmentSummary`, `ActiveEffectsList`, `NotificationFeed`: display as **Text**, **Icon/Thumbnail**, **Icon + Text**, **Icon Top / Text Bottom**, icon grid, or Souls/Elden-Ring **Diamond Cross**, with weapon damage, enchantment charge bars, active poison charges, spell magicka cost & school badge, ammo count, and automatic `.png`/`.dds` FormID/category thumbnail overrides (`Data\SKSE\Plugins\EleriumUI\Icons\`).
- **3D Enemy Health Bars, Floating Damage & Hit Marker**:
  - Projected 3D hostile/ally/neutral head bars (distance scaling, anti-overlap stacking, LOS culling, optional MP/SP sub-bars), elemental/crit/sneak/power/block/heal floating numbers, and reticle hit/crit/kill markers.
- **Decoupled Skin Packs & Built-In Presets**:
  - Switch visual styles (`EleriumObsidian`, `NordicSlate`, `UntarnishedMinimal`, `TrueHudClassic`, `ArcaneSegmented`) without changing widget positions (`Data\SKSE\Plugins\EleriumUI\Skins\`), or choose layouts (`EleriumDefault`, `MinimalistCenter`, `UltrawideSafe`, `VerticalSidebars`, `MageArcane`, `StealthArcher`).
- **Non-Destructive Vanilla HUD Suppressor & High-Perf Engine**:
  - Cached Scaleform `GFxValue` suppression, Copy-on-Write published presets, double-buffered zero-alloc telemetry, lock-free `ConfigManager` atomics, `shared_mutex` texture cache, and per-stage microsecond profiler in Settings.

## Default Controls
- **`F8`** — Open / close Elerium UI Visual Studio (`[Hotkeys] toggle_editor` in `EleriumUI.ini`).
- **`Shift+F8`** (or customizable `toggle_hud`) — Master toggle Elerium HUD overlay on/off.
- **`F7`** — Open / close the Elerium Inventory (`[Inventory]` / `toggle_inventory`). Inside: `Ctrl+F` search, double-click / `E` use, `Q` left hand, `R` drop, `F` favourite, right-click menu, drag to a slot or to the drop zone; `Esc` / `Tab` / `I` close.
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
- [docs/research/04_HUD_REPOS_2026.md](docs/research/04_HUD_REPOS_2026.md) — Round 2: grid inventory, 3D item capture technique & crash rules, modern HUD feature survey
- [docs/DESIGN_SPEC.md](docs/DESIGN_SPEC.md) — Coordinate system, widget catalogue & preset schema
- [docs/SDK_GUIDE.md](docs/SDK_GUIDE.md) — Public C++ SDK (`EleriumAPI.h`) integration guide
- [docs/SPF_BRIDGE.md](docs/SPF_BRIDGE.md) — Commands for The Elder Python Scrolls
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Threading, DX11 backend, SEH safety & modules
- [docs/ROADMAP.md](docs/ROADMAP.md) — Multi-phase roadmap (`v0.1.0` -> `v0.4.0`)
- [docs/CHANGELOG.md](docs/CHANGELOG.md) — Version history
