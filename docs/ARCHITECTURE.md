# Elerium UI — Software Architecture

## 1. Runtime Isolation & Hook Pipeline
- Self-contained SKSE64 `.dll` (`EleriumUI`, C++23, `/MT`, `CommonLibSSE-NG-alandtse` supporting SE `1.5.97` and AE `1.6.x` / `1.7.x`).
- **Alphabetic Load Order & Safety**: `EleriumUI.dll` loads before `MCMPrototype.dll` and `XRay.dll`. `Core::IsRelCallSite` (`include/Core/PatchGuard.h`) uses `::VirtualQuery` (`MEM_COMMIT` + `PAGE_EXECUTE*`), allowing clean trampoline chaining with any other SKSE DX11/input plugin.
- **Hooks & Event Sinks**:
  - `UI::OverlayRenderer::EndFrameHook`: `RELOCATION_ID(75461, 77246) + 0x9` (`BSGraphics::Renderer::End+0x9`, main/render thread sync point in Creation Engine DX11).
  - `UI::HotkeyManager::ProcessInputQueueHook`: `RELOCATION_ID(67315, 68617) + 0x7B` with `RE::BSInputDeviceManager` `FallbackInputSink`.
  - `Game::CombatTracker::CharacterDamageHook` & `PlayerDamageHook`: VTable hooks on `RE::Character::VTABLE[0]` and `RE::PlayerCharacter::VTABLE[0]` slot `0x104` (`Actor::HandleHealthDamage`) with thread-local re-entrancy guard and `SafeStage` protection.
  - Game event sinks: `MenuOpenCloseEvent` (lock-free menu bitmask in `GameTelemetry`), `TESHitEvent` (16-entry ring buffer for element/sneak/power/block classification), and `TESContainerChangedEvent` (loot feed notifications).
  - Window procedure subclass (`GWLP_WNDPROC`) forwarding mouse/keyboard/scroll to isolated `ImGuiContext*` ONLY while the Studio Editor is open.

## 2. Fast Path, Threading & Zero-Allocation Hot Loops
- **Lock-Free Idle Exit & Fast Atomics**: When `!editorOpen && !hudEnabled`, `EndFrameHook` performs zero mutex locks and forwards straight to `orig(a_windowID)`. `Core::ConfigManager` exposes lock-free atomics for `hudEnabled`, `language` (`Localization::Tr`), `snapToGrid`, `showGuides`, and `gridSize`.
- **Copy-on-Write Published Presets (`HUD::HudLayoutEngine`)**: Mutations publish an immutable `std::shared_ptr<const PublishedPreset>` with pre-sorted `zOrder` indices and capability flags (`needsWorldActors`, `needsCompanions`, `needsBoss`), eliminating per-frame preset cloning and sorting.
- **Double-Buffered Telemetry (`Game::GameTelemetry`)**: Alternates pre-allocated `buffers_[2]` across frames, separates fast per-frame vitals/target reads from 6-tick equipment/effects/binding evaluation and 20-tick world/XP metadata reads, and uses cached `DataBindingProvider` form lookups.
- **Render-Thread INI Persistence**: `OverlayRenderer::SetEditorOpen(false)` sets an atomic `saveIniRequested_` flag; `ImGui::SaveIniSettingsToMemory` runs exclusively on the render thread and dispatches atomic disk write off-thread (`SaveUiIniAsync()`).
- **Circular Ring DX11 Backend (`UI::FastImGuiDX11`)**: Single `WRITE_NO_OVERWRITE` vertex/index ring allocation (`262144` verts / `524288` indices), cached orthographic CB, `OMSetRenderTargets` invoked only on fallback RTV change, GS/HS/DS save skipped when unbound — minimizing interaction overhead with ENB `d3d11.dll` proxy and Community Shaders.
- **Zero-Alloc Texture & Icon Caches (`HUD::TextureManager`, `HUD::IconRenderer`)**: `shared_mutex` + transparent `std::string_view` case-insensitive hash lookup + cached per-FormID and category icon resolution backed by procedural `ImDrawList` vector fallbacks.
- **Cached Scaleform Handles (`Game::VanillaHudSuppressor`)**: Caches resolved `GFxValue` clips per `GFxMovieView*` and re-asserts `_visible = false` / `_alpha = 0` periodically against ActionScript resets without string path parsing.
- **SEH-Protected Engine Access (`Utils::SafeStage`)**: All engine/Scaleform/VTable/quest-target dereferences execute inside SEH guards (`__try/__except`).
- **Spinlock Discipline (`Game::CompassTracker`)**: `PlayerCharacter::GetQuestTargetsLock()` is held strictly to copy `(TESQuest*, TESQuestTarget*)` pointers; tracking refs and names resolve outside the lock.
- **Public ABI Isolation (`include/API/EleriumAPI.h`)**: Pure virtual `IVersion1` with protected non-virtual destructor exported via `Elerium_RequestPluginAPI` and SKSE Messaging (`0x454C5549`).

## 3. Module Breakdown

