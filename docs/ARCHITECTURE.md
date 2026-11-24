# Elerium UI — Software Architecture

## 1. Runtime Isolation & Hook Pipeline
- Self-contained SKSE64 `.dll` (`EleriumUI`, C++23, `/MT`, `CommonLibSSE-NG-alandtse` supporting SE `1.5.97` and AE `1.6.x` / `1.7.x`).
- **Alphabetic Load Order & Safety**: `EleriumUI.dll` loads before `MCMPrototype.dll` and `XRay.dll`. `Core::IsRelCallSite` (`include/Core/PatchGuard.h`) uses `::VirtualQuery` (`MEM_COMMIT` + `PAGE_EXECUTE*`), allowing clean trampoline chaining with any other SKSE DX11/input plugin.
- **Hooks**:
  - `UI::OverlayRenderer::EndFrameHook`: `RELOCATION_ID(75461, 77246) + 0x9` (`BSGraphics::Renderer::End+0x9`, main/render thread sync point in Creation Engine DX11).
  - `UI::HotkeyManager::ProcessInputQueueHook`: `RELOCATION_ID(67315, 68617) + 0x7B` with `RE::BSInputDeviceManager` `FallbackInputSink`.
  - Window procedure subclass (`GWLP_WNDPROC`) forwarding mouse/keyboard/scroll to isolated `ImGuiContext*` ONLY while the Studio Editor is open.

## 2. Fast Path, Threading & Resource Management
- **Lock-Free Idle Exit**: When `!editorOpen && !hudEnabled`, `EndFrameHook` performs zero mutex locks and forwards straight to `orig(a_windowID)`.
- **Render-Thread INI Persistence**: `OverlayRenderer::SetEditorOpen(false)` sets an atomic `saveIniRequested_` flag; `ImGui::SaveIniSettingsToMemory` runs exclusively on the render thread and dispatches atomic disk write off-thread (`SaveUiIniAsync()`).
- **Circular Ring DX11 Backend (`UI::FastImGuiDX11`)**: Single `WRITE_NO_OVERWRITE` vertex/index ring allocation (`262144` verts / `524288` indices), cached orthographic CB, `OMSetRenderTargets` invoked only on fallback RTV change, GS/HS/DS save skipped when unbound — minimizing interaction overhead with ENB `d3d11.dll` proxy and Community Shaders.
- **Texture Cache (`HUD::TextureManager`)**: Initializes alongside DX11 ImGui backend; loads custom widget `.dds` (`DirectX::CreateDDSTextureFromFile`) and `.png`/`.jpg` (`DirectX::CreateWICTextureFromFile`) textures lazily once and caches `ID3D11ShaderResourceView*` + dimensions (`ImTextureID`) with negative caching for missing paths.
- **SEH-Protected Engine Telemetry (`Game::GameTelemetry`, `Game::VanillaHudSuppressor`)**: All engine/Scaleform dereferences wrap `Utils::SafeStage` (`__try/__except`). `VanillaHudSuppressor` updates Scaleform `HUDMenu` `_visible` properties only on state transitions or new `HUDMenu` instances.

## 3. Module Breakdown

| Module | Single Responsibility |
|---|---|
| `Core/PatchGuard.h` | `VirtualQuery`-backed 5-byte `CALL` site validation for SKSE trampolines |
| `Core/Config.*` | Atomic `EleriumUI.ini` config manager (`[Hotkeys]`, `[General]`, `[Editor]`, `[Window]`) + 400ms auto-save |
| `Core/PerfMonitor.*`, `Core/MainTask.*` | Real FPS/DX11 timing metrics + `std::source_location` timed SKSE task dispatch |
| `Core/SessionManager.*` | Editor open/close, pause (`Main::freezeTime`), save/load unlock, HUD toasts |
| `Utils/SafeStage.h`, `FormUtils.*`, `KeyCodes.*` | SEH execution wrapper, UTF-8/atomic I/O, DirectInput/Mouse/Gamepad scancodes |
| `Game/GameTelemetry.*` | Reads vitals, shout cooldown, heading/cell, target, stealth, active effects, equipment, clock/gold/carry, and `TESGlobal` custom bars |
| `Game/VanillaHudSuppressor.*` | Non-destructive per-element `GFxValue` `_visible` control on `HUDMenu` (`_level0.HUDMovieBaseInstance`) |
| `HUD/HudTypes.*` | Widget enums/configs, JSON serialization (`EleriumUI-Preset` v1), 9-point anchor & safe-zone geometry math |
| `HUD/TextureManager.*` | Lazy DDS/WIC GPU texture loader & `ImTextureID` cache (`Microsoft::DirectXTK`) |
| `HUD/HudLayoutEngine.*` | Active preset state, Undo/Redo stacks, built-in presets (`EleriumDefault`, `MinimalistCenter`, `UltrawideSafe`), JSON preset CRUD |
| `HUD/HudCanvasRenderer.*` | Per-widget animation/phantom/fade evaluation, vector/textured `ImDrawList` rendering, drag/resize/snap-grid/guides editor overlay |
| `UI/FastImGuiDX11.*`, `OverlayRenderer.*` | Ring-buffered DX11 ImGui renderer, isolated ImGui context, merged `seguisym.ttf`, render-thread INI save |
| `UI/HotkeyManager.*`, `Theme.h`, `Localization.*` | Input hook/suppression, EN-default + RU localization, Elerium Studio dark theme |
| `UI/EditorWindow.*` | Studio window (`Widgets & Inspector`, `Vanilla HUD`, `Presets & Ultrawide`, `Settings & Perf`), compact mode, `[Window]` persistence |

## 4. User Data Files (`Data\SKSE\Plugins\`)
- `EleriumUI.ini` — hotkeys (`F8` editor), language (`en` default), active preset, grid/guides, `[Window]` geometry.
- `EleriumUI\EleriumUI_UI.ini` — ImGui internal layout cache.
- `EleriumUI\Presets\<PresetName>.json` — portable HUD layout/style/visibility/suppression presets.
- `EleriumUI\Textures\` — user-supplied `.png` / `.dds` backgrounds, frames, and icons.
