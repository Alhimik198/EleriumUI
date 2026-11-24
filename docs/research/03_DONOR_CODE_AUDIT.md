# Donor Code Audit: `X-ray` & `MCMPrototype` (Strictly Read-Only Sources)

Both donor codebases at `D:\SKSE_dev\X-ray` (`v2.14.0`, git `9884315`) and `D:\SKSE_dev\MCMPrototype` (`v1.0.1`) remain completely unmodified. This audit logs exact components studied, adapted, or fixed for **Elerium UI**.

---

## 1. Patterns & Code Adapted from `X-ray` (`v2.14.0`)

| Component | Source Location | Engineering Value & How Elerium UI Adapts It |
|---|---|---|
| **Circular Ring DX11 Backend** | `src/UI/FastImGuiDX11.cpp` / `.h` | Pre-allocates dynamic VB (`262144` verts) & IB (`524288` indices) with `D3D11_MAP_WRITE_NO_OVERWRITE` ring cursors, skips GS/HS/DS state save/restore unless bound, caches projection CB, handles ImGui 1.92 `ImTextureData` + `pcmd->GetTexID()` SRVs. Solves ENB `d3d11.dll` proxy frame spikes. |
| **Always-On HUD + Interactive Editor Split** | `src/UI/OverlayRenderer.cpp` (`EndFrameHook`, `RenderFrame`) | Unlike MCM-only panels that exit whenever the menu is closed, `X-ray` splits *HUD passive mode* (click-through, no cursor capture, hidden on `MainMenu`/`LoadingMenu`) from *interactive editor mode* (`mouse capture`, `WndProcHook`, `hover/click`). Elerium UI uses this exact split for always-on HUD vs drag-and-drop Studio Editor. |
| **No-Thrash RTV Cache** | `src/UI/OverlayRenderer.cpp` (lines 541–593) | Caches `cachedRtvPtr_`, `cachedRtvW_`, `cachedRtvH_`, skips redundant `OMSetRenderTargets` unless fallback RTV was bound. Critical for ENB + Community Shaders performance. |
| **Frame Telemetry & Main Task Profiler** | `include/Core/PerfMonitor.h`, `include/Core/MainTask.h` | Measures real `EndFrame` FPS independently of stale ImGui state when hidden, tracks DX11 draw µs and `std::source_location`-tagged `QueueMainTask` latency. Powers Elerium UI's `PerfStats` widget and Studio diagnostics. |
| **Canvas & Clip Utilities** | `src/UI/RadarWindow.cpp` (`ScopedNoAAAll`) | Clean RAII AA control for pixel-crisp vector outlines/grids without corrupting caller `ImDrawListFlags`. |
| **3D World-to-Screen Projection Math** | `include/Vision/DebugDraw3D.h`, `DebugDraw3DInternal.h`, `src/Vision/DebugDraw3D.cpp` | `CameraProj::BuildCameraProj` + `WorldToClip` + `ClipToScreen` + near-plane clipping recorded for **Phase 3** 3D floating actor/quest/loot bars. |

---

## 2. Patterns & Code Adapted from `MCMPrototype` (`v1.0.1`)

