# Bridge to The Elder Python Scrolls (SPF)

Scripts of The Elder Python Scrolls can see and use Elerium's windows. Elerium replaces the
game's inventory, container and trade menus, so their Scaleform lists are gone before a script can read them.

- On `kDataLoaded` Elerium asks for SPF's interface (`SPF_MSG_REQUEST_API`, sent to everyone) and registers its commands under
  the id `EleriumUI`. The log says *[SPF] The Elder Python Scrolls found*. Without SPF nobody answers and nothing else happens.
- Code: `src/API/SpfBridge.cpp` (the items), `src/API/SpfUiCommands.cpp` (windows, benches, HUD, settings). `include/API/SpfPluginApi.h` is SPF's own C header, copied unchanged.
- From Python: `spf.plugins.invoke_plugin_command("EleriumUI", "state", {})`.

## Rules

- Arguments and answers are JSON objects. FormIDs and `sig` are whole numbers. An item is `form_id` + `sig` (which copy:
  enchanted, tempered, named...); without `sig` the first copy that can be moved is taken.
- An error is `{"code": "...", "error": "code: text"}`.
- Commands run on the game's main thread (`notify` does not need it). `timeout`: the game did not get to it within 1.5 s and never will, nothing was done.
  `no_answer`: it began but did not end in time.
- `take` / `store` never trade and `buy` / `sell` only trade: in the model they are the same calls, told apart by what is open.
- `buy` and `sell` are done at once, past the deal table of `barter_deal_mode`.

## Commands

| Command | Arguments | Answer |
|---|---|---|
| `state` | | `protocol`, `version`, `open`, `page`, `mode`, `covered`, `vanilla_menus`, `container_id`, `container_name`, `owned`, `merchant_id`, `merchant_gold`, `gold`, `carry`, `carry_max` |
| `open` | `ref?` | `open`. With `ref`: a loaded, unlocked container or a body. Waits up to 2 s |
| `close` | | `open` |
| `vanilla_menus` | `on?` | `on`. The same switch as `F11`; without `on` it only reads |
| `items` | `side?` (`bag` / `other`), `offset?`, `limit?` (1-100) | `side`, `total`, `offset`, `next_offset` (null at the end), `revision`, `items` |
| `use` | `form_id`, `sig?`, `left?` | `queued`, `closes_window` (books and poisons are used once the window has closed) |
| `favorite` | `form_id`, `sig?`, `on?` | `favorite`, `queued` |
| `take`, `store`, `drop` | `form_id`, `sig?`, `count?` | `form_id`, `sig`, `requested`, `moved` |
| `buy`, `sell` | the same | the same and `total`, the gold for `requested` |
| `take_all` | | `moved` |
| `notify` | `text`, `seconds?` (0.5-60), `color?` (`"#RRGGBB"`) | `ok`, `seconds`, `truncated` |

- `mode`: `closed`, `bag`, `container`, `barter`, `pickpocket`, `follower`, `gift_give`, `gift_take`, `other` (a page without items).
- `moved` is counted in the player's bag before and after, by form: `0` when nothing came of it (caught stealing, a follower who
  can't carry more), `null` when it was asked for but could not be counted.
- `notify` shows words in Elerium's notification feed as they are, wrapped, with `\n` as a new line. Over 400 characters the rest is
  cut off (`truncated`). Without `seconds` it stays for as long as it takes to read. The box grows for a long text. It does not
  wait for the game's main thread: `ok` means it was put in the feed, and where the feed is hidden (menus, dialogue) it is not seen.
- An item: `form_id`, `sig`, `name`, `category`, `count`, `available`, `worn`, `worn_left`, `favorite`, `stolen`, `quest`,
  `enchanted`, `value`, `weight`, `rating`, `price` (one, while trading), `tradable`, `pick_chance` (-1 when not pickpocketing).
  `available` leaves out what is worn or kept for an outfit or a quick slot.
- A page of `items` may be shorter than `limit`, so that it fits SPF's 64 KB. `revision` goes up twice a second while the window
  is open; it does not tell that something changed.
- Codes: `bad_args`, `not_in_game`, `timeout`, `no_answer`, `failed`, `already_open`, `cannot_open`, `not_lootable`, `wrong_mode`,
  `window_closed`, `covered` (another menu is over the window), `no_item`, `not_available`, `quest_item`, `not_enough_gold`,
  `merchant_no_gold`, `not_tradable`; `notify`: `hud_off`, `feed_off` (the preset has no feed, or it is off), `busy`.

## Windows, HUD and settings

