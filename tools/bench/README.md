# The bench: Elerium UI without the game

Draws Studio, the settings and the HUD (in preview) into pictures, driven by a script. It is linked from the `.obj`
files of the last build, so it shows what the DLL would. What needs the game itself - the inventory, hiding of the
game's HUD, telemetry - is not reached here and has to be looked at in the game.

```
build.bat
python tools/bench/run.py                          every script in tools/bench/scripts
python tools/bench/run.py my.txt --lang en         one of your own
```

Needs Python with Pillow. Everything it makes is in `build/bench/` (not in git); each script gets a fresh copy of
`data/` and a player's folder of its own. Set `VCVARSALL` if Visual Studio is not found, `BENCH_TOOLSET` for another
compiler than 14.44 (it must be the build's).

A script is one word a line:

| word | what it does |
|---|---|
| `frames n` | draws n frames |
| `move x y`, `click x y`, `rclick x y`, `down`, `up`, `wheel n` | the mouse, on a 1920 x 1080 screen |
| `text ...` | typed |
| `shot name` | the next frame as `name.png` |
| `times` | how long each of the next six frames took |
| `scale f` | the interface scale |
| `boxes` | where each widget of the preset really draws, text included (`tools/arrange_presets.py` moves them apart by it; `--check` only tells) |
| `command name {json}` | a command of the bridge to The Elder Python Scrolls, as a script calls it (`docs/SPF_BRIDGE.md`) |
| `expand text` | a game description with its markup expanded |
| `load name`, `undo`, `flush`, `nudge`, `delete name` | the HUD preset |
| `simple 0/1`, `page n` | the simple mode, a page of the settings |
| `export name`, `import file` | a `.elerium` set |
| `preload` | the lists read ahead, as at the game's start |
| `loot ...`, `message ...` | a line in the feed: a thing picked up, a message of the game |
| `notes`, `report` | made-up notes for Diagnostics; its report saved |
| `spf name {json}` | a command of `docs/SPF_BRIDGE.md` (windows, HUD, settings), its answer printed; not those that need the game |
| `gamesize 0/1`, `sizes` | the HUD at `hud_scale` in Studio; what each widget grew by, `BAD` where two lie on each other |
| `hands` | things in the hands with made-up 3D icons |
| `character width name` | the character's column, the sets and the footer of the inventory, with made-up numbers |
| `skinfile name` | the windows' skin in use, written to a file |
| `cfg`, `info`, `stages` | the settings, the preset, the drawing's stages printed |
| `sleep ms` | waits |

`BENCH_SCREEN=3440x1440` draws on another screen (1920x1080 when not set). `BENCH_PRESETS=folder` adds copies of the presets in it.
