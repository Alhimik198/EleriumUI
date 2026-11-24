# Elerium UI — Design Specification (v0.1.0 -> Future Phases)

## 1. Core Design Philosophy
**Elerium UI** is a universal, non-destructive, real-time HUD compositor and WYSIWYG layout studio for Skyrim SE/AE built in C++23 on `CommonLibSSE-NG` and `FastImGuiDX11`.

Core tenets:
1. **Everything Is Editable Live In-Game**: Every widget can be dragged anywhere on the screen, resized via 8 handles, snapped to a grid/guides, re-anchored across 9 screen anchor points without visual jump, re-styled (gradient, rounding, skew, segments, borders, font scale, custom `.png`/`.dds` textures), and assigned dynamic visibility rules.
2. **Coexistence First**: No `.swf` replacements. Opt-in runtime `GFxValue` suppression for individual vanilla `HUDMenu` clips (`Health`, `Magicka`, `Stamina`, `Compass`, `Shout`, `Stealth`, `Crosshair`, `EnemyHealth`, `ChargeMeters`).
3. **Layout vs Style Separation**: JSON presets store normalized anchors, offsets, dimensions, visual styling, textures, and visibility behavior cleanly so presets can be shared across 1080p, 1440p, 4K, and 21:9/32:9 Ultrawide monitors.

---

## 2. Coordinate, Anchor & Ultrawide Safe-Zone System

Every widget stores:
- `AnchorPoint anchor` (`TopLeft`, `TopCenter`, `TopRight`, `MiddleLeft`, `Center`, `MiddleRight`, `BottomLeft`, `BottomCenter`, `BottomRight`)
- `float offsetX, offsetY` — offset (in display pixels) from the anchored pivot on the safe viewport to the widget's corresponding pivot corner (`TL` widget pivot at `TopLeft`, center pivot at `Center`, `BR` pivot at `BottomRight`, etc.).
- `float width, height` — size in pixels.
- `float scale` — uniform visual/typography multiplier (`0.4 .. 3.0`).
- Global preset `safeZoneMarginX` (`0.0 .. 0.35`) and `safeZoneMarginY` (`0.0 .. 0.35`):
  - Computes safe rectangle:
    `safeLeft = W * safeZoneMarginX`, `safeRight = W * (1 - safeZoneMarginX)`, etc.
  - Edge anchors (`Left`/`Right`/`Top`/`Bottom`) attach to the **safe rectangle**, immediately pulling bars and compass inward on `21:9`/`32:9` monitors while keeping `Center` anchored at `(0.5 * W, 0.5 * H)`.
- **Anchor Reparenting**: Changing a widget's `anchor` inside the Inspector preserves its exact current screen position by inverting `ComputeWidgetRect` into new `offsetX/offsetY`.

---

## 3. Built-in Widget Catalogue (Phase 1 / v0.1.0)

| `WidgetKind` | Default Telemetry Source | Special Features |
|---|---|---|
| `HealthBar` | `Player` Health (`cur/max`), `IsInCombat` | 2-stop gradient, optional segments, lagging `Phantom` damage trail, `< lowThreshold` pulse, `WhenDamaged` auto-hide |
| `MagickaBar` | `Player` Magicka (`cur/max`) | Same rich bar renderer + independent alignment & text format (`InsideCenter`, `InsideSplit`, `Above`, `Below`, `None`) |
| `StaminaBar` | `Player` Stamina (`cur/max`) | Same rich bar renderer + sprint/exhaustion responsiveness |
| `ShoutCooldown` | `Player::GetVoiceRecoveryTime()` + equipped shout name | Tracks session peak cooldown (`shoutMax`), shows seconds remaining + Shout name, auto-hides when ready |
| `TargetBar` | `CrosshairPickData::targetActor` fallback `currentCombatTarget` | Target name, Level badge, Hostile/Friendly/Boss tinting, lagging phantom damage trail |
| `CompassStrip` | `Player::GetAngleZ()` heading + current Cell/Worldspace name | Smooth sliding degree ruler (`N / NE / E / SE / S / SW / W / NW`), major/minor ticks, center marker, degree & location label |
| `StealthIndicator` | `Player::IsSneaking()` + `HUDMenu` `StealthMeter` state | Stylized eye/diamond emblem + `HIDDEN` / `DETECTED` fill & color blend |
| `ActiveEffectsList` | `MagicTarget::GetActiveEffectList()` timed effects (`duration > 0`) | Buff vs detrimental badge color, duration progress bar, countdown (`14s` / `2m`) |
| `EquipmentSummary` | `GetEquippedObject(true/false)` + equipped Shout | L-Hand / R-Hand / Shout compact readout |
| `PlayerInfoClock` | `RE::Calendar` time/date, `GetGoldAmount()`, CarryWeight, Level | Over-encumbrance color warning when `carryCur > carryMax` |
| `CustomGlobalBar` | User-specified `TESGlobal` EditorID + `customMin`/`customMax` | Universal adapter for Survival Mode, SunHelm, Frostfall, custom mod meters |
| `PerfStats` | `Core::PerfMonitor` | Live FPS, frame time `ms`, Elerium draw `µs`, ImGui vertex count |

---

## 4. JSON Preset Format (`EleriumUI-Preset` v1)

Stored in `Data\SKSE\Plugins\EleriumUI\Presets\<name>.json`:
- `format`: `"EleriumUI-Preset"`
- `version`: `1`
- `name`, `author`, `savedAt`
- `safeZoneMarginX`, `safeZoneMarginY`
- `vanillaHud`: `{ hideHealth, hideMagicka, hideStamina, hideCompass, hideShout, hideStealth, hideCrosshair, hideEnemyHealth, hideChargeMeters }`
- `widgets`: array of serialized `HudWidgetConfig` objects (`id`, `label`, `kind`, `enabled`, `locked`, `zOrder`, `anchor`, `offsetX`, `offsetY`, `width`, `height`, `scale`, `fillDirection`, `barShape`, `segments`, `textLayout`, `visibility`, `style`, `customGlobalEdid`, `customMin`, `customMax`).