What a tester or a script needs to see and drive Elerium's own windows, which are drawn with ImGui and have no Scaleform to read.
`preset`, `skin`, `bundle`, `theme`, `scale` and `settings` change the player's own settings and are **kept**, as if set in the window:
read the value first and put it back. A change to a ready-made preset (a HUD skin too) makes the player's copy "<name> (mine)".

| Command | Arguments | Answer |
|---|---|---|
| `page` | `open?`, `section?`, `tab?`, `view?`, `widget?`, `preview?` | `window`, `page`, `tab`, `side_tabs`, `settings`, `view`, `widget`, `preview`, `covered` |
| `pointer` | `action?`, `x?`, `y?`, `to_x?`, `to_y?`, `amount?`, `text?`, `key?`, `mods?` | the answer of `page`, `done`, `pointer` |
| `ui` | `window?`, `search?`, `texts?`, `offset?`, `limit?` (1-500) | `screen`, `total`, `offset`, `next_offset`, `items` |
| `widgets` | `id?` | `preset`, `drawn`, `why`, `screen` [w, h], `widgets` |
| `craft` | `do?`, `id?`, `index?`, `count?`, `name?`, `power?`, `confirm?`, `can_make?`, `search?`, `offset?`, `limit?` (1-100) | see below |
| `preset` | `set?` | `active`, `ready_made`, `based_on`, `presets` [`name`, `ready_made`] |
| `skin` | `windows?`, `tab_menu?` ("" = as the windows), `hud?` | `windows`, `tab_menu`, `hud`, `window_skins`, `hud_skins` |
| `bundle` | `set?` (an id) | `last` (parts may have been changed since), `message`, `bundles` |
| `theme` | `do?` (`list`, `apply`, `back`, `first`, `again`, `save`, `tune`), `id?`, `parts?` (`"layout+colours+windows+icons"`; without it what is ticked), `name?`, `accent?`, `background?` (`"#RRGGBB"`), `opacity?` (0.3-1), `text?` (0.8-1.3) | `ok`, `message`, `last`, `parts`, `back` and `again` (what they would undo, or null), `themes` [`id`, `name`, `mine`] |
| `scale` | `set?` (0.6-2.5, the windows), `hud?` (0.6-2, the whole HUD) | `scale`, `min`, `max`, `hud`, `hud_min`, `hud_max` |
| `settings` | `name?`, `value?` | without a name `settings`, all of them; with one `name`, `value`, `before`, `exact` |
| `feed` | `limit?` (1-100) | `total` (the last 100 are kept), `lines`, the newest first |

### page

- Without arguments it only reads. `open`: `items`, `magic`, `craft` (only at a bench in use), `favorites`, `settings`, `diagnostics` (the
  settings on that section), `studio`, `wizard`, `closed`. What is in the way is closed first. The Tab menu and sleep / wait open by the
  game's own keys; Elerium has no map, journal or skills window of its own.
- `section` of the settings: `general`, `inventory`, `menus`, `look`, `keys`, `advanced`, `diagnostics`, `simple`. They stand beside the inventory when
  it is open, else in Studio.
- `tab`: a category of the bag (`all`, `weapons`, `armor`... as `category` of an item) or a tab of the side panels (`stats`, `magic`, `effects`,
  `loadouts`, `loot`, `souls`), `not_available` when the layout has none now.
- Studio only: `view` (`presets`, `widget`, `elements`, `world`), `widget` (an id: chosen and shown), `preview` (sample values).
- `window`: `closed`, `inventory`, `studio`, `wizard`.

### pointer

- The mouse and the keys for Elerium's own windows and nothing else: the events go into their ImGui, one a frame. Windows' cursor is neither moved
  nor pressed, the game and its menus see nothing. Only while a window of Elerium's takes the mouse (`window_closed`) and nothing covers it.
- `x`, `y`: shares of the screen, 0 to 1; without them where it stands. `action`: `move`, `click`, `double`, `right`, `middle`, `down`, `up`, `wheel` (`amount`: -1 is one
  notch down), `drag` (from `x`, `y` to `to_x`, `to_y`), `read`. `text` is typed after it (click the field first), then `key` is pressed: ImGui's names, `Enter`,
  `Delete`, `LeftArrow`, `F5`, `A`. `mods`: `ctrl`, `shift`, `alt`, joined with `+`.
