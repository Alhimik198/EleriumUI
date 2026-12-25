# Bridge to The Elder Python Scrolls (SPF)

Scripts of The Elder Python Scrolls can see and use Elerium's windows. Elerium replaces the
game's inventory, container and trade menus, so their Scaleform lists are gone before a script can read them.

- On `kDataLoaded` Elerium asks for SPF's interface (`SPF_MSG_REQUEST_API`, sent to everyone) and registers its commands under
  the id `EleriumUI`. The log says *[SPF] The Elder Python Scrolls found*. Without SPF nobody answers and nothing else happens.
- Code: `src/API/SpfBridge.cpp`. `include/API/SpfPluginApi.h` is SPF's own C header, copied unchanged.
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
