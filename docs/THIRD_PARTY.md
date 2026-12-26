# Third-party code

## Show Player In Inventory and FLICK (GPL-3.0)

The character view camera in `src/Game/PlayerPreview.cpp` is ported from:

- **Show Player In Inventory** by ItzIvy: https://github.com/ItzIvy05/Show-Player-In-Inventory
  - `MenuCamera.cpp`: the actor preparation (neutral face, levelled look, head tracking, locked controls) and the clear-front-corner check.
  - `ViewSwitchFix.cpp`: re-attaching weapons and shields after a first/third-person switch.
- **FLICK (FUCK)** by Fuzzlesz: https://github.com/Fuzzlesz/FUCK
  - `src/Camera/Maths.h`: `FrontView`, `MakeBodyPoints` and `FrameFullBody` (body framing).
  - `src/Camera/Manager.cpp`: writing the pose to the camera root and putting it back (`ApplyNode` / `RevertNode`), and the third-person update hook.
  - `src/System/Obstructions.cpp`: `CastRay` and `IsLineClear`. The obstruction hiding is a simplified version of its sight lines.

Both projects are licensed under the GNU General Public License v3.0. Because this code is part of
the plugin, the EleriumUI DLL must be distributed under GPL-3.0 too, with its source available.

## Wheeler (BSD-3-Clause)

- **Wheeler** by dTry: https://github.com/D7ry/wheeler
  - `src/bin/Utilities/Utils.cpp`: the addresses of the game's own "unequip spell" and "unequip shout"
    (`UnEquipSpell` / `UnEquipShout`), used by the weapon profiles in `src/Game/Loadouts.cpp`.

The profile switching (capture what is worn, take the row off, put the other set on; gear of
inactive profiles held back from the bag) follows the idea of Grid Inventory's loadout tabs and
SoulsyHUD's equipment sets; no code was copied from them.

## Grid Inventory (GPL-3.0)

- **Grid Inventory** by skypia0147: https://github.com/skypia0147-dev/grid-inventory
  - `plugin/src/ui/LootBarter.cpp`: the barter price formula (fBarterMin / fBarterMax and Speech,
    times the perk entry points, rounded once on the total), the vendor-list test (keywords,
    `notBuySell`), selling the merchant's own carried wares, and Speech experience - in
    `src/Game/Barter.cpp` and the trading part of `src/Game/InventoryModel.cpp`.
  - `plugin/src/ui/Grid.cpp` (soul gem recharge notes): the finding, measured in game, that
    `PlayerCharacter::AddSkillExperience` applies the skill's useMult / offset itself, so it is
    given a skill use, not finished XP (Speech in `Barter.cpp`, crafting in `CraftModel.cpp`).
  - `plugin/src/ui/LootBarter.cpp` (pickpocketing): the chance from the engine's
    `AIFormulas::ComputePickpocketSuccess`, every take / plant as the game's
    `PlayerCharacter::AttemptPickpocket` with the piece moved only if the attempt left it in place,
    Perfect Touch (0x058205) for worn gear and the Poisoned perk (0x105F28) applied outside the
    attempt - in the pickpocketing part of `src/Game/InventoryModel.cpp`.
  - `plugin/src/ui/UIRoot.cpp`, `GridMenu.cpp` (suppression): stepping aside for another window
    over the inventory rather than closing - any menu that takes the cursor, pauses the game or
    is modal counts (a property, not a list of names), the message box and the tutorial always,
    and a menu that leaves the stack without a close event cannot keep ours hidden - in
    `InventoryMenu::TrackOtherMenu` / `PruneOtherMenus` (`src/UI/InventoryMenu.cpp`).
  - `plugin/src/ui/Grid.cpp`, `Equip.cpp` (GI84 / GI85): a book is used through
    `ActorEquipManager::EquipObject`, which raises OnEquipped (quest scripts, the Elder Scroll),
    and the page is raised only if the engine raised none and the book is not held - in
    `InventoryModel::Use` (`src/Game/InventoryModel.cpp`). The F11 switch to the vanilla menus
    follows its F11 passthrough.

## TrueHUD (GPL-3.0)