- `pointer`: `x`, `y`, `held`, `window`, `child`, `item` and `active` (ImGui's ids; 0 none), `text_field` (the keyboard is a text field's), `popup`. `done` false: still going on.
- It stays where it was put, so that tooltips can be looked at, until the player moves the real mouse, the window closes, or 30 s pass. A button left `down`
  is let go then too. `Escape` and `Tab` do not close the windows from here (that is the game's input): `page` with `open: "closed"`.

### ui

- What Elerium's open windows hold: an element one can click (`item`, not 0) has `window`, `label` (ImGui's own, often empty for rows and cells), `text` (the words
  drawn on it), its middle `x`, `y` and size `w`, `h` as shares of the screen, ready for `pointer`; and when it is so `disabled`, `covered` (another window over it),
  `checked`, `input`. Words on no element have `item` 0 and the place they begin at; `texts: false` leaves them out.
- Only what is seen is listed: scroll for the rest. A cell of the bag has a picture and no name: `move` the pointer there and ask again, its tooltip is listed too.
- `window` and `search` keep the lines that contain them, in any case. `offset` above 0 goes on with the same picture.

### widgets

- A widget: `id`, `name`, `kind`, `enabled`, `visible` (drawn now, and not transparent), `why`, `alpha`, `rule` (when it is to be seen, in the player's language), `rect` [x, y, w, h] in
  pixels of `screen`, `value`, `scale` (what it grew by: `hud_scale`, or as much of it as its part of
  the screen has room for; 1 in Studio, which shows 100 %). The rect is there for a hidden or disabled one too: where it would be.
- `value` of a bar: `label`, `text` (the words on it), `cur`, `max`, `pct`, `sample` (Studio's preview, not the game's values). Of the others: what they
  list (`markers`, `effects`, `lines`, `companions`, `gold`...). Quick slots and the performance panel: null.
- `why`: `disabled`; the whole HUD is not drawn: `hud_off`, `elerium_window`, `wizard_open`, `hidden_by_plugin`, `not_drawn`; its own rule: `menu`, `dialogue`,
  `interface_hidden` (`tm`), `conditions`, `full`, `no_target`, `no_boss`, `shown_by_boss_bar`, `only_in_combat`...; `fading_in`, `opacity_zero`. A widget may be
  `visible` with a `why`: it is fading out, or its lowest opacity is not zero.

### craft

- `do`: `list` (default), `make`, `choose`, `result`. Every answer has `kind` (`recipes`, `temper`, `alchemy`, `enchant`, `none`), `bench`, `busy`, `message` (the
  game's word on the last one, in the player's language; it stays until the next), `covered` (the game asks something first).
- `list`: `total`, `offset`, `next_offset`, `items`. A row has `can_make` (how many times), `why` (null, `materials`, `conditions`, `game_refuses`,
  `does_not_fit`) and `needs` [`form_id`, `name`, `need`, `have`]. Recipes are made by `id`, items to temper and ingredients by `index`. The perks for
  tempering are the game's to check: it may still refuse, see `message`.
- `make`: a recipe (`id`, `count` up to 99), an improvement (`index`), or the potion of the chosen ingredients. Waits up to 4 s; `busy` still true:
  ask `result` later. `made`: how many more of the item the player has now (recipes only).
- `choose`: alchemy, puts the ingredient `index` in or takes it out; `chosen`, `result`, `result_effects` tell what would come of it.
- Enchanting (only with `inventory.replace_enchanting_menu` on): rows have `category` (`item`, `effect`, `soul_gem`, `learn`), `chosen`, `soul`, `power`,
  `power_max`. `choose` takes an `index` in or out (`power` with it: the effect's strength), or a `name` for the result; the answer has `ready`, `result`,
  `result_effects`, `charge`, `cost` (uses = charge / cost), `effects`, `effects_allowed`. `make` without an index enchants; with the index of a `learn` row
  it learns from that item (`teaches`), which is **destroyed**. The game asks first in its own box (`covered`): nothing is done until that is
  answered. With `confirm: true` it is answered yes, for just that item; there is no way back.

### settings

- Names are `section.key` of `EleriumUI.ini`; the key alone will do when only one section has it. Values are strings as in the ini; a number or true / false is
  taken too. `exact` false: the number was out of range and taken at its edge. `bad_value`: not understood, nothing changed.

### feed

- A line: `age` (seconds ago), `source` (`pickup`, `game`, `plugin`, `script`), `text`, `count`, `seconds` (how long it is shown), `shown`, `why` it was not. The
  game's own messages come here only while its notifications are hidden and the feed stands in their place.

More codes: `no_such` (a name that is not there), `no_bench`, `no_materials`, `bad_value`.
