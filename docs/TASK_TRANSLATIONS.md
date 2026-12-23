# Task: bring the 12 UI translations up to date

Elerium UI is an SKSE plugin for Skyrim SE/AE. It draws its interface with Dear ImGui. Its UI strings are
written in the code as `Tr("English", "Russian")` or `TrP("English", "Russian")`. English and Russian are
built in. Every other language comes from a JSON file whose keys are the English text.

## Files

- `data/SKSE/Plugins/EleriumUI/Lang/template.json`: the full list (1156 strings). It holds:
  - `strings`: English key → empty value;
  - `reference_ru`: English key → the Russian text. Use the Russian to tell what an ambiguous English
    string means, for example whether "Cold" is a survival stage or a temperature.

  `tools/export_strings.py` generates this file. Do not edit it by hand.
- The 12 translations, in the same folder:

  | File | Language |
  |---|---|
  | `de.json` | Deutsch |
  | `es.json` | Español |
  | `fr.json` | Français |
  | `it.json` | Italiano |
  | `pl.json` | Polski |
  | `pt_br.json` | Português (BR) |
  | `tr.json` | Türkçe |
  | `uk.json` | Українська |
  | `ja.json` | 日本語 |
  | `ko.json` | 한국어 |
  | `zh_cn.json` | 简体中文 |
  | `zh_tw.json` | 繁體中文 |

  Each file has this shape:
  ```json
  { "language": "<code>", "name": "<native name>", "strings": { "<English>": "<translation>" } }
  ```
- `tools/check_lang.py`: the checker.

## What to do

1. Run `python tools/check_lang.py`. Each file currently has **372 missing strings** and
   **1 stale string** ("Fit the widget to the slots"). The new strings cover:
   - the Tab menu;
   - the sleep / wait panel (dials, AM/PM);
   - gifts;
   - the list of replaced vanilla menus;
   - Studio's lists: widget kinds, anchors, bar shapes, show conditions, data sources, survival needs,
     ActorValues, combat builds;
   - HUD texts.

   To list the missing keys of a file, run it with the environment variable `CHECK_LANG=-v`:
   `CHECK_LANG=-v python tools/check_lang.py de`.
2. In each of the 12 files:
   - add a translation for every missing key;
   - remove the stale keys;
   - keep `strings` sorted as in `template.json`;
   - leave the existing translations alone, unless one is clearly wrong.
3. Run `python tools/check_lang.py` again. It must end with exit code 0: every file at 1156/1156,
   0 missing, 0 stale, 0 problems.

## Rules for each string

- **Placeholders stay as they are, in the same order**: `%d %s %u %zu %llu %.0f %.1f %.2f %%` and `{}` `{:.0f}`.
  Do not translate, add or drop them.
- **ImGui ids**: in `"Text##id"` or `"Text###id"`, translate only the part before `##`. Copy `##id` /
  `###id` byte for byte. A key that is only `##id` stays as it is.
- Copy **leading and trailing spaces**, `\n` line breaks and the separators of key hints (several spaces
  between the parts) as they are in the English.
- Do not translate these:
  - key names: `E`, `R`, `T`, `Q`, `F`, `A / D`, `Tab`, `Esc`, `Enter`, `Shift`, `Ctrl`, `Alt`, `PgUp`,
    `PgDn`, `F7`, `F8`, `Ctrl+A`, `Ctrl+Z`;
  - `AM` / `PM`;
  - ini keys and sections (`[Inventory] replace_sleep_wait_menu`), file paths (`Lang/`, `MenuSkins/`,
    `Data/interface/tweenoptions`), `EDID`, `FormID`, `ActorValue`, `TESGlobal`;
  - names of mods and programs: SkyUI, TrueHUD, SunHelm, Frostfall, iEquip, SKSE, MO2, Survival Mode.

  For the mouse abbreviations `LMB` / `RMB` / `2xLMB`, use the form the file already uses, and the same
  form everywhere in the file.
- **Length**: these are labels, buttons and combo items, often of a fixed width. Keep a translation about
  as long as the English, at most ~30% longer. Prefer short words, and abbreviate when you must.
- **Terminology**: use the words the same file already uses, for example the names of the windows, of
  Studio, of the HUD, of the skin. In skill names, quest names and other words the game itself shows
  (One-Handed, Destruction, Dragon Souls...), use **the official term of Skyrim's localisation** in that
  language.
- Address the player as the rest of the file does (formal or informal).
- `ja`, `ko`, `zh_cn` and `zh_tw`: use full-width punctuation only where the file already does. Leave
  Latin letters and numbers half-width.
- `zh_tw` is Traditional Chinese with Taiwan's terms. It is not a character-by-character conversion of
  `zh_cn`.

## Format

- UTF-8 **without a BOM**, LF line endings, 2-space indents, letters as they are (no `\uXXXX`). Writing
  with `json.dump(obj, f, ensure_ascii=False, indent=2)` from Python gives this.
- `language` and `name` stay as they are. File names stay in lower case.

## Do not

- touch `template.json`, the C++ code, or `tools/export_strings.py`;
- build or deploy anything. Edit only in the repository, `data/SKSE/Plugins/EleriumUI/Lang/`, and not in
  the MO2 mod folder or `overwrite`;
- leave a string empty "for later". An empty value falls back to English, and the checker counts it as
  missing.

## Report at the end

- the output of `python tools/check_lang.py`;
- for each language, any strings whose meaning you were unsure of, with the key and the variant you chose;
- any terms you changed in existing translations, and why.
