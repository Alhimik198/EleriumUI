# Community Requests, Complaints & UI Wishlist Synthesis

Synthesized from `r/skyrimmods` UI overhaul discussions, Nexus Mods bug reports/feature requests, Ultrawide/4K user guides, and GitHub issue trackers across TrueHUD, SkyUI, Nordic UI, Untarnished UI, Edge UI, SkyHUD, CNO, and Wheeler.

---

## 1. Top Community Pain Points ("The UI Mod Spiral")

1. **Patch Hell & `.swf` File Overwrites**:
   - Users spend hours installing SkyUI -> Nordic/Untarnished/Edge UI -> TrueHUD -> CNO -> patches for Survival/Custom Skills/Bestiary, only to break layouts when one mod updates `hudmenu.swf` or `hud_extension_config.xml`.
   - **Requirement for Elerium UI**: Zero overwritten game `.swf` files. Render natively via DX11 `ImDrawList` and optionally suppress individual vanilla `HUDMenu` clips at runtime via `GFxValue` only for elements the user chose to replace.

2. **No True In-Game WYSIWYG HUD Editor**:
   - Almost every HUD mod requires editing fractional pixel numbers in an INI/MCM, closing MCM, squinting at a bar that only appears in combat, reopening MCM, and guessing coordinates again.
   - **Requirement for Elerium UI**: Full interactive canvas inside Skyrim:
     - Left-click & drag any widget anywhere on screen.
     - 8-point resize handles directly on the selected widget.
     - Snap-to-grid + magnetic alignment guides to viewport center and neighboring widgets.
     - **Preview Mode** forcing hidden/conditional widgets (Boss/Target, Shout, Stealth, Effects) visible with slider-driven test values while positioning.
     - Multi-step **Undo / Redo** (`Ctrl+Z` / `Ctrl+Y`).

3. **Ultrawide (`21:9`, `32:9`) & High-DPI Frustration**:
   - Vanilla/Scaleform HUDs pin bars and compasses to extreme corners (`0%` / `100%` X), causing neck strain on 32:9 monitors or stretched text on non-16:9 aspect ratios.
   - **Requirement for Elerium UI**: 9-point anchor positioning (`TL`..`BR`) combined with global **Safe-Zone Horizontal/Vertical Margins** (`safeZoneMarginX/Y`), automatically pulling edge-anchored widgets toward the central focal area—plus instant built-in `UltrawideSafe` preset.

4. **Forced Monolithic Aesthetics ("I don't want Elden Ring / or I DO want clean fantasy")**:
   - Players strongly disagree on style: purists want subtle rustic bars; minimalists want flat Untarnished/SkyHUD bars; others want skewed Nordic/Edge bars or custom textured frames.
   - **Requirement for Elerium UI**: Clean separation between **Layout/Telemetry** and **Visual Skin** per widget: rounding, skew angle, segmented dividers, 2-stop color gradients, shadow, outline, custom `.png`/`.dds` background & frame textures, font scale, and text layout (`None`, `InsideCenter`, `InsideSplit`, `Above`, `Below`).

5. **Screen Clutter vs Conditional Visibility**:
   - Players love clean immersion during exploration ("hide full bars"), immediate combat clarity ("fade in when < 100% or weapon drawn or in combat"), stealth feedback, and survival/buff visibility without opening menus.
   - **Requirement for Elerium UI**: Independent per-widget `VisibilityRule` supporting `Always`, `InCombat`, `WeaponDrawn`, `Sneaking`, `WhenDamaged` (resource < 99.5%), `HasTarget`, `HasActiveEffects`, plus `hideInMenus` / `hideInDialogue`, smooth fade-in/fade-out speeds, and separate min/max opacity.

6. **Extensibility for Survival & Gameplay Mods**:
   - Survival Mode / SunHelm / Frostfall / mod-added stamina/poise/ward/sanity meters track state in `TESGlobal` or actor values, forcing users to install brittle separate widgets.
   - **Requirement for Elerium UI**: Built-in `CustomGlobalBar` widget bound to any `TESGlobal` EditorID (with configurable `customMax`, label, color, and visibility rules) plus planned Phase 4 JSON bindings and `EleriumAPI.h`.

7. **Frame Pacing, FPS Impact & ENB / Community Shaders / FrameGen Compatibility**:
   - Poorly written ImGui overlays tank FPS via dynamic buffer reallocations, redundant `OMSetRenderTargets` through ENB `d3d11.dll`, or holding locks on the render thread.
   - **Requirement for Elerium UI**: Proven circular ring-buffer DX11 backend (`FastImGuiDX11`), lock-free exit when disabled, isolated ImGui context, cached render target sizes, zero `OMSetRenderTargets` thrash, and live `PerfStats` telemetry widget (`FPS`, `ms`, `draw µs`, `vertices`) for transparent benchmarking.

8. **Keyboard/Mouse + Gamepad Comfort**:
   - Support fine keyboard pixel nudging (Arrow keys + Shift), non-destructive mouse cursor switching in editor mode, and configurable global hotkeys (with live key capture) without stealing inputs in normal gameplay.