- Source: TrueHUD by Ersh (`donors/hud_research/TrueHUD`), its public modder interface `src/TrueHUDAPI.h`.
- Used: the order of the virtual functions of `IVTrueHUD1` (SetTarget, SetSoftTarget, AddBoss,
  RemoveBoss, RegisterSpecialResourceFunctions) and their signatures, to wrap those entries of
  TrueHUD's own interface object (`src/Game/TrueHudBridge.cpp`). No TrueHUD code is copied; TrueHUD
  is called as before.

## skyrim-tweenmenu (GPL-3.0)

- Source: TweenMenu by jpsteel (https://github.com/jpsteel/skyrim-tweenmenu, `donors/hud_research/skyrim-tweenmenu`).
- Used in `src/UI/TweenWindow.cpp`: opening Wait by sending the Wait key's button event through the
  vanilla menu-open handler once the tween menu has closed (`TriggerVanillaWait`); the quest journal's
  opener address (`RELOCATION_ID(52428, 53327)`); the skills' sequence through the tween's own
  delegate (`HighlightMenu` 5, then `OpenHighlightedMenu` after 600 ms) and the Custom Skills mod
  event (`MetaSkillMenu_Open`); the option-file format (`Data/interface/tweenoptions/*.json`:
  `skseName` / `papyrus_event`, `menuName`, `category`, `priority`) and the header data (level, XP
  against the level threshold, the calendar's date string). The drawing is Elerium's own (ImGui).

## QuickLoot IE (GPL-3.0)

Source: `donors/hud_research/QuickLootIE` (`src/Input/InputManager.cpp`, `HandleGrab` / `TryGrab`).
The way the loot panel shares the Activate key with the game's grab is taken from it: the take waits
for the key to come up, and a hold longer than the game's `fZKeyDelay:Controls` starts the game's own
grab (`PlayerCharacter::StartGrabObject`) and marks the Activate handler as done, so the body is not
opened as well. Elerium's code is its own (`src/UI/LootPanel.cpp`).

## Mesh Rendering Framework (GPL-3.0)

Source: https://github.com/QTR-Modding/Mesh-Rendering-Framework (QTR-Modding / Thiago099), read at
commit c92dd6a (2026-09-17). The own item-icon renderer (`src/HUD/NifIconRenderer.cpp`) follows its
design and parts of its code: a Direct3D 11 device of its own on the game's video card instead of the
engine's item scene; reading the .nif through the game's resource streams and parsing it with nifly;
the shape transforms, the posing of skinned shapes by their bones, the visibility check, the material
read-out (alpha property, lighting / effect shader values, the texture slots and their remapping), the
tangent generation and the shading (normal maps in tangent and model space, specular, glow,
environment cube). Rewritten for still icons: no shadows, animation, face morphs or tints.

## nifly (GPL-3.0)

Source: https://github.com/ousnius/nifly, commit 108d7d6 (2026-12-06), vendored unchanged in
`extern/nifly` (tests and git metadata left out). Reads the item models for the own icon renderer.

## Other libraries

- **CommonLibSSE-NG** (MIT)
- **Dear ImGui** (MIT): its four core files are in `extern/imgui` (1.93.0, unchanged but for one call in `imgui_draw.cpp`), built with the marks of its test engine; the test engine itself is not used
- **QuickLoot API header** (MIT), and for QuickLoot IE 3.x its PluginRequests message protocol (MIT): the `XVER` / `XQRY` message layouts and the request numbers, written again in `src/UI/LootPanel.cpp`
- **The Elder Python Scrolls API header** (`include/API/SpfPluginApi.h`): copied unchanged from The Elder Python Scrolls (same author), used only when it is installed
- **Soul Collector API header** (`include/API/SoulCollectorAPI.h`): copied unchanged from Soul Collector (same author), header-only, used only when Soul Collector is installed
- **SKSE Menu Framework header** (`extern/SKSEMenuFramework/SKSEMenuFramework.h`, by Thiago099): copied unchanged, the framework's own client header; used only when SKSE Menu Framework is installed
- **nlohmann/json** (MIT)
- **DirectXTK** (MIT)
- **spdlog** (MIT)