| Component | Source Location | Engineering Value & How Elerium UI Adapts It |
|---|---|---|
| **`VirtualQuery` PatchGuard (CRITICAL FIX vs X-ray)** | `include/Core/PatchGuard.h` | `X-ray`'s `PatchGuard.h` restricts `CALL` targets to `.text`, whereas SKSE loads plugins alphabetically (`EleriumUI.dll` -> `MCMPrototype.dll` -> `XRay.dll`). Using `MCMPrototype`'s `VirtualQuery(..., MEM_COMMIT + PAGE_EXECUTE*)` ensures `EleriumUI` safely chains onto any existing SKSE trampoline (`EndFrame+0x9`, `ProcessInputQueue+0x7B`). |
| **Render-Thread-Only ImGui INI Save** | `src/UI/OverlayRenderer.cpp` (`RequestSaveUiIni`) | Eliminates cross-thread `ImGuiContext*` race when closing UI panels: `SetEditorOpen(false)` only sets an atomic flag consumed inside `EndFrameHook` / `RenderFrame` on the render thread. |
| **Dual Input Hook + Live Rebinding** | `src/UI/HotkeyManager.cpp` | Hooks `RELOCATION_ID(67315, 68617) + 0x7B` with `FallbackInputSink` fallback, input suppression when editor is open (allowing normal game pass-through when only HUD is active!), live DXScanCode key capture, and `Ctrl+Z` / `Ctrl+Y` / Arrow-nudge shortcuts. |
| **DXScanCode Table & Badges** | `include/Utils/KeyCodes.h`, `src/Utils/KeyCodes.cpp` | Complete keyboard (`1..221`), mouse (`256..265`), and gamepad (`266..281`) bidirectional name/code converter. |
| **Atomic Config & `[Window]` Persistence** | `include/Core/Config.h`, `src/Core/Config.cpp`, `src/UI/OmniMcmWindow.cpp` | Immediate flush on drag/resize release + 400ms `MaybeAutoSave()` + `WriteTextFileAtomic`. |
| **Session & Pause Safety** | `src/Core/SessionManager.cpp` | Safe `RE::Main::freezeTime` save/restore, `OnPreLoadGame()` unlock on death/reload while editor is open, `RE::SendHUDMessage::ShowHUDMessage` toast notifications. |
| **SEH VM/Pointer Guard & Helpers** | `include/Utils/SafeStage.h`, `include/Utils/FormUtils.h` | `__try/__except` guard free of C++ unwind objects inside `__try` for safely reading `HUDMenu` / `CrosshairPickData` / `ActiveEffect` pointers; `FormUtils` atomic file writes & UTF-8 path helpers. |
| **Localization & Fonts** | `src/UI/Localization.cpp`, `src/UI/OverlayRenderer.cpp` | English (`"en"`) default with live Russian switch (`Tr(en, ru)`), plus `segoeui.ttf` (Cyrillic) + `seguisym.ttf` symbol merging. |
| **Build & `/MT` Static Pipeline** | `CMakeLists.txt`, `build.bat`, `cmake/*` | Single self-contained SKSE `.dll` (`x64-windows-static`, `/MT`, C++23, `/utf-8`, CommonLibSSE-NG SE 1.5.97 + AE 1.6.x/1.7.x) + optional MO2 mod deploy (`ELERIUM_DEPLOY_DIR`). |

---

## 3. Coexistence with User Modpack (`X:\LastriumApp\legacy-build-9\modpack\mods`)

UI/HUD mods observed in the target modpack:
- `SkyUI`, `Untarnished UI 1.1.6`, `TrueHUD - HUD Additions`, `Compass Navigation Overhaul`, `Infinity UI`, `Wheeler - Quick Action Wheel Of Skyrim`, `dMenu`, `Better Third Person Selection - BTPS`, `NEW UI - QuickLoot EE`, `FOLLOWER HUD - Party Combat Parameters`, `MCM Prototype`, `Sovngarde - A Nordic Font`.

Elerium UI coexistence design:
- **Zero `.swf` files shipped**: never overwrites SkyUI, Untarnished UI, CNO, or TrueHUD flash assets.
- **Opt-in `VanillaHudSuppressor`**: ships with all hide flags `false` by default in `EleriumDefault` so vanilla/Untarnished/CNO/TrueHUD remain visible until the user selectively toggles individual vanilla elements (`Health`, `Magicka`, `Stamina`, `Compass`, `Shout`, `Stealth`, `Crosshair`, `EnemyHealth`, `ChargeMeters`).
- **Non-conflicting Hotkeys**: defaults `toggle_editor = F8` (`0x42`), keeping `F6` free for `MCM Prototype` (`MCMPrototype.ini`) and leaving `X-Ray` and ENB keys untouched.
- **Plugin Load Order Safety**: `EleriumUI.dll` loads alphabetically before `MCMPrototype.dll` and `XRay.dll`. Its own `PatchGuard.h` uses `VirtualQuery`, and its `EndFrameHook` passes `a_windowID` cleanly to `orig(a_windowID)`.
