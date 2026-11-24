# Modern Skyrim UI/HUD Open-Source Survey & Borrowing Protocol

This document records the systematic survey of modern open-source Skyrim SE/AE UI & HUD frameworks, plugins, and architectural references conducted prior to designing **Elerium UI**.

---

## 1. Surveyed Open-Source Projects & Repositories

### 1.1 TrueHUD (`github.com/ersh1/TrueHUD`)
- **Tech Stack**: C++ / `CommonLibSSE-NG` + CMake + `vcpkg` + custom Autodesk Scaleform (`.swf`) overlays + `TrueHUDAPI.h`.
- **Key Features**:
  - Floating 3D-to-2D actor info bars (`WorldPtToScreenPt3` screen projection), dynamic target/boss health bars, player vitals/shout/charge widgets, recent loot log, custom resource bars (`TrueHUDAPI.h`).
  - **PhantomBar**: lagging trailing bar visualizing recent damage/expenditure with brief hold + smooth decay.
- **Borrowed by Elerium UI**:
  - Phantom damage/resource trail math (`phantomVal`, `phantomHoldTimer`).
  - Target/boss bar semantics (hostility coloring, boss flag distinction, smooth interpolation).
  - Clean public C++ inter-plugin SDK philosophy (`EleriumAPI.h` planned in Phase 4).
  - 3D world-space actor anchoring pattern via camera projection (Phase 3).
- **Improved in Elerium UI**:
  - Eliminates Scaleform `.swf` file overwrites completely by rendering through a native ring-buffered DX11 ImGui `ImDrawList` compositor, adding an interactive WYSIWYG drag-and-drop canvas editor instead of offline INI/MCM coordinate tuning.

### 1.2 SKSE Menu Framework 3 (`github.com/QTR-Modding/SKSE-Menu-Framework-3`, `SKSE-Menu-Framework-3-API`, `Thiago099/SKSE-Menu-Framework-SDK`)
- **Tech Stack**: C++ SKSE + Dear ImGui + FontAwesome/glyph merging + DX11 SRV texture API.
- **Key Features**:
  - Unified mod control panel hub plus `AddHudElement(HudElementCallback)` for foreground HUD widgets.
  - `IsAnyBlockingWindowOpened()` gating so foreground widgets automatically yield to inventory/dialogue/map/pause menus.
  - Explicit `LoadTexture` / `DisposeTexture` SRV cache lifecycle + merged icon glyph fonts.
- **Borrowed by Elerium UI**:
  - Menu-aware gating rules (hide/fade cleanly during loading, main menu, inventory/map/dialogue/console unless previewed).
  - Cached DX11 `ID3D11ShaderResourceView*` texture loading (`TextureManager`) with `.dds` + `.png`/`.jpg` support.
  - Unicode/symbol glyph font merging (`seguisym.ttf` + `segoeui.ttf`, extensible to FontAwesome/custom icon TTFs).

### 1.3 Prisma UI (`prismaui.dev`)
- **Tech Stack**: SKSE C++ backend + embedded lightweight WebKit renderer + bidirectional C++ <-> JS JSON data bridge (`SkyrimNet`, `New Skill Menu`).
- **Lessons & Borrowed Concepts**:
  - Clean separation between **declarative UI layout/styling descriptors (JSON)** and **C++ game-state telemetry**.
  - Live styleability without recompiling C++.
- **Why Elerium UI Uses Native `FastImGuiDX11` Instead of Embedded WebKit**:
  - Embedded browser runtimes allocate extra GPU/RAM surfaces and complicate ENB / Community Shaders / FSR3 / DLSS frame generation hooks, whereas `FastImGuiDX11` executes with microsecond overhead directly inside DX11 with zero external runtime dependencies (`/MT` single DLL).

### 1.4 Wheeler / Wheeler-Refined & dMenu / dMenu NG (`dTry` + community forks)
- **Tech Stack**: C++ SKSE (`CommonLibSSE`) + Dear ImGui `ImDrawList` custom primitives (no Papyrus in hot paths).
- **Key Features**:
  - GPU-friendly `ImDrawList` vector geometry (polar/radial wedges, skewed shapes, custom clipping, animations).
  - Immediate real-time ImGui studio configuration (`dMenu NG`).
- **Borrowed by Elerium UI**:
  - Using `ImDrawList` primitives directly for skewed bars (`BarShape::Skewed`), segmented bars (`BarShape::Segmented`), sliding compass rulers, stealth vectors, and future radial wheels without `.swf` recompilation.
  - Instant live parameter editing inside the game viewport.

### 1.5 Infinity UI & Compass Navigation Overhaul (`github.com/alexsylex/InfinityUI`, `CompassNavigationOverhaul`)
- **Tech Stack**: C++ SKSE + Scaleform `GFxValue` runtime injection/manipulation.
- **Key Features**:
  - Non-destructive runtime modification of `HUDMenu` rather than statically replacing `hudmenu.swf`.
  - Compass enhancements: directional labels, distance/elevation hints, quest metadata, conditional visibility.
