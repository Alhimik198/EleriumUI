# Elerium UI Public C++ SDK (`EleriumAPI.h`)

**Elerium UI v0.3.0+** exposes a dependency-free, ABI-safe C++17+ SDK (`include/API/EleriumAPI.h`) allowing third-party SKSE64 plugins to render live meters, status badges, notifications, floating combat numbers, and custom boss bars inside Elerium UI's DX11 HUD Studio — without needing ImGui or graphics hooks of their own.

Any widget registered through `EleriumAPI::IVersion1` automatically inherits Elerium's WYSIWYG drag-and-drop placement, 8-handle resize, skins, vertical/radial orientations, 9-slice textures, boolean condition visibility rules, and preset JSON persistence (`WidgetKind::ExternalPluginWidget`).

---

## 1. Obtaining `EleriumAPI::IVersion1`

Copy `include/API/EleriumAPI.h` into your SKSE plugin project (it has zero dependencies on CommonLibSSE-NG, ImGui, or nlohmann/json) and request the interface after `SKSE::MessagingInterface::kPostLoad` or `kPostPostLoad`:

```cpp
#include "API/EleriumAPI.h"

namespace
{
    EleriumAPI::IVersion1* g_elerium = nullptr;

    void OnSkseMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        if (a_msg && a_msg->type == SKSE::MessagingInterface::kPostPostLoad) {
            g_elerium = static_cast<EleriumAPI::IVersion1*>(
                EleriumAPI::RequestPluginAPI(SKSE::GetMessagingInterface()));

            if (g_elerium) {
                EleriumAPI::WidgetDesc desc{};
                desc.pluginName = "MySpellMod";
                desc.widgetKey = "arcane_charge";
                desc.displayLabel = "Arcane Charge";
                desc.visualKind = EleriumAPI::WidgetVisualKind::ProgressBar;
                desc.initialValue = 0.0f;
                desc.maxValue = 100.0f;
                desc.fillStart = { 0.42f, 0.72f, 1.00f, 1.0f };
                desc.fillEnd = { 0.78f, 0.36f, 0.96f, 1.0f };
                desc.showValueNumbers = true;
                desc.showPercent = true;
                desc.autoSpawnInPreset = true;

                g_elerium->RegisterWidget(desc);
            }
        }
    }
}
```

### Direct DLL Export Fallback
`RequestPluginAPI()` dispatches SKSE message `0x454C5549` (`'ELUI'`) to `"EleriumUI"` and automatically falls back to `GetModuleHandleA("EleriumUI.dll")` + `GetProcAddress(..., "Elerium_RequestPluginAPI")` if SKSE wildcard messaging is unavailable.

---

## 2. API Reference (`EleriumAPI::IVersion1`)

| Method | Purpose | Thread Safety |
|---|---|---|
| `GetInterfaceVersion()` | Returns `1` (`InterfaceVersion::V1`). | Thread-safe |
| `GetEleriumVersion()` | Packed `(major << 16) \| (minor << 8) \| patch` (`0x000300` for v0.3.0). | Thread-safe |
| `RegisterWidget(desc)` | Registers a custom bar/badge/radial widget and optionally spawns it into the active preset. | Thread-safe |
| `UnregisterWidget(plugin, key)` | Unregisters widget live state (preset JSON placement stays intact). | Thread-safe |
| `SetWidgetValue(plugin, key, cur, max, textOverride)` | Updates current/max value and optional formatted text string override (`nullptr` uses Elerium's formatter). | Thread-safe |
| `SetWidgetLabel(plugin, key, label)` | Dynamically updates widget title. | Thread-safe |
| `SetWidgetColors(plugin, key, start, end)` | Overrides bar gradient colors dynamically at runtime. | Thread-safe |
| `SetWidgetVisible(plugin, key, visible)` | Soft-hides or shows the widget without removing it from the preset. | Thread-safe |
| `PushNotification(desc)` | Enqueues an entry into Elerium's `NotificationFeed` widget. | Thread-safe |
| `SpawnFloatingDamage(desc)` | Spawns a 3D/screen floating combat number (or healing popup). | Thread-safe |
| `PinBossActor(formId, labelOverride)` | Pins an arbitrary actor as the active `BossBar` target regardless of boss heuristics. | Thread-safe |
| `ClearPinnedBossActor()` | Clears the pinned boss override. | Thread-safe |

---

## 3. Pushing Notifications, Combat Popups & Custom Bosses

```cpp
// Push a custom mod event notification into Elerium's NotificationFeed
EleriumAPI::NotificationDesc note{};
note.text = "Spell Mastery Increased";
note.count = 1;
note.iconId = 21;       // 21 = MagicAlter, 17 = MagicFire, 42 = BuffUp, 45 = LootBag
note.durationSec = 4.0f;
g_elerium->PushNotification(note);

// Spawn a floating elemental damage number on a target Actor
EleriumAPI::DamageNumberDesc dmg{};
dmg.amount = 185.0f;
dmg.damageKind = 7;     // 0=Physical, 1=Crit, 2=Sneak, 3=Power, 4=Block, 5=Fire, 6=Frost, 7=Shock, 8=Poison, 9=Magic, 10=Heal
dmg.isCrit = true;
dmg.targetFormId = targetActor->GetFormID();  // If worldX/Y/Z == 0, Elerium resolves torso coords automatically
g_elerium->SpawnFloatingDamage(dmg);

// Pin a scripted encounter NPC to Elerium's BossBar
g_elerium->PinBossActor(bossRef->GetFormID(), "Arch-Curate Vyrthur");
```

### `DamageNumberDesc::damageKind` Values
`0` Physical, `1` Crit, `2` Sneak, `3` Power Attack, `4` Blocked, `5` Fire, `6` Frost, `7` Shock, `8` Poison, `9` Magic, `10` Heal, `11` Player Taken.

---

## 4. Testing Without an External Plugin
Open **Elerium UI Studio (`F8`) -> Settings & Perf -> Public SDK (EleriumAPI v1)** and click:
- **Register Demo SDK Widget** — spawns and animates `EleriumDemo::arcane_resonance` live so you can move, resize, skin, and condition-gate it.
- **Send Demo SDK Notification + Damage** — tests SDK notification feed + floating damage injection.
