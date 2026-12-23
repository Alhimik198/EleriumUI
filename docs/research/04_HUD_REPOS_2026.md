# Research round 2 (2026-11-25): modern HUD / inventory repositories

What was read (shallow clones in `D:\SKSE_dev\donors\hud_research`, read-only):

| Repo | License | What we take (ideas, not code) |
|---|---|---|
| `skypia0147-dev/grid-inventory` (Nexus 188733) | GPL-3.0 + Modding Exception | Grid inventory inside a custom `RE::IMenu`; item icons captured from the item's own 3D model; two-backdrop matte; crash guards around `Inventory3DManager` |
| `patchulidev/ModExplorerMenu` | GPL-3.0 | Original backbuffer-capture technique (`Item3DPreview`): save rect → clear → `Inventory3DManager::Render()` → copy → restore |
| `ersh1/TrueHUD` | GPL-3.0 + exceptions | Phantom/penalty/flash colours, special bar (stagger) through its API, boss bar stacking, recent loot, per-group (hostile/teammate/other) display modes |
| `D7ry/wheeler` | BSD-3 | Radial wheel: wheels → slots → items, hold/toggle hotkey, slow time while open, edit mode inside inventory |
| `MissCorruption/QuickLootIE` | GPL-3.0 | Container peek list without opening the menu |
| `lextpf/glyph` | GPL | Nameplates with level-tier styles, console commands for toggles, perf HUD |
| `ceejbot/soulsy` | GPL-3.0 | Souls-style cycling hotkey slots |
| `alexsylex/CompassNavigationOverhaul` | MIT | Compass + quest list, runtime Scaleform injection |
| `Fuzzlesz/ImmersiveHUD-SKSE` | MIT | Context fades (combat, drawn, sneaking, not-full resources) |

None of the GPL code is copied into Elerium UI. The engine facts below (function IDs, field meanings,
measured behaviour) are facts about the game and are re-implemented from scratch.

## 3D item capture — how it really works

1. Only inside a **custom `IMenu` with `kCustomRendering` + `kPausesGame`**: `PostDisplay()` runs in the
   UI render pass, which is the only place `Inventory3DManager::Render()` draws, and it draws nothing
   while the game is running.
2. `Inventory3DManager::Begin3D(kInventory)` when the menu opens, `LoadInventoryItem(obj, nullptr)` per
   item, `Render()` each capture, `End3D()` on close (all present in CommonLibSSE-NG).
3. The model is drawn **into the back buffer**. Capture = copy the rect around the model's projected
   centre (`UI3DSceneManager::viewFrustum` + model `local.translate.y` gives world→pixel ratio), then put
   the saved pixels back so nothing is ever visible.
4. **Transparency**: render the same model over black and over white. Where both agree the pixel is
   opaque; the difference is the transparency (`a = 1 - (white - black)`), colour comes from the black
   pass. No guessing with a chroma key (veils, glass, enchant glow survive).
5. Rotation and position live on the model node (`local.rotate` / `local.translate`, then
   `NiAVObject::Update`). Wait ≥ 2 frames after the node changes before accepting pixels.
6. Lighting comes from the menu lamp **plus the world's directional ambient** (dark interior → dark
   icons). Icons should be captured in daylight for a consistent set; a "Re-capture" button is needed.

### Crash rules learned the hard way (grid-inventory changelog)
- Never call `End3D` while a load is in flight (`loadTask` set, an entry with null `spModel`,
  `worldBound.radius <= 0`, or null `itemBase`/`modelObj`). Retry once per real frame, give up after
  ~300 frames and do **not** reuse that scene.
- Never call `UnloadInventoryItem` right before `End3D` (Clear3D does not free the slot; End3D then walks
  a cleared entry → CTD).
- `loadedModels` holds 7 entries; when it reaches ~5, reset the scene (End3D + Begin3D) — only if safe.
- The engine dedupes models that share a `.nif` (enchanted variants): find the loaded model by path too.
- Never load a `LeveledItem`; guard `skyrim_cast` on engine-owned form pointers with try/catch.
- The vanilla `InventoryMenu` uses the same manager: a scene left from a previous session is not ours.

## Feature ideas collected for the roadmap
- Grid inventory: rarity frames (enchanted / unique), new-item highlight, quest/stolen/favourite marks,
  comparison tooltip against the equipped item, 3D inspect (rotate/zoom), equipment doll, gear sets.
- Hotbar / cycling slots (Soulsy), radial wheel with slow-time (Wheeler).
- Target info: level-tier nameplates (glyph), TrueHUD-style special (stagger) bar and phantom/penalty
  colours, insufficient-resource flash.
- Container peek (QuickLoot), detection meter, radar, directional damage indicator.
