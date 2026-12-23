# Аудит совместимости и ошибок `Elerium UI` в сборке `SKYRIM AEGIS`

**Дата аудита:** 2026-12-19  
**Режим:** только чтение (исходный код, INI, пресеты и файлы сборки не изменялись).  
**Объект:** `D:\SKSE_dev\EleriumUI` → `X:\LastriumApp\SKYRIM AEGIS\MO2\mods\Elerium UI`  
**Целевой рантайм:** Skyrim AE `1.6.1170` (`SKSE 0x02020060`, `SSEDisplayTweaks 0.5.16`, `ENBSeries v0.5.0.3`).

---

## 1. Контекст среды, сводка и расхождение развёрнутой копии с исходниками

### 1.1 Идентификация сборки и развёртываний

| Объект | Путь | Размер | Время | SHA256 |
|---|---|---|---|---|
| **Развёрнутая DLL** | `X:\LastriumApp\SKYRIM AEGIS\MO2\mods\Elerium UI\SKSE\Plugins\EleriumUI.dll` | 4 215 808 B | 2026-12-16 20:00:47 | `24EABA9FF17D8DDD4C0A9BA42994C841423584A8967580953A25DA891ABA86FC` |
| **Сборка из исходников** | `D:\SKSE_dev\EleriumUI\build\Release\EleriumUI.dll` | 4 215 808 B | 2026-12-16 20:00:47 | `24EABA9FF17D8DDD4C0A9BA42994C841423584A8967580953A25DA891ABA86FC` |
| **Последний архив `dist`** | `D:\SKSE_dev\EleriumUI\dist\EleriumUI-0.6.2.zip` (`SKSE/Plugins/EleriumUI.dll`) | 4 214 272 B | 2026-12-12 12:39:46 | *(более старый релиз 0.6.2; в `dist/` только архивы)* |

- Единственное найденное развёртывание `Elerium UI` находится в `X:\LastriumApp\SKYRIM AEGIS\MO2\mods\Elerium UI`.
- Развёрнутая DLL байт-в-байт совпадает с post-0.6.2 dev-сборкой `build\Release\EleriumUI.dll` (2026-12-16).

### 1.2 Расхождение `data/` и `EleriumUI.ini` (Deployed vs Source)
- Из **990** файлов `SKSE\Plugins\EleriumUI\*`: **989 идентичны по SHA256** (включая `Bundles\BrassAutomaton\bundle.json`, `Skins\BrassAutomaton.json`, `MenuSkins\BrassAutomaton.json`, `Textures\brassautomaton_frame.png`, `IconPacks\BrassAutomaton\*`, `InventoryLayouts\Elerium.json`).
- **Единственный отличающийся файл данных:** `Presets\DaedricBlood.json` (Deployed: `118 588 B`, `2026-12-17 21:51:08`; Source: `113 725 B`, `2026-12-02 19:31:52`):
  - `boss_bar` (anchor `7` = BottomCenter): `(0, -115)` → `(0, -6)`.
  - `quick_slots` (anchor `7` = BottomCenter): `(0, -151)` → `(-11.5, -36)`.
  - В `vanillaHud` добавлено поле `"movedExternal": []`.
- **Расхождения `EleriumUI.ini`** (Deployed `7 681 B` `2026-12-19 13:46:00` vs Source `config\EleriumUI.ini` `7 623 B`):

| Ключ | Deployed | Source | Примечание |
|---|---|---|---|
| `weapon_1` / `weapon_2` / `weapon_3` | `1` / `2` / `3` | `0` / `0` / `0` | **Прямая коллизия с ванильными/SkyUI слотами 1–3** |
| `language` / `setup_done` / `hearth_skin_applied` | `ru` / `true` / `true` | `en` / `false` / `false` | Состояние пользователя |
| `active_preset` | `DaedricBlood` | `EleriumDefault` | У пресета `activeSkin = DaedricBlood` |
| `active_bundle` / `icon_pack` / `menu_skin` / `tween_skin` | `BrassAutomaton` (все 4) | `""` / `BorealGlass` / `NordicForge` / `BrassAutomaton` | Смешанный вид: бандл `BrassAutomaton` + HUD-пресет `DaedricBlood` |
| `layout` | `Elerium` | `Elerium Default` | Оба файла существуют в `InventoryLayouts/` |
| `editor_pos_x/y/w/h` | `1313, 139, 580, 780` | `-1, -1, 0, 0` | Позиция окна редактора |
| `replace_container_menu` | `true` | `false` | Включено в развёрнутой копии |
| `replace_vanilla_inventory` / `replace_alchemy_menu` | `false` / `false` | `false` / `false` | `I` открывает SkyUI/NordenUI; `F7` открывает Elerium; все остальные подмены меню = `true` |
| `[Loot] mode` | `elerium` (`E`, `Shift+E`, `Ctrl+E`) | `elerium` | Работает поверх `QuickLoot IE 3.4.0` и `BTPS` |

### 1.3 Скрытый MO2 Custom Overwrite (важная особенность сборки)
В `X:\LastriumApp\SKYRIM AEGIS\MO2\profiles\Default\settings.ini` задано:
```ini
[custom_overwrites]
SKSE=Skyrim Script Extender (SKSE64)
```
Поэтому все runtime-файлы SKSE (включая `EleriumUI`) пишутся в **`MO2\mods\Skyrim Script Extender (SKSE64)`** (самый **низкий** приоритет в `modlist.txt`), а не в `MO2\overwrite` и не в `MO2\mods\Elerium UI`:
- `...\Skyrim Script Extender (SKSE64)\SKSE\Plugins\EleriumUI\survival_needs.json` (`1 190 B`) — автогенерированный шаблон только под **CC Survival Mode** (`ccQDRSSE001-SurvivalMode.esl`: `hunger` + `exhaustion`, **без iNeed/Frostfall**).
- `...\EleriumUI_UI.ini`, `...\ItemIcons\v4\icons.pack`, `capturing.txt`, `Presets\MyCustomHUD.json`, `Skins\MyCustomSkin.json`.
- **Побочная коллизия:** туда же пишется `OxygenMeter2.ini`, который **полностью перекрывается** более приоритетным файлом в `NordenUI`.
- `MO2\overwrite` содержит только 9 файлов (`KryptonBuild.esl` + 8 файлов `VGE\Database\*` от отключённого `Skyrim Virtual Geometry`).

### 1.4 Сводка найденных проблем по критичности

| Категория | CRITICAL | HIGH | MEDIUM | LOW | Всего |
|---|---:|---:|---:|---:|---:|
| **Код `EleriumUI` (потоки, DX11, ввод, логика, API)** | 8 | 19 | 19 | 10 | **56** |
| **Совместимость с модами/виджетами `SKYRIM AEGIS`** *(отдельные конфликты/оверлапы)* | 4 | 9 | 7 | 2 | **22** |
| **Инфраструктура/хоткеи самой сборки `SKYRIM AEGIS`** | 4 | 3 | 3 | 2 | **12** |

*(Примечание: часть ошибок в коде напрямую вызывает несовместимость с модами — в разделах 3 и 4 дана сквозная трассировка без потери деталей.)*

---

## 2. Критическое опровержение предпосылки из аудита 2026-12-06: реальная многопоточность `OverlayRenderer` на AE 1.6.1170