- **Borrowed by Elerium UI**:
  - `VanillaHudSuppressor`: non-destructive runtime `GFxValue` member visibility toggling inside `HUDMenu` (`_level0.HUDMovieBaseInstance.*`) so users never suffer `.swf` overwrite conflicts with `Untarnished UI`, `Nordic UI`, `SkyUI`, or `CNO`, and can selectively keep any vanilla/CNO element while replacing only chosen bars.

### 1.6 Better Third Person Selection (`gitlab.com/Shrimperator/skyrim-mod-betterthirdpersonselection`)
- **Tech Stack**: C++ SKSE raycast + 3D world-projected interaction widgets.
- **Borrowed by Elerium UI**:
  - Contextual crosshair/target telemetry (`RE::CrosshairPickData`) and planned Phase 3 world-space floating prompts/bars anchored to 3D bones.

### 1.7 Additional Open-Source HUD/UI References Surveyed
- **QuickLoot IE** (`github.com/MissCorruption/QuickLootIE`) — contextual world/container card design, non-pausing HUD responsiveness, input pass-through management.
- **moreHUD SE / Inventory** (`github.com/ahzaab/moreHUDSE`, `ahzaab/moreHUDInventory`) — target stats, resistances, carry weight / item telemetry directly from memory.
- **STB Widgets & STB System Page** (`github.com/STB-Team/STB-Widgets-Nexus`, `STB-Team/STB-System-Page`) — compact modular HUD widgets (gold, weight, XP, clock, active buffs) configured cleanly via JSON + ImGui.
- **iWant Widgets NG** (`github.com/IHateMyKite/iWantWidgetsNG`) — script/custom-value widget registration concept (`CustomGlobalBar` via `TESGlobal` EditorID in Elerium UI!).
- **OxygenMeter2** (`github.com/Osmosis-Wrench/OxygenMeter2`) — conditional underwater/breath bar pattern (context-driven appearance + auto-hide).
- **The Dragonborn's Bestiary** (`github.com/jpsteel/skyrimbestiary`) — unified art direction + clean RPG panel readability.
- **Inventory Injector Improved (I5)** (`github.com/codepuncher/InventoryInjectorImproved`) — caching computed display metadata instead of re-querying engine forms per frame.
- **ImmersiveHUD-SKSE** (`github.com/Fuzzlesz/ImmersiveHUD-SKSE`) — conditional fade triggers (combat, weapon drawn, sneaking, `< 100%` resource).
- **Floating Damage V2 & Party Combat Parameters** — compact high-readability numeric popups and squad/companion status bars.
- **ByroRedux** (`github.com/matiaszanolli/ByroRedux`) — architectural inspiration for clean-room decoupling between engine state snapshots, declarative configuration, and isolated modern rendering backends.

---

## 2. Comparative Matrix

| Project | Rendering Tech | Key Strengths | Known Limitations | Borrowed by Elerium UI |
|---|---|---|---|---|
| **TrueHUD** | Scaleform `.swf` + C++ | Phantom bars, boss bars, public C++ API, 3D actor bars | Uses `.swf` layers; no live mouse canvas drag editor | Phantom trail math, target/boss logic, 3D bar plan, future C++ API |
| **SKSE Menu Framework 3** | DX11 ImGui + Icons/SRV | Blocking menu checks, SRV texture loading, icon fonts | Primarily settings hub + developer code callbacks | Menu gating, SRV `TextureManager`, icon glyph merging |
| **Prisma UI** | Embedded WebKit | CSS/HTML flex layouts, JSON-driven theming | Browser runtime footprint; heavier integration | Pure JSON layout/style schema decoupled from C++ telemetry |
| **Wheeler / dMenu NG** | DX11 ImGui `ImDrawList` | Crisp native vector shapes, instant response | Specialized to radial wheels / config lists | `ImDrawList` vector geometry + immediate in-game editing |
| **Infinity UI + CNO** | Runtime Scaleform hook | Zero static `.swf` file replacement conflicts | Tied to Scaleform ActionScript tree | Runtime `GFxValue` per-element toggle (`VanillaHudSuppressor`) |
| **STB Widgets / iWant NG** | C++ / Scaleform | Modular widgets (clock, gold, carry, buffs, globals) | Limited live WYSIWYG placement/resizing | Modular widget set + `CustomGlobalBar` for mod resources |
| **ImmersiveHUD-SKSE / OxygenMeter2** | Scaleform / C++ | Smart conditional hiding / fade-on-full | Per-mod separate INI files | Per-widget `VisibilityRule` (combat/drawn/sneak/damaged/outdoors) |
| **SkyHUD / Nordic / Untarnished / Edge UI** | Static `.swf` replacers | Cohesive typography & fantasy styling | Static files; "patch hell"; bad default Ultrawide | Style presets (rounded/skewed/sharp/segmented) + Ultrawide safe zones |
