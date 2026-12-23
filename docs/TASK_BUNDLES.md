# Задача: готовые наборы «HUD + окна + значки» для Elerium UI

Ты делаешь **только контент** (JSON и PNG) для SKSE-плагина Elerium UI. Код плагина прилагается,
чтобы ты понимал форматы. Загрузку наборов в игре сделает автор плагина позже: **C++, CMake и сборку
не трогай**.

---

## 1. Жёсткие правила

1. **Куда писать — только в репозиторий:** `D:\SKSE_dev\EleriumUI\data\SKSE\Plugins\EleriumUI\`.
   Это единственный источник данных мода; сборка сама копирует его в папку мода.
   - **Не писать** в `X:\LastriumApp\...\overwrite\` и в `X:\LastriumApp\...\mods\Elerium UI\`
     (прошлые файлы, записанные в overwrite, уже пришлось переносить вручную).
   - Не трогать `src/`, `include/`, `CMakeLists.txt`, `build.bat`, `config/`; не запускать сборку.
2. **Ничего не удалять и не переписывать из существующего** в `data/` (пресеты, скины, иконки,
   текстуры). Набор может *ссылаться* на существующий пресет или скин, если он подходит.
   Новые файлы — с новыми именами.


3. Имена файлов и id: латиница, цифры, `_`, без пробелов. Тексты для игрока — на `en` и `ru`.
4. JSON — UTF-8 без BOM, отступ 2 пробела, без комментариев.

---

## 2. Что такое набор

Набор — согласованный по стилю комплект из пяти частей. Каждая часть лежит в своей **обычной**
папке (так она уже сейчас работает по отдельности), а `bundle.json` их связывает.

| Часть | Файл | Обязательна |
|---|---|---|
| Пресет HUD (раскладка + стили виджетов) | `Presets/<Id>.json` | да |
| Скин HUD (цвета/форма полос) | `Skins/<Id>.json` | да |
| Скин окон (инвентарь, магия, крафт, торговля) | `MenuSkins/<Id>.json` | да |
| Пак иконок (47 ключей) | `IconPacks/<Id>/<key>.png` | да |
| Набор меток компаса | `Icons/compass_sets/<Id>/...` | нет |
| Текстуры рамок/фонов | `Textures/<id>_*.png` | нет |
| Манифест | `Bundles/<Id>/bundle.json` | да |
| Превью | `Bundles/<Id>/preview.png` (960×540) | желательно |

### 2.1 `Bundles/<Id>/bundle.json` (формат задаём сейчас, загрузчик будет по нему)

```json
{
  "format": "EleriumBundle",
  "version": 1,
  "id": "NordicForge",
  "name":        { "en": "Nordic Forge", "ru": "Северная кузня" },
  "description": { "en": "Iron, soot and ember: heavy frames, warm orange accents.",
                   "ru": "Железо, копоть и угли: тяжёлые рамки, тёплый оранжевый акцент." },
  "author": "…",
  "license": "original",
  "tags": [ "dark", "warm", "heavy" ],
  "hudPreset": "NordicForge",
  "hudSkin": "NordicForge",
  "menuSkin": "NordicForge",
  "iconPack": "NordicForge",
  "compassSet": "",
  "textures": [ "Textures/nordicforge_frame.png" ],
  "credits": []
}
```

- `hudPreset`, `hudSkin`, `menuSkin`, `iconPack`, `compassSet` — **имена файлов/папок без
  расширения** в соответствующих папках. `compassSet: ""` = рисованные метки плагина.
- Можно сослаться на существующие `Presets/…`, `Skins/…`, если стиль совпадает.
- `textures` — все текстуры, которые используют пресет/скин набора (для проверки целостности).

---

## 3. Требования к частям (сверяй с кодом)

### 3.1 Пресет HUD — `Presets/<Id>.json`
- Формат — как у существующих пресетов в `data/.../Presets/` (смотри свежие, например
  `EleriumDefault.json`, `Netrunner.json`) и `HudPreset`/`HudWidgetConfig` в
  `include/HUD/HudTypes.h`, сериализация — `src/HUD/HudTypes.cpp` (`PresetToJson` / чтение).
- `"activeSkin"` = имя HUD-скина набора. `"author"` — твоё, `"name"` = `<Id>`.
- Включить **все виды виджетов** (`WidgetKind` в `HudTypes.h`): здоровье, магия, запас сил, крик,
  цель, компас, скрытность, активные эффекты, экипировка (`EquipSlotWidget`, режим `SlotSquares`),
  быстрые слоты (`QuickSlotBar`), часы/инфо, опыт, кислород, оружейный заряд, выживание,
  спутники, босс, лента уведомлений. Образец полного набора — `HudLayoutEngine::CompletePreset`
  в `src/HUD/HudLayoutEngine.cpp`.
- Раскладка через якоря (`anchor` + `offsetX/Y`), чтобы работала на 16:9 (1920×1080, 2560×1440,
  3840×2160) и 21:9 (3440×1440). Ничего не должно перекрываться и уходить за край; учитывай
  `safeZoneMarginX/Y`.
- `vanillaHud`: спрятать ванильные элементы, которые дублирует пресет (поля `VanillaHudFlags`).

### 3.2 Скин HUD — `Skins/<Id>.json`
- Ключи как у существующих скинов (`format, version, name, author, description, barShape,
  rounding, skewDeg, borderThickness, segments, showTextShadow, sliceMargin, bgTexturePath,
  frameTexturePath, gradient, gloss, sheen, glow, leadingEdge, ticks, colors`); структура —
  `SkinPack` в `include/HUD/SkinManager.h`, чтение — `src/HUD/SkinManager.cpp`.
- В `colors` задать и `accentStart`/`accentEnd` (акцент компаса, слотов, ленты — иначе он
  вычисляется сам и может выбиться из стиля).
- Цвета здоровье/магия/запас сил должны оставаться узнаваемыми (красный/синий/зелёный
  оттенки стиля), текст читаемым на светлом и тёмном фоне мира.

### 3.3 Скин окон — `MenuSkins/<Id>.json`
- Поля — **ровно** из списка `ELUI_MENU_SKIN_FIELDS` в `include/UI/MenuSkin.h`, сгруппированные по
  группам (`panel`, `text`, `marks`, `cells`, `slots`, `tabs`, `shape`, `sizes`, `parts`), плюс
  `name`, `author`. Образец — `data/.../MenuSkins/Hearth.json`.
- Цвет — массив `[r, g, b, a]` в 0..1. Числа — в пределах min..max из `F(...)` в `MenuSkin.h`
  (значения вне диапазона обрезаются). `parts` — `true/false`.
- Контраст: текст (`title`, `label`) к `panelBg`/`cellTop` — не ниже 4.5:1; `good`/`bad` отличимы
  при дальтонизме (не только красный/зелёный — разная яркость).
- Скин должен сочетаться с HUD-скином набора (тот же акцент и материал рамок).

### 3.4 Пак иконок — `IconPacks/<Id>/<key>.png`
- **Все 47 ключей**: `health magicka stamina sword dagger axe mace greatsword battleaxe bow
  crossbow staff fist shield torch ammo magic_fire magic_frost magic_shock magic_restore
  magic_alteration magic_conjuration magic_illusion magic_ward shout power potion poison food armor
  gold carry clock stealth boss oxygen hunger cold fatigue thirst warmth buff debuff xp loot
  companion summon` (сверь со списком `IconKey` в `src/HUD/IconRenderer.cpp`).
- PNG 128×128, RGBA, прозрачный фон, без полей больше 8 px.
- **Плагин умножает иконку на цвет виджета** (`IconRenderer::DrawIcon`, `AddImage(..., a_tint)`),
  поэтому глиф — **светлый, почти белый/светло-серый**, объём — оттенками серого и альфой. Цветная
  иконка будет перекрашена.
- Силуэты читаются при 20–24 px (иконки эффектов, вкладки категорий).
- `IconPacks/README.txt` дополнить строкой про новый пак (существующие строки не менять).

### 3.5 Метки компаса (по желанию) — `Icons/compass_sets/<Id>/`
- Имена как в `docs/ICON_PACKS_AND_PRESETS.md`: `quest.png quest_misc.png quest_door.png
  waypoint.png enemy.png enemy_boss.png marker_<N>.png` (N — тип метки карты), как в
  существующих наборах `compass_sets/EdgeUI`, `compass_sets/EldenGold`.

### 3.6 Текстуры (по желанию) — `Textures/<id>_*.png`
- Рамки для 9-slice (`sliceMargin` в скине) — углы не искажаются при растяжении; степень двойки
  по ширине, PNG RGBA.

---

## 4. Сколько и каких

**10 наборов**, разных по настроению и читаемости. Ориентиры (имена — твои, оригинальные):

1. Северная кузня — железо, угли, тяжёлые рамки.
2. Двемерская латунь — латунь, шестерни, тонкие риски.
3. Даэдрический багрянец — чёрный и кроваво-красный, острые углы.
4. Северное сияние — холодный бирюзовый, стекло.
5. Пергамент и чернила — светлый, «книжный», тёплый сепия.
6. Минимал моно — плоский, тонкий, без свечения, максимум читаемости.
7. Гильдия теней — фиолетово-чёрный, приглушённый, для скрытности.
8. Коллегия магов — синее с серебром, руны.
9. Имперский легион — красное сукно и бронза.
10. Охотник-следопыт — зелень, кожа, дерево.

Один из десяти — **высококонтрастный** (крупный текст в `MenuSkin.sizes`, яркие рамки) для
доступности.

---

## 5. Как сдавать

1. Все файлы — в `data/SKSE/Plugins/EleriumUI/...` по разделу 2.
2. `docs/BUNDLES.md` — таблица наборов: id, название en/ru, из каких файлов состоит, что
   переиспользовано, превью.
3. Скрипт проверки `tools/check_bundles.py` (Python 3, без сторонних пакетов), который:
   - для каждого `Bundles/*/bundle.json` проверяет, что все ссылки существуют;
   - в паке иконок есть все 47 PNG 128×128 RGBA;
   - в `MenuSkins/<Id>.json` нет неизвестных полей и все числа в диапазонах `MenuSkin.h`
     (список полей — разобрать из `include/UI/MenuSkin.h`, не копировать руками);
   - пресет и скин — валидный JSON с полями, как в разделе 3;
   - выводит отчёт и код ошибки, если что-то не так.
   Прогнать его и приложить вывод.
4. Список созданных файлов в конце ответа.

## 6. Чего не делать

- Не менять код, сборку, ini; не писать за пределы `data/`, `docs/BUNDLES.md`, `tools/`.
- Не трогать существующие файлы данных (кроме дописывания строки в `IconPacks/README.txt`).
- Не придумывать новых полей в JSON пресетов, скинов и скинов окон: только то, что читает код.
  Новое — только в `bundle.json` по формату из 2.1.