В [AUDIT_REPORT_2026-12-06.md](file:///D:/SKSE_dev/EleriumUI/docs/AUDIT_REPORT_2026-12-06.md) было принято допущение, что `OverlayRenderer` (`BSGraphics::Renderer::End+0x9`) всегда работает в главном потоке. **Логи на Skyrim AE 1.6.1170 это опровергают.**

### 2.1 Подтверждённая карта OS-потоков (по `EleriumUI.log`, `SKSEMenuFramework.log`, `QuickLootIE.log`, `BTPS.log` и краш-логам)

| Поток (TID) | Роль в Skyrim AE 1.6.1170 | Что реально исполняется на нём |
|---|---|---|
| **`7244`** (`WinMain`, главный поток) | Основной поток игры | `SKSEPlugin_Load`, создание D3D11/HWND (`SKSEMenuFramework.log:4-19`), Win32 `WndProcHook`, `SKSE::TaskInterface::AddTask` (`MainTask.cpp:19`), `SerializationInterface` (`OnRevert`/`OnSave`/`OnLoad`), `UI::ProcessMessages` (`82082`, `InventoryMenu::OnShow`/`OnHide`), `ProcessInputQueue`, `BSGraphics::Renderer::End` **в обычном геймплее**. |
| **`18996`** (`InitTESThread`) | Поток загрузки плагинов | `kDataLoaded` (`EleriumUI.log:10`, `QuickLootIE.log:15`, `BTPS.log:2`). Именно здесь `EleriumUI` патчит `Renderer::End+0x9` на лету, пока поток `1608` его выполняет. |
| **`1608`** (`BSThread` загрузки) | Поток отрисовки экранов загрузки | Вызывает `BSGraphics::Renderer::End` (`RELOCATION_ID(75461, 77246)`) на старте, в главном меню, на загрузочных экранах и **на переходном кадре сразу после закрытия `Loading Menu`**. |
| **`44192`** *(предыдущая сессия)* / `BSThread` (`82083`) | Поток `UI::AdvanceMenus` | В `crash-2026-12-18-13-41-31.log:48-55` подтверждён стек `68445 → 35423 → 39039 → 82083` на `BSThread`; поэтому `InventoryMenu::AdvanceMovie` может идти вне `7244`. |
| **`10092`** | Фоновый поток `EleriumUI` | Detached `IconStore::ThreadMain` (`IconStore.cpp:492,524`). |

### 2.2 Прямое доказательство переключения `EndFrameHook` (`1608` ↔ `7244`)
Все вызовы `TextureManager::GetOrLoad()` и `IconAtlas::Put()` выполняются **исключительно внутри `OverlayRenderer::EndFrameHook::thunk`**. В [EleriumUI.log](file:///C:/Users/Alhimik/Documents/My%20Games/Skyrim%20Special%20Edition/SKSE/EleriumUI.log) от `2026-12-19`:
1. `13:46:00.661 [1608]`: `OverlayRenderer::InitImGui()` выполняется на потоке `1608` (потому что хук поставлен в `kDataLoaded`, пока `1608` активно рендерил).
2. `13:49:22.788 [7244]`: завершается загрузка сейва (`OnLoad` на `7244`).
3. `13:49:22.900 [1608]`: **`EndFrameHook` выполняется на `1608` уже с `snap.inGame == true`** (`[Survival]`, `[Threads] the overlay frame (in game) runs on thread 1608`, загрузка `hunger/fatigue/debuff/...`) — `Loading Menu` уже закрыт на `7244`, но `1608` дорисовывает последний кадр загрузки.
4. `13:49:27.508 [7244]` и `13:52:25.696–728 [7244]`: в обычной игре `Renderer::End` возвращается на `7244` (`companion/gold/armor/...`, `IconAtlas page 0`).
5. **Почему раньше это было незаметно:** `LogThreadOnce` (`include/Utils/ThreadLog.h:16-24`) записывает тег один раз в `seen` и не логирует возврат с `1608` обратно на `7244`.

### 2.3 Прямые следствия многопоточности (подтверждённые гонки)
- **Гонка `ImGuiContext` / `ImGuiIO` / `GImGui`** между `WndProcHook` (`7244`) и `RenderFrame` (`1608`) без мьютекса (`OverlayRenderer.cpp:367-466` vs `616-659`).
- **Неатомарные** `origWndProc_` (`OverlayRenderer.cpp:303-306`, `OverlayRenderer.h:67`) и `imguiInitialized_` (`OverlayRenderer.h:70`).
- **Несинхронизированные вызовы движка и Scaleform из `EndFrameHook` (`1608`):** `VanillaHudSuppressor::ApplyOnMainThread` vs `ResetCache` (`7244`), `CombatTracker::UpdateOnMainThread` vs `ResetOnLoad`, `CompassTracker::UpdateOnMainThread` vs `ResetOnLoad`, `GameTelemetry::CollectOnMainThread` (общий `buffers_[1-frontIdx_]`), `InventoryMenu::Watchdog`, `TweenWindow::Tick`, `LootPanel::DoUpdate` (прямой вызов `CrosshairPickData::GetActiveTarget()` и `ref->GetInventory()` вместо очереди!), `Loadouts::Describe` (полный `p->GetInventory()` на рендере!), `SleepWaitWindow`, `CraftWindowInternal::PlayerSkill`.
- **`ID3D11DeviceContext` без `BSGraphics::Renderer::Lock()`** + UAF в `ItemCapture::GetSprite()` / `GetSpriteByKey()` (сырой указатель в `icons_` после снятия `mtx_`).
- **`Utils::Published<T>::Get()` UAF** при смене `1608 ↔ 7244` + нарушение инварианта одного писателя для `contPub_` (`7244` + `1608`).
- **Гонка `bagPos_` и `junk_`** (`InventoryWindow.cpp:59-135`) между рендером и SKSE-сериализацией (`7244`).
- **Неатомарные флаги:** `popupOpen_` (`InventoryWindow.h:265`), `wantsText_` (`InventoryWindow.h:313`), `disabledControlFlags_` (`OverlayRenderer.h:79`).

---

## 3. Полная карта совместимости с модами и виджетами `SKYRIM AEGIS`

### 3.1 Цепочки хуков DX11 / ImGui / WndProc / Input
В одном процессе одновременно работают **14+ независимых ImGui / D3D11 / WndProc-оверлеев**: `ENBSeries v0.5.0.3`, `SSEDisplayTweaks 0.5.16`, `SKSEMenuFramework 3.14.0`, `Modex 2.0.0`, `ImprovedCameraSE 1.1.2`, `po3_PhotoMode 2.0.2`, `MaxsuDetectionMeter 1.0.8`, `KreatE 1.4.1`, `dMenu 1.0.0`, `IED 1.7.4`, `OAR 2.3.6`, `Krypton 1.10.0`, `SkyrimPythonFramework 0.1.3`, `ProjectileWindPhysics 1.0.0`, `SkyFracture (Fluggegecheimen) 1.7.0`, `EleriumUI 0.6.2`.

- **Цепочка `BSGraphics::Renderer::End+0x9` (`0x7FF75DE74779`, 4 плагина):** `Krypton` → `SkyrimPythonFramework` → **`EleriumUI`** → `ProjectileWindPhysics`.
- **Цепочка `BSInputDeviceManager::PollInputDevices+0x7B` (`RELOCATION_ID(67315, 68617)+0x7B`, 4+ плагинов):** `SmartTalk` → `Modex` → **`EleriumUI`** → `OAR` → `IED` → `BSTEventSource<InputEvent*>::SendEvent` (подтверждено стеком `crash-2026-12-12-16-22-56.log:70-125` и `SmartTalk.log:9`; `Krypton` и `SkyrimPythonFramework` также ставят хук на `ProcessInputQueue`).
- **Цепочка `WndProc`:** `EleriumUI` устанавливает `SetWindowLongPtrW(GWLP_WNDPROC)` на первом кадре после `kDataLoaded` (`13:46:00.661`), то есть **поверх** всех остальных оверлеев (`Modex`, `ImprovedCameraSE`, `SKSEMenuFramework`, `ENB`, `KreatE`, `dMenu`, `SSEDisplayTweaks` инициализируются между `13:45:21` и `13:45:48`). При этом в порядке отрисовки `Renderer::End+0x9` работает **до** хуков `IDXGISwapChain::Present` — чужие оверлеи рисуются визуально поверх `EleriumUI`, но `EleriumUI` перехватывает их ввод!
- **Дополнительные проблемы `WndProc` / `Input`:**
  1. При `IsInteractive() == true` `WndProcHook` возвращает `TRUE` (вместо Win32-ожидаемого `0`) и глушит `WM_KEYUP`, `WM_MOUSEHWHEEL`, `WM_LBUTTONUP/R/M`, не вызывая `origWndProc_` → залипание клавиш и `SetCapture` в нижних оверлеях.
  2. `RenderFrame` (`OverlayRenderer.cpp:395-400`) опрашивает `::GetAsyncKeyState(VK_LBUTTON/RBUTTON/MBUTTON)` в обход `WndProc` → **клики в открытых поверх `ENB` / `Modex` / `SMF` / `ICSE` пробивают прямо по инвентарю/студии `EleriumUI`**.
  3. `ImGui_ImplWin32_WndProcHandler` подаёт немасштабированные клиентские `(x, y)` на `WM_MOUSEMOVE`, а `RenderFrame` (`OverlayRenderer.cpp:384-393`) в том же кадре добавляет масштабированные `(x * width/clientW, y * height/clientH)` → двойная инъекция и дрожание/сдвиг хитбоксов.
  4. `HotkeyManager::ProcessInputQueueHook` (`HotkeyManager.cpp:318-336`) переписывает `last->next = cur->next` **in-place** в пуле `BSInputEventQueue`, разрушая связанный список для вышестоящих хуков (`SmartTalk`, `Modex`).
  5. `inMenu` (`HotkeyManager.cpp:266-288`) не видит не-`IMenu` оверлеи (`ENB`, `SMF`, `ICSE`, `KreatE`, `dMenu`, unpaused `Modex`).
  6. `KeyCodes::ComboMatches` (`KeyCodes.cpp:107`) не отвергает лишний `Shift` — бинд без `Shift` может съедать `Shift+...` комбинации (например, `LootPanel` `Shift+E`).

### 3.2 Карта визуальных наложений и дублирования виджетов (`1920×1200`)

#### Все 20 виджетов активного пресета `DaedricBlood.json` (`safeZone = 0, 0`)
*(Формула из `HudTypes.cpp::ComputeWidgetRect`: `min = anchorPt + offset - pivot * (size * scale)`.)*

| # | ID | Тип | Вкл | Якорь | Пиксели `(x1,y1)-(x2,y2)` | Доли `(x1,y1)-(x2,y2)` | Видимость |
|---|---|---|---|---|---|---|---|
| 1 | `player_hp` | HealthBar | Да | BottomLeft | `(42, 1083)-(312, 1102)` | `(0.022, 0.903)-(0.163, 0.918)` | Always |
| 2 | `player_mp` | MagickaBar | Да | BottomLeft | `(42, 1115)-(277, 1132)` | `(0.022, 0.929)-(0.144, 0.943)` | Always |
| 3 | `player_sp` | StaminaBar | Да | BottomLeft | `(42, 1144)-(277, 1161)` | `(0.022, 0.953)-(0.144, 0.968)` | Always |
| 4 | `player_shout` | ShoutCooldown | Да | BottomLeft | `(42, 1060)-(262, 1074)` | `(0.022, 0.883)-(0.136, 0.895)` | WhenDamaged (`4`) |
| 5 | `player_oxygen` | OxygenBar | Да | Center | `(850, 702)-(1070, 714)` | `(0.443, 0.585)-(0.557, 0.595)` | Underwater |
| 6 | `compass_main` | CompassStrip | Да | TopCenter | `(740, 22)-(1180, 64)` | `(0.385, 0.018)-(0.615, 0.053)` | Always |
| 7 | `target_bar` | TargetBar | Да | TopCenter | `(780, 82)-(1140, 102)` | `(0.406, 0.068)-(0.594, 0.085)` | HasTarget |
| 8 | `boss_bar` | BossBar | Да | BottomCenter | `(680, 1170)-(1240, 1194)` | `(0.354, 0.975)-(0.646, 0.995)` | HasBoss |
| 9 | `stealth_eye` | StealthIndicator | Да | Center | `(880, 661)-(1040, 683)` | `(0.458, 0.551)-(0.542, 0.569)` | Sneaking |
| 10 | `active_effects` | ActiveEffectsList | Да | TopRight | `(1664, 24)-(1894, 204)` | `(0.867, 0.020)-(0.986, 0.170)` | HasActiveEffects |
| 11 | `equipped_gear` | EquipmentSummary | Нет | BottomRight | `(1616, 1060)-(1892, 1164)` | `(0.842, 0.883)-(0.985, 0.970)` | WeaponDrawn |
| 12 | `info_clock` | PlayerInfoClock | Да | TopLeft | `(28, 24)-(268, 92)` | `(0.015, 0.020)-(0.140, 0.077)` | Always |
| 13 | `companions` | CompanionBars | Да | MiddleLeft | `(28, 455)-(243, 585)` | `(0.015, 0.379)-(0.127, 0.488)` | HasCompanions |
| 14 | `loot_feed` | NotificationFeed | Да | MiddleRight | `(1634, 575)-(1894, 745)` | `(0.851, 0.479)-(0.986, 0.621)` | Always |
| 15 | `perf_stats` | PerfStats | Нет | TopLeft | `(28, 102)-(288, 158)` | `(0.015, 0.085)-(0.150, 0.132)` | Always |
| 16 | `hands` | EquipSlotWidget | Да | BottomRight | `(1689, 1118)-(1888, 1164)` | `(0.880, 0.932)-(0.983, 0.970)` | Always |
| 17 | `quick_slots` | QuickSlotBar | Да | BottomCenter | `(696, 1118)-(1201, 1164)` | `(0.363, 0.932)-(0.626, 0.970)` | Always |
| 18 | `survival_62` | SurvivalBar | Да | TopLeft | `(26, 102)-(246, 114)` | `(0.014, 0.085)-(0.128, 0.095)` | Always (`CC_Hunger`!) |
| 19 | `weapon_charge_63` | WeaponChargeBar | Да | BottomRight | `(1711, 1101)-(1894, 1112)` | `(0.891, 0.918)-(0.986, 0.927)` | WeaponDrawn |
| 20 | `xp_progress_64` | XpProgressBar | Да | BottomLeft | `(28, 1170)-(318, 1178)` | `(0.015, 0.975)-(0.166, 0.982)` | Always |

- Дополнительно включены `worldHud.enemyBars.enabled = true`, `floatingDamage.enabled = true`, `hitMarker.enabled = true`; `LootPanel` рисуется на `x = 0.56·W = 1075`.
- В `DaedricBlood.json` **`vanillaHud` скрывает только `hideHealth`, `hideMagicka`, `hideStamina`**, остальные 15 флагов (`hideCompass`, `hideShout`, `hideStealth`, `hideEnemyHealth`, `hideChargeMeters`, `hideActivatePrompt`, `hideNotifications`, `hideArrowCount` и др.) = **`false`**, а `hiddenExternal = []`.

#### Роль `NordenUI` (ранг 28 в `modlist.txt`)
`NordenUI` поставляет **550 файлов**, перезаписывает **41 SWF** (включая `hudmenu.swf`, `sleepwaitmenu.swf`, `LootMenuIE.swf`, `BTPS_menu.swf`, `TrueHUD_Widgets.swf`, `oxygenMeter2.swf`, `STBActiveEffects.swf`, 7 SWF от `STB Widgets`, `Compass.swf`, `QuestItemList.swf`, `constructibleobjectmenu.swf`, `StaffCraftingMenu.swf`, `tweenmenu.swf`, `quest_journal.swf`/`questjournal.swf`, `loadingmenu.swf`, `followerstats_inject.swf`, **`console.swf` поверх `More Informative Console`!**) и побеждающие конфиги (`skyhud.txt`, `TrueHUD.ini`, `SkyUI_SE.ini`, `CompassNavigationOverhaul.ini`, `OxygenMeter2.ini`, `STB_Widgets.ini`, `STB_ActiveEffects.ini`, `MapMarkerFramework.ini`, `Follower Stats\settings.ini`). Выше него по SWF стоит только `Dragonborn Voice Over` (`dialoguemenu.swf`) и `Norden RaceMenu DIP Patch` (`racesex_menu.swf`).

#### 8 зон доказанных перекрытий и дублирования (`1920×1200`)

| Зона экрана | Виджеты `EleriumUI` | Конфликтующие виджеты модов | Тип конфликта |
|---|---|---|---|
| **Bottom-Left** `x:28..350, y:1050..1180` | `player_hp` (`y:1083..1102`), `player_mp` (`y:1115..1132`), `player_sp` (`y:1144..1161`), `xp_progress_64` (`y:1170..1178`), `player_shout` (`y:1060..1074`) | **TrueHUD PlayerWidget** (`bEnablePlayerWidget=1`, все 4 режима = `4` Always): HP `(94,1092)`, MP `(94,1114)`, SP `(94,1135)`, Special `(54,1114)`; **SkyHUD AltCharge** `(90,1000)` | **100% наложение** полос друг на друга |
| **Bottom-Center** `x:680..1240, y:1050..1200` | `quick_slots` `(696,1118)-(1201,1164)`, `boss_bar` `(680,1170)-(1240,1194)` | **SkyHUD + CNO Compass** (`fCompassPosY=663` @720p → `y≈1105` @1200p, `hideCompass=false`); **OxygenMeter2** `(960,1060)` | Прямое наложение компаса на слоты и босс-бар; дублирование компаса и кислорода |
| **Top-Center** `x:740..1180, y:20..150` | `compass_main` `(740,22)-(1180,64)`, `target_bar` `(780,82)-(1140,102)` | **STB `shoutWidget.swf`** `(637,25)` @720p → `(955,42)` @1200p; **TrueHUD BossBar** `(960,120, w=336)` | **Критический оверлап** виджета крика прямо внутри компаса; дубль босс-бара и крика |
| **Top-Left** `x:26..300, y:24..220` | `info_clock` `(28,24)-(268,92)`, `survival_62` `(26,102)-(246,114)` | **STB Active Effects** `(34,28)` @720p → `(51,47)` @1200p + Help `(284,27)` | Прямое наложение поверх часов и выживания; дубль `active_effects`; неверный источник `CC_Hunger` вместо `iNeed`/`Frostfall` |
| **Middle-Left** `x:0..260, y:455..650` | `companions` `(28,455)-(243,585)` | **STB Widgets** Resist/Gold/Weight/Level/GameTime (`Y=311..386` @720p → `518..644` @1200p, всегда видимы) | Перекрытие зоны напарников и дублирование часов/уровня/золота/веса |
| **Top/Middle-Right** `x:1480..1920, y:24..950` | `active_effects` `(1664,24)-(1894,204)`, `loot_feed` `(1634,575)-(1894,745)` | **SkyHUD Messages** `(1485,25)`; **Frostfall** Exposure `(1211,113)` & Wetness `(1486,151.6)`; **CNO QuestList** `(1488,336)-(~1900,552)` (`bHideInCombat=0`); **TrueHUD RecentLoot** `(1.004, 0.780)` (`y=936` вверх); **iNeed** иконки | Множественное перекрытие и дубль ленты лута/эффектов |
| **Bottom-Right** `x:1545..1894, y:1000..1164` | `weapon_charge_63` `(1711,1101)-(1894,1112)`, `hands` `(1689,1118)-(1888,1164)` | **STB `equipWidget_STB.swf`** `(1695,1000)`; **SkyHUD ArrowInfo** `(1545,1055)` (`hideArrowCount=false`) | Наложение и дубль экипировки рук |
| **Center / 3D-мир** | `worldHud.enemyBars`, `floatingDamage`, `stealth_eye` `(880,661)-(1040,683)`, `LootPanel` (`x=1075`) | **TrueHUD `ActorInfoBars`** (`bEnableActorInfoBars=1`); **MaxsuDetectionMeter** кольцо `(960,552, r=305)` (`x:655..1265, y:247..857`); **SkyHUD StealthText** (`bHideStealthText=0`); **BTPS 3D prompt** (`bAdjustQuickLootWidgets=0`) | Двойные 3D-полоски врагов; тройной стелс; двойной промпт контейнера |

### 3.3 Сводная таблица совместимости по каждому моду `SKYRIM AEGIS`

| Мод (версия) | Статус | Подтверждённый конфликт / причина (`file:line`) |
|---|---|---|
| **SkyHUD** + **NordenUI** | **СЛОМАНО** | Пользовательские клипы на `HUDMovieBaseInstance` (`HealthPenaltyMeterAlt`, `MagickaAlt`, `StaminaAlt`, `TimeDisplay`, `CompassFrame`, `CompassThreeSixtyX`, `DotCrosshair`) отсутствуют в `kClips[]` (`VanillaHudSuppressor.cpp:44-61`), не в `WidgetContainer` и не отдельные `IMenu` → не скрываются и не видны в Studio. |
| **Infinity UI 2.0.3** + **CNO 2.2.0** | **СЛОМАНО (2 бага)** | (1) `QuestItemList.swf` сидит прямо на `HUDMovieBaseInstance.QuestItemList` → не скрывается и не двигается; (2) `slot.resolved = true` (`VanillaHudSuppressor.cpp:388-396`) выставляется один раз на `GFxMovieView*` — если резолв прошёл до подмены `Compass` через Infinity UI `kPostPatchInstance`, кэш ссылается на оторванный клип и `hideCompass` молча не работает (двойной компас). |
| **TrueHUD 1.1.9** + **`TrueHudBridge`** | **ОПАСНО / ЧАСТИЧНО** | `"TrueHUD"` монолитен: скрытие через `SetVisible(false)` убивает спец-полоску Valhalla и 3D-линии отладки BTPS/Precision; сдвиг `_root` в Studio ломает 3D-проекции всех баров. **`TrueHudBridge`** (`truehud_bridge_trial = false`): (1) `OverlayRenderer.cpp:595` вызывает `UpdateOnMainThread()` без проверки `snap.inGame` → коллбэки Valhalla вызываются в Main Menu / загрузке (`TrueHudBridge.cpp:163-199`); (2) кросс-DLL копии `std::function` каждый кадр (`L58, 170-173`); (3) не перехвачены `ReleaseTargetControl` (слот `19`) и `ReleaseSpecialResourceBarControl` (слот `20`); (4) алфавитная гонка `kPostLoad` (`main.cpp:89-93`); (5) теряет `a_special`, вражеские stun-бары и встроенных боссов TrueHUD; (6) `widgetMade_` не сбрасывается при смене пресета; (7) в `TrueHudBridge.h:18` указан неверный ключ `[HUD] truehud_bridge` вместо `[General] truehud_bridge_trial`. |
| **STB Widgets 1.0.0** (8 меню) + **STB Active Effects 1.0.0** | **ХРУПКО / КОЛЛИЗИИ** | Видны в `Scan()` только если `uiMovie != nullptr` в момент сканирования (`VanillaHudSuppressor.cpp:169`); переутверждение раз в 10 кадров вызывает мерцание, если меню возвращает `SetVisible(true)` каждый кадр. Прямые коллизии клавиш **`F11`**, **`Delete`**, **`End`**. Upstream-ошибки в логе `STB_ActiveEffects.log`: 9× `Invalid hex value: id` (`newIcons1.json`: литералы `name.esm~id`) и 10× `Invalid info format: None` (`effectsData.json:163-167`). |
| **OxygenMeter2 1.0.7.1** | **НЕ ВИДЕН НА СУШЕ / ДУБЛЬ** | Меню открывается только под водой → на суше `Scan()` его пропускает, флага `hideOxygen` нет → под водой рисуются оба индикатора кислорода. Runtime `OxygenMeter2.ini` в custom overwrite перекрыт `NordenUI`. |
| **MaxsuDetectionMeter 1.0.8.0** | **НЕВИДИМ ДЛЯ СУПРЕССОРА** | Чистый DX11 ImGui-оверлей без `IMenu`/`WidgetContainer` — дублирует `stealth_eye` (кольцо `r=305` в центре). |
| **BTPS 1.0.0** + **QuickLoot IE 3.4.0** | **HIGH (множеств. конфликт)** | (1) `kDisableLootMenu` (`LootPanel.cpp:109-148`) лишь не даёт открыть `LootMenu`; `InputManager` QuickLoot IE (`E/R/Q/Wheel`, группа `140`), `ActivationPrompt`, `LockpickActivation` и обсерверы остаются активны и заново привязываются при загрузке MCM (`QuickLootIE.log:121-137, 222-240`); (2) `FlushQuickLootMsg()` (`LootPanel.cpp:145-146`) игнорирует `bool` результата; (3) BTPS не знает об ImGui-оверлее `LootPanel` → двойной промпт и рассинхрон цели (`BTPS SelectionHook` vs `CrosshairPickData::GetActiveTarget()`); (4) `LootPanel::ConsumeInput` (`LootPanel.cpp:278-281`) безусловно съедает колёсико мыши, ломая цикл объектов BTPS; (5) `TryGrab()` (`L378`) сразу ставит `visible_ = false`, и на следующем тике (`L271-274`) сброс `press_` **утекает release `E` в `BTPS ActivateHook`**; (6) `SelectionWidgetMenu`, `DebugOverlayMenu`, `LootMenu` отсутствуют в `IsKnownMenu()` (утекают в `studio_other_huds`); (7) снятие `hideActivatePrompt` (`VanillaHudSuppressor.cpp:399-400`) насильно ставит `_visible=true; _alpha=100`, ломая скрытие подсказки BTPS. |
| **True Directional Movement 2.2.6** | **CRITICAL** | `CompassTracker.cpp:226` и `GameTelemetry.cpp:328` считают курс компаса по **`player->GetAngleZ()`** вместо yaw **`RE::PlayerCamera`** → при 360° беге к камере компас Elerium крутится и разворачивается на **180°**. `PlayerPreview` перезаписывает `angle.z` и `headTrackTarget` без проверки target lock. |
| **SmoothCam 0.17** | **HIGH** | `EleriumUI` (handle 24) ставит хук `ThirdPersonState::Update` в `kDataLoaded`, `SmoothCam` (handle 90) ставит deferred detours → SmoothCam может перезаписывать `cameraRoot` после `PlayerPreview`. Elerium не берёт контроль через SmoothCamAPI; `RevertNode()` (`PlayerPreview.cpp:880-881`) проверяет точное float-равенство `==`, поэтому при сдвиге на `1e-6` от SmoothCam/ICSE **не восстанавливает камеру**. |
| **Improved Camera SE 1.1.2** | **HIGH** | `Begin()` напрямую зовёт `cam->SetState(tp.get())` (в обход переходов 1P→3P), а `End()` — `ForceFirstPerson()`. **Глобальный `PlayerUpdateHook::ReapplyAttachment` (`PlayerPreview.cpp:230-279`)** работает на каждом переключении 1P↔3P даже при закрытом инвентаре и форсирует `SetAppCulled(false)` на 1P/3P щитах, конфликтуя с `bEnableThirdPersonShield=0` и `bEnableOverride=1` (FOV). |
| **IED 1.7.4** + **Simple Dual Sheath 1.5.7** | **HIGH** | В `EleriumUI.ini` включён `refresh_model_on_equip = true` → `player->Update3DModel()` вызывается **на паузе** (`PlayerPreview.cpp:562`), заставляя IED/SDS/HDT-SMP/CBPC пересоздавать узлы экипировки. Глобальный `PlayerUpdateHook` сбивает состояние скрытия щита/ножен SDS/IED при смене вида. |
| **Valhalla Combat** | **HIGH** | `CombatTracker.cpp:64-81` логирует **до-хуковый** `-a_damage`, игнорируя обнуление/снижение урона при тайминг-блоке и парировании Valhalla → фантомные цифры и хитмаркеры. `Loadouts::DoCycle` (`Loadouts.cpp:307`) не блокирует смену оружия во время атаки, блока, стаггера или добивания (`IsInKillMove`). |
| **OStim Standalone 7.4.3** | **HIGH** | Меню `OStimAlignMenu`, `OstimSceneMenu`, `OStimSearchMenu` работают в реальном времени без паузы, скрывая `HUD Menu`. Так как `GameTelemetry` не проверяет `IsShowingMenus()`/`HUD Menu`, **HUD Elerium остаётся поверх сцен OStim**. Меню отсутствуют в `CanOpenNow()`, а `HotkeyManager` пропускает `1/2/3`/экипировку во время сцен — цикл аутфита способен **записать голое тело (маска раздевания `3d8bc39d`) в сохранённый профиль** (`Loadouts.cpp:317`). |
| **Modern Wait Menu 1.0.0** + **Extended UI** | **HIGH / MED** | `replace_sleep_wait_menu = true` скрывает `uiMovie` и полностью отключает интерфейс/погоду MWM, хотя его хуки продолжают работать; в `SleepWaitWindow.cpp:176-179` при Esc `SetVanillaVisible(true)` идёт до `Delegate("Cancel")` (вспышка MWM на 1–2 кадра); `AutoInputSwitch` дёргает `GamepadInUse()` с чередованием меню; `SleepWaitWindow.cpp` хардкодит `1..24` ч, игнорируя `HoursSlider.maximum` из `Extended UI` (`exui_sleepwaitmenu.psc:24-26`). |
| **Custom Skills Menu (3.1.0)** | **HIGH (100% недоступно)** | Патчит `interface/tweenmenu.swf` (перекрыт `NordenUI`), JSON в `Data/interface/tweenoptions/` отсутствует (там только `po3_photomode.json`). При `replace_tween_menu = true` открыть меню из `Tab` невозможно (только через `F11`). В `CustomSkills.log` ошибки отсутствия папок навыков. |
| **Quest Journal Overhaul 1.2.0** | **MEDIUM** | `"QuestMenu"` отсутствует в `InventoryMenu::CanOpenNow()` (`InventoryMenu.cpp:365-378`) → `F7` открывает инвентарь поверх журнала. Гонка закрытия в `TweenWindow::Tick()` (`L483-487`). |
| **Crafting Categories 1.1.1** | **HIGH** | `replace_crafting_menu = true` полностью скрывает `ConstructibleObjectMenu.swf` и JSON-категории, подменяя их жёсткими `KindOf`/`MaterialOf` (`CraftModel.cpp:245-279`). В `CraftModel::PressCraft()` (`L393-402`) проверка `sm->currentIndex != idx` способна отменить крафт, если SWF переиндексировал строки. В логе предупреждение об отсутствии RU-перевода. |
| **Staff Enchanting Plus** | **LOW (безопасен на станке)** | Использует отдельное меню `UI::StaffCraftingMenu`, поэтому `EleriumUI` не перехватывает сам станок — но `"StaffCraftingMenu"` отсутствует в `CanOpenNow()`, и `F7` открывает инвентарь поверх него. |
| **I4** + **B.O.O.B.I.E.S** + **THICC** + **Aura's Inventory Tweaks** + **SkyUI** *(смешанный режим)* | **MEDIUM-HIGH** | `InventoryInjector.log` загружает **1 735** правил иконок (`AIT`: 1273, `BOOBIES`: 335, `I4IconAddon`: 85), но все они только для Scaleform — полностью теряются в Container/Barter/Magic/Favorites/Follower/Gift/Pickpocket от Elerium, но остаются в `InventoryMenu` (`I`, т. к. `replace_vanilla_inventory = false`). В `I` видны и доступны предметы, зарезервированные `Loadouts`/`QuickSlots` (только визуально скрытые в Elerium) → рассинхрон и сброс слотов (`QuickSlots.cpp:181-189`). Переключение `I ↔ F7/P` дёргает `Inventory3DManager`. Нажатие `Magic` (`P`) зачем-то запускает `PlayerPreview::Begin()` (`InventoryMenu.cpp:614`). |
| **Follower Stats** | **MEDIUM** | `FollowerStats_Script.psc:39-93` слушает `OnMenuClose` на `ContainerMenu`/`BarterMenu`. Механизм **Swap-After-Hide** закрывает ванильное меню до открытия `EleriumInventoryMenu` → виджет `FollowerStats` возвращается **прямо поверх окон обмена с компаньоном и торговли**. |
| **UIExtensions**, **Smart Talk 1.0.4**, **PhotoMode 2.0.2**, **Modex 2.0.0**, **SKSEMenuFramework 3.14.0** | **MEDIUM** | Отсутствуют в `CanOpenNow()` и `IsKnownMenu()` (`UIListMenu`, `UIWheelMenu`, `UITextEntryMenu`, `ModexGUIMenu`, `PhotoMode`); `PhotoMode`/`SMF`/unpaused `Modex`/`UIWheelMenu` не скрывают Elerium HUD; `HotkeyManager.cpp:259-266` не считает `DialogueMenu` за `inMenu` → `1/2/3` в диалогах Smart Talk переключают экипировку и съедают клавишу. |
| **iNeed v1.95 AE ESL RU**, **Frostfall**, **Campfire**, **Hunterborn**, **CC Survival Mode** | **HIGH** | `survival_needs.json` создаётся только под **CC Survival Mode** (2 нужды: `hunger` и `exhaustion` с пустыми `stages`, без `cold`). **`iNeed` архитектурно не поддерживается** (переменные в Papyrus-скриптах `_SNQuest`, а не в `TESGlobal`). В `DataBindingProvider.cpp:292-298` есть пресеты `Frostfall_Exposure/Wetness`, но из-за бага `maxVal=1000` полоска Exposure урезается до 0–12%; `Frostfall_Wetness` без стадий. Из-за коллизии ключей `skyui:meter.swf` в `VanillaHudSuppressor` мульти-виджеты Frostfall/Campfire/iNeed **сливаются в одну запись и складываются в одну точку экрана**. |
| **CoMAP 2.2.1** / **MapMarkerFramework** | **MEDIUM** | Краша нет, но `Icons/compass_sets/*` содержат только 6 файлов (нет `marker_<N>.png`) — все кастомные маркеры CoMAP отображаются общим ромбом. Плюс баг `showUndiscoveredLocations`, лимит 512 маркеров и нераскрытые `<Alias=...>` теги. |
| **Equip Enchantment Fix 1.3.6** | **MEDIUM** | `QuickSlots.cpp:225` передаёт `ExtraDataList* = nullptr` в `EquipObject`/`UnequipObject` (риск выбора не той зачарованной копии); `Loadouts::DoCycle` шлёт пакетные `Unequip`+`Equip` с `applyNow=true` в одном тике. |
| **Auto Input Switch 1.2.3** | **MEDIUM** | `bGamepadEnable=1` + `AutoInputSwitch` заставляют `GamepadInUse()` колебаться (ломается `TweenWindow`/`SleepWaitWindow`). В открытом инвентаре Elerium геймпад полностью заглушён (`HotkeyManager.cpp:313-315`, без `NavEnableGamepad`) — можно только закрыть окно. |
| **SSE Display Tweaks 0.5.16** + **ENBSeries v0.5.0.3** + **Widescreen Scale Removed** | **HIGH** | **Разгадка размеров окна:** активен `MO2\profiles\Default\SkyrimPrefs.ini` (`bFull Screen=1, bBorderless=0, 1920×1200`), а `Documents\...\SkyrimPrefs.ini` (`bBorderless=1`) не используется. До перехода в exclusive fullscreen Windows создаёт рамку `1936×1239` (её Elerium/Krypton берут из `renderWindows[0]`) и клиентскую зону `1920×1181` со сдвигом `(8, 31)` (её видит `ImprovedCameraSE`). **Двойной VSync/лимитер:** `enblocal.ini` (`ForceVSync=true, FPSLimit=60.0`) vs `SSEDisplayTweaks.ini` (`EnableVSync=true, FramerateLimit=240, UIFramerateLimitVSyncOff=true`). При `LockCursor=true` и `NoMouseCursorChange` появляется двойной курсор. |
| **Кастомные SKSE-моды** (`Krypton`, `SkyrimPythonFramework`, `ProjectileWindPhysics`, `SkyFracture`, `SoulCollector`, `DragonbornPresence`) | **MED / INFO** | `Krypton`, `SkyrimPythonFramework` и `ProjectileWindPhysics` разделяют хук `Renderer::End+0x9` с `EleriumUI`; `Krypton` и `SPF` также хукают `ProcessInputQueue`/`WndProc`. `DragonbornPresence.dll` **не загружен** (`skse64.log`: `no version data 0`, как и `WadeInWater.dll`, `zxlice's ultimate potion animation.dll`, `msdia140.dll`). |

### 3.4 Полная матрица коллизий хоткеев

| Клавиша / комбо | Привязка `EleriumUI` | Конфликтующие моды (источник) | Критичность |
|---|---|---|---|
| **`F11`** | `vanilla_menus = F11` | **`STB Widgets`**: `HideWidgets = 87` (`F11`, `NordenUI\SKSE\Plugins\STB_Widgets.ini`) | **CRITICAL** — одновременно переключает меню Elerium и прячет все виджеты STB |
| **`Shift+F11` / `Ctrl+F11`** | *(модификаторы `F11`)* | **`ENB`**: `Shift+F11` (Wireframe); **`SkyFracture`**: `Ctrl+F11` | Medium (зависит от строгости `ComboMatches`) |
| **`F7` / `Shift+F7` / `Ctrl+F7`** | `toggle_inventory = F7` | **`ENB`**: `Shift+F7` (DoF); **`SPF/clone_lab`**: `Shift+F7`, `Ctrl+F7` | **HIGH** — риск перехвата без учёта лишних модификаторов + двойное срабатывание `Shift+F7` |
| **`1`, `2`, `3`** | `weapon_1=1, weapon_2=2, weapon_3=3` | **Skyrim / SkyUI** быстрые слоты `1..3`; **Elerium Favorites** назначение QuickSlot `1..3`; **Smart Talk / OStim / Tween / SleepWait** | **HIGH** — ломает ванильные хоткеи `1..3` и вызывает двойное действие в Favorites |
| **`E` / `Shift+E` / `Ctrl+E`** | `[Loot]` `take=E`, `take_all=Shift+E`, `open=Ctrl+E` | **Vanilla Activate (`E`)**; **`QuickLoot IE`** (`E/R/Q/Wheel`); **`BTPS`** (`ActivateHook`, `LShift+Wheel`); **`Dynamic Activation Key`** (`LShift+E`) | **HIGH** — прямое наложение `Shift+E` с DAK и гонки `E` с QuickLoot IE / BTPS |
| **`F8` / `Shift+F8`** | `toggle_editor = F8`, HUD `Shift+F8` | Конфликтов нет | Чисто |
| **`F1`** *(внутри сборки)* | — | **`SKSEMenuFramework`** (`F1`) + **`PhotoMode`** (`59` = `F1`) + **`SkyUI`** (`FavoriteGroup1 = 59`) | **CRITICAL** — 3-сторонняя коллизия |
| **`Delete` (`211`)** *(внутри сборки)* | — | **`Modex`** (`211`) + **`STB Widgets`** (`OpenMenu=211`); **`SkyFracture`** (`Shift+Delete`) | **CRITICAL** — одновременно открывает Modex и редактор STB |
| **`Home` / `Shift+Home`** *(внутри сборки)* | — | **`dMenu`** (`199` = `Home`) + **`ImprovedCameraSE`** (`Shift+Home`) + **`ENB`** (`Shift+Home` FPS Limit) | **CRITICAL** — 3-сторонняя коллизия |
| **`End` (`207` / `0x23`)** *(внутри сборки)* | — | **`STB Active Effects`** (`OpenMenu=207`) + **`KreatE`** (`GUIToggleKeys=0x23`) | **CRITICAL** — одновременно открывает KreatE и STB Active Effects |
| **`F2`** *(внутри сборки)* | — | **`Krypton`** (`toggle=F2`) + **`SkyUI`** (`FavoriteGroup2=60`) | **HIGH** |
| **`I` / `Tab` / `P` / `Q` / `T`** | `I` остаётся SkyUI; `Tab`/`P`/`Q`/`T` перехвачены | `Tab` обходит `Custom Skills Menu` и кнопку `PhotoMode`; `T` обходит `Modern Wait Menu`; `Q` маппится `QuickLoot IE` | Функциональное перекрытие |

*(Прочие активные без коллизий с Elerium: `Shift+F5` SPF, `Shift+F9` SPF `come_here`, `Shift+F10` ProjectileWindPhysics, `Shift+F12` ENB, `Alt+F12` SPF `npc_commands`, `Shift+Enter` ENB Editor, `Backspace` IED, `Shift+O` OAR, `O` OBody, `K`/`B` SoulCollector, `F` OCPA, `RAlt` SmoothCam, `MMB` TDM Lock.)*

---

## 4. Реестр всех найденных ошибок в коде `EleriumUI`

### CRITICAL (8)

1. **Многопоточный свич `EndFrameHook` (`1608` ↔ `7244`) + гонка `ImGuiContext`/`GImGui` и неатомарный `origWndProc_`**
   - *Файлы:* `src/UI/OverlayRenderer.cpp:303-306, 367-466, 616-659`; `include/UI/OverlayRenderer.h:67, 70`.
   - *Причина:* `WndProcHook` всегда идёт на `7244`, а `RenderFrame` на загрузках — на `1608`. `ScopedContext` меняет статический `GImGui` без мьютекса; `origWndProc_` записывается после `SetWindowLongPtrW` и неатомарен; `imguiInitialized_` неатомарен.
   - *Фикс:* Гейтить `EndFrameHook` по `GetCurrentThreadId() == MainThreadId()`, сделать `imguiInitialized_` и `origWndProc_` атомарными, ставить `WndProcHook` на потоке окна (`7244`) и защитить/очередизовать обращения к `ImGuiContext`.

2. **Несинхронизированные вызовы движка и Scaleform из `EndFrameHook` (`1608`)**
   - *Файлы:* `src/UI/OverlayRenderer.cpp:349, 544-545, 556-608`; `src/Game/VanillaHudSuppressor.cpp:133-152, 340-420`; `src/Game/CombatTracker.cpp:131-132, 395-507`; `src/Game/CompassTracker.cpp:85-92, 240-316`; `src/Game/GameTelemetry.cpp:139, 265-539`; `src/UI/InventoryMenu.cpp:414-472` (`458-514`); `src/UI/TweenWindow.cpp:451-491`; `src/UI/LootPanel.cpp:199-243`; `src/Game/Loadouts.cpp:259-277`; `src/UI/SleepWaitWindow.cpp:184-260`; `src/UI/CraftWindowInternal.h:10-15`.
   - *Причина:* Во время загрузочного кадра (`1608`) параллельно с `OnPreLoadGame`/`OnLoad`/`ResetSession` (`7244`) мутируются `GFxValue`, `menuStack`, `buffers_[1-frontIdx_]`, `losCache_`, `cachedStatic_`, вызываются `CrosshairPickData`, `ref->GetInventory()`, `Loadouts::Describe` (`GetInventory()` прямо на рендере!), `PlaySound`, `Calendar`, `StopInteractingQuick`, `SendModEvent`. В `LootPanel.h:56` есть мёртвый `updateQueued_`.
   - *Фикс:* Выполнять все обновления движка/Scaleform/телеметрии строго на `MainThreadId` (или через `Core::QueueMainTask` + `Published`), заблокировать пары `Reset*`/`Update*`, убрать `GetInventory()` из `Loadouts::Describe()`.

3. **`ID3D11DeviceContext` без `Renderer::Lock()` + UAF в `ItemCapture::GetSprite()` / `GetSpriteByKey()` + `TryEndScene()` с `1608`**
   - *Файлы:* `src/HUD/ItemCapture.cpp:496-507, 654-721, 737-764, 887-907, 973-986, 1019-1054`; `src/HUD/IconAtlas.cpp:103`; `src/UI/InventoryWindowMenu.cpp:387`.
   - *Причина:* `GetSprite*()` возвращает сырой указатель внутрь `icons_` после снятия `mtx_`, а `OnRevert()`/`ResetCache()` (`7244`) удаляют элементы. Immediate context трогается без `BSGraphics::Renderer::GetSingleton()->Lock()`. `TryEndScene()` может звать `Inventory3DManager::End3D()` с потока `1608`.
   - *Фикс:* Возвращать `std::optional<ItemSprite>` по значению (48 Б), запретить GPU/`End3D` работу с не-главного потока, при любой межпоточной работе брать `Renderer::Lock()`.

4. **Нарушение собственного инварианта `Utils::SafeStage` (`/EHsc` → вечный deadlock мьютексов и спинлока движка)**
   - *Файлы:* `include/Utils/SafeStage.h:9-13` прямо запрещает держать локи внутри `SafeStage`, но это нарушено в **5 местах**:
     - `src/Game/CombatTracker.cpp:208-241` (`pendingMutex_` внутри `SafeStage` при вызове `ClassifyDamage`).
     - `src/Game/CompassTracker.cpp:113-125, 210-237, 373` (спинлок движка **`player->GetQuestTargetsLock()`** и `mutex_`!).
     - `src/Game/ProfileAutoSwitcher.cpp:175-194` (`mutex_` вокруг `FormUtils::GetDisplayName`).
     - `src/Game/GameTelemetry.cpp:286` (вызывает `SurvivalNeeds`, `DataBindingProvider`, `ConditionEvaluator`, берущие свои мьютексы при разыменовании форм).
     - `src/UI/InventoryMenu.cpp:588, 782` (оборачивает `IconPrewarm`, берущий `ItemCapture::mtx_`).
   - *Фикс:* Никогда не захватывать мьютексы/спинлоки внутри `__try`-тела `SafeStage`; либо переносить лок наружу, либо оборачивать в `SafeStage` только голое чтение указателя.

5. **Несинхронизированные `bagPos_` и `junk_` между рендером и SKSE-сериализацией**
   - *Файлы:* `src/UI/InventoryWindow.cpp:59-153`, `src/UI/InventoryWindowTrade.cpp:47-51`.
   - *Причина:* `SaveOrder()` / `LoadOrder()` (`7244`) и рендер/драг-дроп/`ToggleJunk()` обращаются к `std::unordered_map`/`unordered_set` без мьютекса.
   - *Фикс:* Защитить `bagPos_` и `junk_` мьютексом (в `SaveOrder`/`LoadOrder` копировать под локом).

6. **Detached `std::thread` в `InventoryModel::SpendTomeLater`**
   - *Файл:* `src/Game/InventoryModel.cpp:167-186`.
   - *Причина:* Поток спит 300 мс и ставит `RemoveItem(a_id)` через `QueueMainTask` без токена сессии — при быстрой загрузке другого сейва удалит том там, при выходе — UAF/обращение к `TaskInterface` при завершении.
   - *Фикс:* Заменить на таймер в главном цикле (`AdvanceMovie`) с проверкой счётчика сессии из `ResetSession()`.

7. **Компас считает курс по `player->GetAngleZ()` вместо yaw камеры (ломает TDM 360°)**
   - *Файлы:* `src/Game/CompassTracker.cpp:226`, `src/Game/GameTelemetry.cpp:328`.
   - *Фикс:* Читать yaw из `RE::PlayerCamera::GetSingleton()->cameraRoot->world.rotate` (как в `CNO/source/HUDMarkerManager.cpp:92`), откатываясь к `GetAngleZ()` только при `nullptr`.

8. **HUD Elerium игнорирует `ui->IsShowingMenus()` и открытость `HUD Menu`**
   - *Файл:* `src/Game/GameTelemetry.cpp:273-278`.
   - *Причина:* `hideForMenu` проверяет только `GameIsPaused()` и 20 имён меню; игнорирует `tm`, `OStim`-сцены, `PhotoMode` и скрытие `HUD Menu`.
   - *Фикс:* Выставлять `hideForMenu = true` при `!ui->IsShowingMenus() || !ui->IsMenuOpen(RE::HUDMenu::MENU_NAME)` (кроме режима предпросмотра Studio) и учитывать `UsesCursor()` на не-HUD меню.

---

### HIGH (19)

9. **`Utils::Published<T>::Get()` UAF при смене потока + двойной писатель `contPub_`** (`include/Utils/Published.h:18-48`). Возвращать `std::shared_ptr<const T>` по значению.
10. **Неверный размер `1936×1239` на 1-м кадре + мёртвый `ResetRendererCaches()` + ABA-баг `cachedRtvPtr_` + нет `ResizeBuffers`/`WM_SIZE`** (`OverlayRenderer.cpp:163-168, 311-333, 492-509`, `FastImGuiDX11.cpp:352-359`). Опрашивать реальный RTV/`swapChain->GetDesc()` **до** `ImGui::NewFrame()`, не использовать `renderWindows[0].windowWidth/Height`, хукнуть `ResizeBuffers`.
11. **Двойная инъекция мыши + `GetAsyncKeyState` click-through + `WndProcHook` глушит `WM_KEYUP`/`WM_*BUTTONUP`/`WM_MOUSEHWHEEL` и ломает `SetCapture`** (`OverlayRenderer.cpp:380-400, 616-659`). Убрать `GetAsyncKeyState` для кнопок мыши, масштабировать координаты в одном месте, пропускать `*UP`/`WM_CAPTURECHANGED`/`WM_KILLFOCUS` и возвращать `0` вместо `TRUE`.
12. **`OverlayRenderer.cpp:514-516` затирает `boundDSV` в `nullptr` при fallback RTV** (и сохраняет только MRT слот `0` вместо `8`). Ветка `if (boundRTV)` мёртвая.
13. **Установка хуков `Renderer::End+0x9` / `CombatTracker` / `PlayerPreview` в `kDataLoaded` (`InitTESThread`)** поверх активно работающего `1608` (`main.cpp:111-122`, `OverlayRenderer.cpp:64-69`). Перенести в `kPostPostLoad` на `7244`.
14. **Разрушительная in-place мутация `BSInputEventQueue` (`last->next = cur->next`)** в `HotkeyManager.cpp:318-336`. При подавлении всех событий (открытый редактор) передавать `empty` без переписывания связей; иначе восстанавливать `next` после `orig`.
15. **Коллизия ключей SkyUI-виджетов (`skyui:<basename>`)** (`VanillaHudSuppressor.cpp:89-104, 163-167, 255-315`; `EditorWindow.cpp:1121-1160`). Добавить имя слота контейнера (`"skyui:" + BaseName(u) + "#" + name`), чтобы виджеты Frostfall/Campfire/iNeed не сливались и не стакались в одну точку.
16. **Одноразовый кэш `slot.resolved = true`** (`VanillaHudSuppressor.cpp:388-396`, ломает `hideCompass` под Infinity UI/CNO) + принудительный `_visible=true; _alpha=100` при снятии скрытия + утечка `externalWasVisible_` в `ResetCache()` (`L133-151`).
17. **`TrueHudBridge`: вызов коллбэков в Main Menu/загрузке + кросс-DLL копии `std::function` + нет хуков слотов `19`/`20` + гонка `kPostLoad`** (`TrueHudBridge.cpp:56-62, 163-199`; `OverlayRenderer.cpp:595`; `main.cpp:89-93`).
18. **`CombatTracker` логирует до-хуковый `-a_damage`** (`CombatTracker.cpp:64-81`) → фантомный урон/хитмаркеры на парированиях Valhalla Combat. Замерять `hpBefore`/`hpAfter` вокруг `orig`.
19. **`CompassTracker` `showUndiscoveredLocations` сломан** (`CompassTracker.cpp:178-190`): читает только `currentMapMarkers` и отсеивает `!Flag::kVisible`, пропуская ближайшие неоткрытые локации. Нужно сканировать загруженные экстерьерные ячейки.
20. **`ActiveEffectsList` пропускает проверку `EffectSetting::Flag::kHideInUI`** (`GameTelemetry.cpp:409-435`) — скрытые клок/скрипт эффекты вытесняют реальные баффы за кап 16 штук.
21. **`SurvivalBar` залипающий `maxVal = 1000` ломает масштаб Frostfall/Warmth** (`DataBindingProvider.cpp:253`, `EditorPanels.cpp:114-127`, `HudLayoutEngine.cpp:159`, `DaedricBlood.json:3805`). Смена пресета не сбрасывает `maxVal` на `100.0f` → `Frostfall_Exposure` (`0..120`) делится на `1000`.
22. **`InventoryMenu::CanOpenNow()` не проверяет `GameIsPaused()`/`IsModalMenuOpen()`/`IsApplicationMenuOpen()` и мод-меню** (`InventoryMenu.cpp:358-383`: нет `QuestMenu`, `CustomMenu`, `StaffCraftingMenu`, `UIListMenu`/`UIWheelMenu`/`UITextEntryMenu`, `OStim*`, `PhotoMode`, `Modex`, `dmenu`, `SKSEMenuFramework`).
23. **Эксплойт золота в Barter Deal Mode при пропавшем предмете** (`InventoryModelContainer.cpp:475-486`: `continue` пропускает `sellShort += l.price`) + **сломанный «Мусор в сделку» при 0 золота у торговца** (`InventoryWindowTrade.cpp:54-60` → `BarterBlock` `L420` отклоняет предмет по золоту торговца даже в режиме бартера).
24. **`InventoryMenu::PostDisplay()` не проверяет `!temperOpen_ && !alchemyOpen_ && !craftHiddenOpen_`** (`InventoryMenu.cpp:778-782` vs `536-539`) → `ItemCapture`/`IconPrewarm` лезут в `Inventory3DManager`, принадлежащий скрытому верстаку/алхимии.
25. **`InstanceSig()` хэширует runtime `FormID` зачарований и ядов** (`InventoryModel.cpp:277-284`, `Loadouts.cpp:477-487`, `InventoryWindow.cpp:47-55`) — после смены load order зарезервированные предметы навсегда теряются/не экипируются. Хэшировать `(pluginName, localFormID)`.
26. **`PlayerPreview`: `RevertNode()` точное float-равенство `==` (`L880-881`), инверсия `!Eligible` в `Tick()` (`L526-531`), глобальный `PlayerUpdateHook` (`L230-279`), `Update3DModel()` на паузе (`L562`), ранняя фиксация `ChooseView()` (`L798`)**.
27. **Неатомарные `popupOpen_`, `wantsText_`, `disabledControlFlags_` + `ComboMatches` не отсекает лишний `Shift` + `1/2/3` срабатывают в Favorites (двойное действие), диалогах Smart Talk, OStim, Tween и SleepWait** (`InventoryWindow.h:265,313`, `OverlayRenderer.h:79`, `KeyCodes.cpp:107`, `HotkeyManager.cpp:191-206, 259-266`, `InventoryWindowQuick.cpp:432-439`).

---

### MEDIUM (19)

28. `FastImGuiDX11.cpp:254-305, 571-575, 656-662`: не сохраняются/не восстанавливаются `ID3D11ClassInstance*`, не проверяются HRESULT создания стейтов и буферов.
29. `OverlayRenderer.cpp:197-299`: при провале `InitImGui()` после `ImGui_ImplWin32_Init` утекает `ImGuiContext` каждый кадр (повторный вызов 60+ раз/с).
30. `ItemCapture.cpp:160-167`: `ClearRect()` молча возвращается без `ID3D11DeviceContext1` (возможно под прокси ENB) — чёрный и белый проходы сливаются без ошибки в логе.
31. `TextureManager.cpp:133`: `CoInitializeEx(nullptr, COINIT_MULTITHREADED)` на игровых потоках (`RPC_E_CHANGED_MODE` на STA).
32. `OverlayRenderer.cpp:155-161`: `ResetGameControlsOnLoad()` забывает сбросить `setupOpen_`.
33. `OverlayRenderer.cpp:170-182`: `SaveUiIniAsync()` запускает неупорядоченные detached-потоки вместо `FormUtils::WriteTextFileAtomicAsync`.
34. `FormUtils.cpp:336-355`: статический кэш `ItemDescription()` хранит runtime `0xFFxxxxxx` FormID между загрузками сейвов.
35. `OverlayRenderer.cpp:563-571`: ранний выход при `!hudEnabled && lootMode != 2` не вызывает `ApplyQuickLootMode()` — `QuickLoot IE` остаётся выключенным после переключения `lootMode = 0`.
36. `LootPanel.cpp:145-146, 271-274, 378`: игнорируется `bool` из `QuickLootMsgQuery()`, а `TryGrab()` приводит к утечке отпускания `E` в `BTPS ActivateHook`.
37. `InventoryModel.cpp:1066-1068` & `InventoryModelContainer.cpp:481, 646, 675, 706`: неверный `ExtraDataList*` при выбросе единичной надетой `sig != 0` копии и передача одной `freeExtra` с `count > 1` при нескольких спец-копиях.
38. `InventoryModelContainer.cpp:587-592`: `TakeFromContainer` не вычитает перенесённое количество из `a_count` и проигрывает звук подбора на каждую запись.
39. `Loadouts.cpp:329-340, 382`: для `e.sig == 0` пересчитывает и особые копии (`owned = l.count`); двуручные мастер-заклинания жёстко отправляются в `HandSlot(e.hand == 2)` вместо `spell->GetEquipSlot()`.
40. `CraftWindow.cpp:113, 149` vs `TemperModel.cpp:142, 146`: `TemperWindow` игнорирует `r.enabled` и `r.conditionsOk`, позволяя кликать «Улучшить» на максимуме/без перка.
41. `AlchemyModel.cpp:94-95, 173-174, 208-211` & `CraftWindowAlchemy.cpp:54-56`: ложное сообщение «Made a potion» при снятии выбора (`|| s.chosen == 0`), несинхронизированный `lastRefresh_`, неполный фильтр эффектов на вкладке рецептов (без `s.known`).
42. `QuickSlots.cpp:85-99, 178-190, 207-227`: при перекладке/продаже зелья (`count -> 0`) привязка слота стирается; не хранится `sig` и передаётся `ExtraDataList* = nullptr`.
43. `InventoryWindowTrade.cpp:458-466`: в режиме бартера разрешена пустая сделка «золото за воздух / золото на золото» без предметов.
44. `HudTypes.h:387`, `HudTypes.cpp:756, 937`, `EditorWindow.cpp:857`, `DataBindingProvider.cpp:312-345`: мёртвый чекбокс `weaponLeftHand` у `WeaponChargeBar`.
45. `HudCanvasRenderer.cpp:1087-1110, 1147-1148`: мёртвая полоска `0%` `SurvivalBar` при `!val.valid` на встроенных пресетах (отличается от `ExternalPluginWidget`).
46. `IconRenderer.cpp:354` (нет `NormKey()` для неподбитых ESL local FormID `0x845`); `CompassTracker.cpp:47-68, 179` (кап 512 маркеров + сырые `<Alias=...>`); `CombatTracker.cpp:146, 199, 324, 365, 379-396` (`ClassifyDamage` без `a_attackerId`, `showHealing` не работает для игрока и без 3D/босс-баров); `DataBindingProvider.cpp:115-170` (нет стадий `Frostfall_Wetness`); `Config.h:106, 113` (агрессивные дефолты `replaceSleepWaitMenu=true`, `lootMode=2`).

---

### LOW (10)

47. `Bundles.cpp:110-154`: `BundleManager::Apply()` не обновляет `tween_skin` (при смене бандла Tab/SleepWait остаются на `BrassAutomaton`).
48. `InventoryModelContainer.cpp:902-907`: `PickpocketPlant` передаёт `a_blameActor = nullptr` в `CastSpellImmediate`.
49. `HotkeyManager.cpp:32`: `FallbackInputSink` проверяет `IsEditorOpen()` вместо `IsInteractive()`.
50. `InventoryMenu.cpp:414-419` + `TweenWindow.cpp:469-472`: флиппинг `GamepadInUse()` под `AutoInputSwitch`.
51. `Presets/DaedricBlood.json:9-28`: не скрывает ванильные Compass/Shout/Stealth/EnemyHealth, хотя рисует свои аналоги.
52. `PlayerPreview.cpp:334-336`: хардкод vfunc `0x03`/`0xAD` без `!REL::Module::IsVR()` (сейчас безопасно лишь потому, что VR выключен в `CMakeLists.txt`).
53. `main.cpp:95, 101`: двойной вызов `ConfigManager::Load()` (в `kPostLoad` и `kPostPostLoad`).
54. `ProfileAutoSwitcher.cpp:199-216`: таймер проверяет `isPaused` вместо `hideForMenu`.
55. `TrueHudBridge.h:18` (неверный комментарий INI-ключа) + `TrueHudBridge.cpp:181-191` (`widgetMade_` не сбрасывается при смене пресета; `bosses_` не чистит мёртвые хендлы).
56. `SurvivalNeeds.cpp:25` (`CC exhaustion` с `"stages": []`, нет `cold`) + `ItemCapture.cpp:1132-1142` (`Gold001` `0x0000000F` заносится в `failed_` после таймаута в контейнерах/преварме).

---

### 4.1 Прочие находки в логах сборки (вне `EleriumUI`)
- **`crash-2026-12-19-10-05-39.log` & `10-07-30.log`:** `DynamicSitAndLean.dll` (`IdleDirector.cpp:71`), не связано с `EleriumUI`.
- **`crash-2026-12-18-13-41-31.log`:** Scaleform `SkyrimSE.exe+0FCF5EF` на `BSThread 82083` (без `EleriumUI` в стеке).
- **`crash-2026-12-12-16-22-56.log`:** `STB_Widgets.dll` (`WidgetWeight.cpp:127`) внутри цепочки ввода.
- **`crash-2026-12-11` / `2026-12-12-07-54`:** исторические краши `EleriumUI 0.6.1` в `ItemCapture::TryEndScene()` → `Inventory3DManager::End3D()` (в `0.6.2` закрыто `OwnsScene()`, но межпоточный вызов с `1608` остаётся).
- Предупреждения модов: `BTPS` (`can't open BetterThirdPersonSelection.ini`, нет `MoreHUD`), `CraftingCategories` (нет RU-перевода), `StaffEnchanting` (нет папки / `MergeMapper`), `MCMHelper` (нет `keybinds.json` / `MergeMapper`), `CustomSkills` (нет папок навыков).

---

## 5. Унифицированный план исправлений

### Пакет U1 — Потоки, жизненный цикл и `SafeStage` (приоритет 1, стабильность)
1. В `EndFrameHook::thunk` гейтить всю логику движка/Scaleform/телеметрии/`ItemCapture`/`LootPanel`/`Watchdog`/`TweenWindow` по `tid == MainThreadId()` (на загрузочном потоке `1608` пропускать кадр).
2. Перенести установку хуков `OverlayRenderer`, `CombatTracker`, `PlayerPreview` в `kPostPostLoad` на `MainThreadId`; `WndProcHook` ставить атомарно с `std::atomic<WNDPROC>` и `std::atomic<bool> imguiInitialized_`.
3. Синхронизировать `ImGuiContext` между `WndProcHook` и `RenderFrame` (очередь сообщений или мьютекс).
4. `ItemCapture::GetSprite*()` → возвращать `std::optional<ItemSprite>` по значению; `Published<T>::Get()` → `std::shared_ptr<const T>`; защитить `bagPos_`/`junk_` мьютексом; сделать атомарными `popupOpen_`/`wantsText_`/`disabledControlFlags_`.
5. Убрать **все** захваты мьютексов/спинлоков из `Utils::SafeStage` (`CombatTracker`, `CompassTracker`, `ProfileAutoSwitcher`, `GameTelemetry`, `IconPrewarm`).
6. Убрать detached `std::thread` в `SpendTomeLater` (таймер + токен сессии) и `SaveUiIniAsync` (использовать `FormUtils::WriteTextFileAtomicAsync`), добавить очистку `0xFF` из `FormUtils::ItemDescription()`.

### Пакет U2 — DX11, `ResizeBuffers`, `WndProc` и `Input`
1. Читать реальный размер RTV / `swapChain->GetDesc()` **до** `ImGui::NewFrame()`; не использовать `renderWindows[0].windowWidth/Height`; подключить `ResizeBuffers`/`WM_SIZE` и реальный вызов `ResetRendererCaches()` (убрать ABA-сравнение по сырому указателю).
2. Исправить затирание `boundDSV` и сохранять все `8` RTV-слотов; добавить `ID3D11ClassInstance` и проверку HRESULT в `FastImGuiDX11`; чистить `ImGuiContext` при провале `InitImGui()`.
3. Убрать `GetAsyncKeyState` для кнопок мыши, масштабировать `WM_MOUSEMOVE` в одном месте, пропускать `WM_KEYUP`/`WM_*BUTTONUP`/`WM_CAPTURECHANGED`/`WM_KILLFOCUS` и возвращать `0` вместо `TRUE`.
4. Не переписывать `BSInputEventQueue` in-place в `HotkeyManager` (передавать `empty` при полном подавлении, восстанавливать `next` после `orig`).
5. Строгий `ComboMatches` (отклонять лишний `Shift/Ctrl/Alt`), блокировка `1/2/3`/loadouts в `DialogueMenu`, `OStim*`, `TweenMenu`, `Sleep/Wait`, `Favorites`, и проверка внешних ImGui-оверлеев.

### Пакет U3 — Совместимость HUD, виджетов и выживания
1. `GameTelemetry`: проверять `ui->IsShowingMenus()` и `ui->IsMenuOpen(HUDMenu)` (скрытие поверх `OStim`, `PhotoMode`, `tm`), добавить `kHideInUI` в `ActiveEffectsList`.
2. `VanillaHudSuppressor`:
   - Добавить data-driven список клипов `SkyHUD`/`NordenUI` (`HealthPenaltyMeterAlt`, `CompassFrame`, `CompassThreeSixtyX`, `TimeDisplay`, `QuestItemList` от CNO).
   - Пере-резолв при `count == 0` и после `Infinity UI kPostPatchInstance` (фикс `hideCompass`).
   - Уникальные ключи `skyui:<basename>#<slot>` (фикс стакания Frostfall/Campfire/iNeed).
   - Сохранять исходные `_visible`/`_alpha` вместо насильного `true/100`; чистить `externalWasVisible_` в `ResetCache()`.
   - Расширить `IsKnownMenu()` (`LootMenu`, `ModexGUIMenu`, `SelectionWidgetMenu`, `DebugOverlayMenu`, `CustomSkillsMenu`, `UIExtensions`, `OStim*`, `Marketplace Menu`, `StaffCraftingMenu`) и запретить смещение `_root` у 3D-меню (`TrueHUD`, `SelectionWidgetMenu`).
3. `CompassTracker`: yaw камеры вместо `player->GetAngleZ()`, скан загруженных экстерьерных ячеек для неоткрытых маркеров, снять лимит 512, раскрытие `<Alias=...>`, задел под `MapMarkerFramework`/CoMAP иконки.
4. `CombatTracker`: считать `hpBefore - hpAfter` вокруг `orig` (фикс Valhalla Combat), учитывать `a_attackerId`, вынести `showHealing` игрока из `needScan`.
5. `SurvivalNeeds`: сброс `maxVal = 100.0f` при смене `SurvivalPreset`, скрытие `SurvivalBar` при `!val.valid`, стадии `Frostfall_Wetness`, общий `NormKey()` для `IconRenderer`, явный статус «iNeed требует Papyrus-мост» в Studio.
6. `TrueHudBridge`: проверка `snap.inGame && !snap.isPaused`, перехват слотов `19` и `20`, сброс `widgetMade_` при смене пресета, фикс комментария и добавление переключателя в `SettingsCenter`.

### Пакет U4 — Меню, `Loot/BTPS`, `PlayerPreview`, `Loadouts` и бизнес-логика
1. Расширить `InventoryMenu::CanOpenNow()` (`GameIsPaused`, `IsModalMenuOpen`, `IsApplicationMenuOpen`, `QuestMenu`, `CustomMenu`, `StaffCraftingMenu`, `PhotoMode`, `UIExtensions`, `OStim*`, `Modex`).
2. `LootPanel`: перенести `DoUpdate` в `MainThreadId`, проверять `bool` в `FlushQuickLootMsg()`, досылать подавление release `E` после `TryGrab()`, вынести вызов `ApplyQuickLootMode()` до раннего выхода `OverlayRenderer`, добавить опциональную совместимость с `BTPS` (не съедать колесо/таргет).
3. `TweenWindow` / `SleepWaitWindow`: авто-обнаружение `Custom Skills Menu` (опция отправки `MetaSkillMenu_Open`), чтение `HoursSlider.maximum` из `Extended UI`, порядок `Delegate("Cancel")` до `SetVanillaVisible(true)`.
4. `PlayerPreview`: запрос контроля SmoothCamAPI, безусловное восстановление в `RevertNode()`, убрать инверсию `!Eligible` в `Tick()`, ограничить `PlayerUpdateHook` только временем после `PlayerPreview`, отложить `ChooseView()` до стабилизации `target_`, не запускать `PlayerPreview` на `MagicMenu` (опция), пересмотреть `refresh_model_on_equip` при IED/SDS.
5. Исправления моделей: `InstanceSig()` по `(pluginName, localFormID)`, `InventoryMenu::PostDisplay()` guard для станков, `sellShort` и `checkGold` в Barter Deal Mode, запрет пустой сделки золото-на-золото, `TakeFromContainer` декремент `a_count`, `ExtraDataList*` в `RemoveItem` и `QuickSlots`, сохранение пустых привязок `QuickSlots`, `Loadouts` учёт `sig == 0`, `2H`-заклинаний и блокировка в атаке/киллмуве/OStim, `TemperWindow` `r.enabled`, `AlchemyModel` false success + атомарный `lastRefresh_`, `Bundles::Apply()` `tween_skin`, `PickpocketPlant` blame actor, `WeaponChargeBar` `weaponLeftHand`.

### Пакет U5 — Рекомендации по настройке самой сборки `SKYRIM AEGIS` (без правки C++)
1. **Развести хоткеи в сборке:**
   - `EleriumUI.ini`: переназначить `weapon_1/2/3 = 0` (или на свободные клавиши), перенести `vanilla_menus` с `F11` (конфликт с `STB Widgets`), `toggle_inventory` оставить на `F7` (разведя `SPF/clone_lab`).
   - Внутри сборки: развести `F1` (`SKSEMenuFramework` / `PhotoMode` / `SkyUI Group 1`), `Delete` (`Modex` / `STB Widgets`), `Home` / `Shift+Home` (`dMenu` / `ImprovedCameraSE` / `ENB FPS Limit`), `End` (`KreatE` / `STB Active Effects`), `F2` (`Krypton` / `SkyUI Group 2`).
2. **Устранить дублирующие виджеты:**
   - Если основной HUD — **`EleriumUI`**: отключить `TrueHUD` PlayerWidget/ActorInfoBars/BossBars/RecentLoot (оставить только Special Bar для Valhalla или включить `truehud_bridge_trial` после фикса U3), отключить `STB Widgets` (кроме нужных) и `STB Active Effects`, отключить `OxygenMeter2`, `MaxsuDetectionMeter`, либо явно скрыть лишнее в `DaedricBlood.json` (`hideCompass=true`, `hideShout=true`, `hideStealth=true`, `hideEnemyHealth=true`, `hideChargeMeters=true`, `hideArrowCount=true`).
   - Определиться с парой лута и сна: при `mode = elerium` отключить `QuickLoot IE` (или поставить `mode = off`), при `replace_sleep_wait_menu = true` отключить `Modern Wait Menu`, при `replace_crafting_menu = true` учитывать потерю `Crafting Categories`, при `replace_tween_menu = true` помнить о `Custom Skills Menu`.
   - Привести `replace_vanilla_inventory` к единому режиму (`true` — чистый Elerium без потерь резервов, либо `false` + отключить `replace_magic/container/barter` если нужны 1 735 иконок `I4`/`AIT`/`BOOBIES`).
3. **Инфраструктура MO2 и дисплея:**
   - Вынести runtime-конфиги (`OxygenMeter2.ini` и т. п.) из низкоприоритетного `Skyrim Script Extender (SKSE64)` или удалить перекрытые дубли.
   - Убрать двойной VSync/FPS-лимитер (оставить один: либо `SSEDisplayTweaks`, либо `enblocal.ini`).
   - Поднять `More Informative Console` выше `NordenUI` (если нужен расширенный `console.swf` без потери функционала MIC).
   - Проверить/удалить несовместимый `DragonbornPresence.dll` (`no version data 0`).
