# Icon packs, skins and presets as files

Everything below lives under `Data/SKSE/Plugins/EleriumUI/`. Under a mod manager it can be shipped
as a separate mod; Elerium picks up the files with no code change. The lists in Studio (F8)
refresh with the rescan buttons, so you do not need to restart the game.

## Presets (`Presets/*.json`)

A preset is a whole HUD layout: the widgets, their positions, sizes, shapes, gradients, effects,
visibility rules and which vanilla HUD parts are hidden. Each `.json` file in the folder shows up
in the preset list under its file name.

- **Easiest way to make one:** build it in Studio and save it. The file is written here, and you
  can copy it to another setup or share it.
- **Built-in presets:** these are written to the folder only if the file is missing. Edit or
  delete them freely; delete a file to get the original back.

## Skins (`Skins/*.json`)

A skin is a look with no layout:

- colours (start, middle and end for every bar kind);
- the bar shape and skew;
- the gradient mode;
- the effects (gloss, sheen, glow, leading edge, ticks).

Applying a skin restyles the widgets of the current preset. You can save, edit and share skins the
same way as presets.

## Icons (`Icons/`)

You can replace any built-in vector glyph with a `.png` (preferred, with alpha) or a `.dds`.

| File | Replaces |
| --- | --- |
| `Icons/<key>.png` | HUD icon. Keys: `health magicka stamina sword dagger axe mace greatsword battleaxe bow crossbow staff fist shield torch ammo magic_fire magic_frost magic_shock magic_restore magic_alteration magic_conjuration magic_illusion magic_ward shout power potion poison food armor gold carry clock stealth boss oxygen hunger cold fatigue thirst warmth buff debuff xp loot companion summon` |
| `Icons/form_<Plugin.esp>_<FormID 8 hex>.png` | Icon for one specific item or spell, for example one added by another mod. |
| `Icons/compass/quest.png`, `quest_misc`, `quest_door`, `waypoint`, `enemy`, `enemy_boss` | Compass quest, waypoint and enemy markers. |
| `Icons/compass/marker_<N>.png` | Compass location marker, by map marker type number. 1 city, 2 town, 3 settlement, 4 cave, 5 camp, 6 fort, 7 Nordic ruin, 8 Dwemer ruin, 9 shipwreck, 10 grove, and so on: the numbers are the game's `MARKER_TYPE` values. |

A widget can also name any texture path directly. It is looked up in `Textures/`, then `Icons/`,
then `Data/`.

## Icons for other mods' effects (`effect_icons.json`)

Active effects of survival and other mods are recognised by name (hunger, thirst, fatigue, cold,
warmth, disease - English and Russian). Anything else can be mapped in
`Data/SKSE/Plugins/EleriumUI/effect_icons.json`:

```json
{
  "forms":    { "ccqdrsse001-survivalmode.esl|0x000123": "hunger" },
  "keywords": { "MagicFrostfallExposure": "cold" },
  "names":    { "вампиризм": "debuff" }
}
```

The value is an icon key: `hunger`, `thirst`, `fatigue`, `cold`, `warmth`, `buff`, `debuff`,
`poison`, `food`, `potion`, `magic_fire`, `magic_frost`, `magic_shock`, `magic_restore`,
`magic_alteration`, `magic_conjuration`, `magic_illusion`, `magic_ward`, `shout`, `power`, `clock`...
Hover an effect in the magic pane (Active effects) to see its `Plugin|0xID`. A picture of its own:
`Icons/form_<plugin>_<local id as 8 hex digits>.png` (the same works for a spell in the magic pane).

## Current limits

- **Map marker types:** the compass reads the game's map marker type. Locations that other mods
  add with vanilla marker types get the matching icon automatically. Marker types that exist only
  inside a SWF icon pack (SkyUI or CNO marker replacers) cannot be read, because Elerium does not
  render Flash. Give such a pack PNG or DDS files with the names above instead.
- **Inventory icons:** item icons are real 3D renders of the item's own model. Items from other
  mods therefore get a correct icon with no pack at all.