| Module | Single Responsibility |
|---|---|
| `API/EleriumAPI.h`, `API/EleriumApiServer.*` | Dependency-free C++17+ public SDK v1, SKSE messaging listener, `Elerium_RequestPluginAPI` export, external widget store |
| `API/SpfBridge.*`, `API/SpfPluginApi.h` | Commands for The Elder Python Scrolls (JSON): window state, item lists, use / take / store / buy / sell ([SPF_BRIDGE.md](SPF_BRIDGE.md)) |
| `UI/TutorialHints.*` | Closes the game's first-time hint of a menu Elerium replaced (`TutorialMenu` vtable, `ProcessMessage`) |
| `Core/PatchGuard.h` | `VirtualQuery`-backed 5-byte `CALL` site validation for SKSE trampolines |
| `Core/Config.*` | Atomic `EleriumUI.ini` config manager + lock-free fast-path atomics + 400ms auto-save |
| `Core/PerfMonitor.*`, `Core/MainTask.*` | Real FPS, per-stage microsecond breakdown (Telemetry/3D/2D/Editor/DX11), `MainTask` dispatch |
| `Core/SessionManager.*` | Editor open/close, pause (`Main::freezeTime`), save/load/revert resets, HUD toasts |
| `Utils/SafeStage.h`, `FormUtils.*`, `KeyCodes.*` | SEH execution wrapper, UTF-8/atomic I/O, DirectInput/Mouse/Gamepad scancodes |
| `Game/DataBindingProvider.*` | `TESGlobal` catalog + cached resolver, `ActorValue`, Survival presets, computed stats, stages |
| `Game/ConditionEvaluator.*` | `AND`/`OR`/`NOT` condition group evaluator (perks, spells, equipped gear, keywords, AV/globals) with cached lookups |
| `Game/CompassTracker.*` | Throttled static quest/waypoint/location scanner + per-frame 3D bearing/distance/elevation/hostile projection |
| `Game/ProfileAutoSwitcher.*` | `AutoProfiles.json` manager for per-character save presets and debounced combat-build auto-switching |
| `Game/CombatTracker.*` | `HandleHealthDamage` (`0x104`) vtable hooks, `TESHitEvent`/`ContainerChanged` sinks, 3D actor/boss/companion scan, SDK event bridges |
| `Game/GameTelemetry.*` | Double-buffered telemetry snapshot, `MenuOpenCloseEvent` bitmask, hand/magic/charge/poison/ammo inspection, condition eval |
| `Game/VanillaHudSuppressor.*` | Cached non-destructive `GFxValue` `_visible`/`_alpha` control on `HUDMenu` |
| `HUD/HudTypes.*` | 22 widget enums, compass & boolean condition structs, horizontal/vertical/radial/item/world HUD configs, JSON v3 (`v1`/`v2`-compatible) |
| `HUD/TextureManager.*` | Lazy DDS/WIC GPU texture loader & zero-alloc `shared_mutex` `ImTextureID` cache (`Microsoft::DirectXTK`) |
| `HUD/IconRenderer.*` | Per-FormID & category texture resolver + 48 procedural vector item/magic/survival icons |
| `HUD/BarPrimitives.*` | Horizontal/vertical/radial/chevron/skewed/segmented bar drawer, per-vertex gradients & 9-slice rendering |
| `HUD/CompassRenderer.*` | Vector compass ribbon renderer (quest, door, waypoint, `MARKER_TYPE` location & hostile glyphs, elevation arrows, focused objective) |
| `HUD/SkinManager.*` | Decoupled `SkinPack` JSON loader/saver + 5 built-in theme styles applied without moving layout |
| `HUD/HudLayoutEngine.*` | CoW `PublishedPreset`, Undo/Redo (64 depth), 6 built-in presets (`Default`, `MinimalistCenter`, `UltrawideSafe`, `VerticalSidebars`, `MageArcane`, `StealthArcher`), single-widget JSON export/import |
| `HUD/WorldHudRenderer.*` | 3D world-to-screen `CameraProj`, floating enemy/ally/neutral bars, floating damage numbers, reticle hit marker |
| `HUD/HudCanvasRenderer.*` | 2D modular widget canvas, SDK widget rendering, animations/phantoms, Diamond Cross & icon views, WYSIWYG drag/8-handle resize |
| `UI/FastImGuiDX11.*`, `OverlayRenderer.*` | Ring-buffered DX11 ImGui renderer, isolated ImGui context, merged `seguisym.ttf`, render-thread INI save |
| `UI/HotkeyManager.*`, `Theme.h`, `Localization.*` | Input hook/suppression, EN-default + lock-free RU localization, Elerium Studio dark theme |
| `UI/EditorWindow.*`, `UI/EditorInspector.cpp`, `UI/EditorPanels.*`, `UI/ScreenElements.*` | Studio UI (bar, widget list, inspector, who-draws-what table), compass/condition/auto-profile/SDK panels, searchable `TESGlobal` picker, performance profiler |

## 4. User Data Files (`Data\SKSE\Plugins\`)
- `EleriumUI.ini` — hotkeys (`F8` editor), language (`en` default), active preset, grid/guides, `[Window]` geometry.
- `EleriumUI\EleriumUI_UI.ini` — ImGui internal layout cache.
- `EleriumUI\AutoProfiles.json` — per-character preset bindings and combat-build auto-switch mappings.
- `EleriumUI\Presets\<PresetName>.json` — portable HUD layout/style/condition/compass/world-HUD/suppression presets.
- `EleriumUI\Skins\<SkinName>.json` — decoupled visual style & color/texture packs.
- `EleriumUI\Textures\` — user-supplied `.png` / `.dds` backgrounds and 9-slice frames.
- `EleriumUI\Icons\` — custom `.png` / `.dds` category icons (`sword.png`, `magic_fire.png`, etc.) or FormID thumbnails (`form_<plugin>_<localFormID:08X>.png`).
