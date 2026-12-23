# Отчёт полного аудита кода Elerium UI

- **Дата аудита:** 2026-11-25
- **Проверяемая версия:** `v0.5.0` (`D:\SKSE_dev\EleriumUI`)
- **Охват:** 77 файлов (ядро, хуки, DX11-рендер, HUD-движок, инвентарь, лут, 3D-захват иконок, 3D-превью персонажа, публичный SDK и Studio).
- **Режим:** только чтение (исходный код не изменялся).

---

## Общая оценка

В целом архитектура зрелая (изолированный `ImGuiContext`, кольцевой буфер DX11, `PublishedPreset` CoW, `SafeStage`), однако при быстром росте до v0.5.0 (инвентарь, лут, 3D-захват и превью персонажа) накопилось **12 критических дефектов** (CTD, UAF, порча сохранений, неработающий урон, сломанный кэш иконок) и ряд системных проблем.

---

## 1. Критические недоработки (CTD, UAF, порча сохранений, сломанные фичи)

### 1.1. Инвентарь и игровой движок

1. **CTD внутри `RE::InventoryEntryData::IsEnchanted()` и отсутствие `SafeStage` во всей подсистеме инвентаря/лута**
   - Ссылки: [InventoryModel.cpp](../src/Game/InventoryModel.cpp#L290), [InventoryModel.cpp](../src/Game/InventoryModel.cpp#L129-L145), [InventoryModel.cpp](../src/Game/InventoryModel.cpp#L546), [LootPanel.cpp](../src/UI/LootPanel.cpp#L98-L115)
   - В `CommonLibSSE-NG` реализация `InventoryEntryData::IsEnchanted()` перебирает `*extraLists` **без проверки `if (xList)`**, тогда как в Skyrim в списке часто встречаются `nullptr`-узлы (в строке 301 вы сами их проверяете). На не зачарованном предмете с `nullptr` в `extraLists` — мгновенный CTD.
   - Кроме того, ни один из 4 файлов (`InventoryModel`, `InventoryMenu`, `InventoryWindow`, `LootPanel`) не использует `Utils::SafeStage`, а в `InventoryModel.cpp` (#L129-L145 и #L546) разыменовываются синглтоны `ActorEquipManager` и `UIMessageQueue` без проверки на `nullptr`.
   - **Исправление:** заменить `a_entry->IsEnchanted()` на null-safe проверку `TESEnchantableForm::formEnchanting` + обход `*extraLists` с `if (!xl) continue;`, обернуть `Refresh()`, `RefreshContainer()`, `BuildItem()`, `LootPanel::Update()` и мутации в `Utils::SafeStage`, добавить null-check на синглтоны.

2. **Порча сохранений (`.ess`) и сломанное состояние камеры/управления при загрузке в `PlayerPreview`**
   - Ссылки: [InventoryMenu.cpp](../src/UI/InventoryMenu.cpp#L129-L130), [PlayerPreview.cpp](../src/Game/PlayerPreview.cpp#L337-L491), [SessionManager.cpp](../src/Core/SessionManager.cpp#L90-L129)
   - `InventoryMenu` выставляет флаг `Flags::kAllowSaving`, пока `PlayerPreview::PrepareActor()` отключает `kPOVSwitch | kWheelZoom | kLooking` в `ControlMap` и поворачивает `player->data.angle`. Сохранение при открытом инвентаре **навсегда записывает заблокированное управление камерой и чужой угол поворота в файл сохранения**.
   - `SessionManager::OnPreLoadGame()` и `OnNewGame()` не вызывают сброс `PlayerPreview`: `hidden_` удерживает `NiPointer<NiAVObject>` сквозь выгрузку ячеек, а отложенный `OnHide()` при загрузке перезаписывает `worldFOV`, углы и `ForceFirstPerson()` уже на новом сейве.
   - `OnNewGame()` ([SessionManager.cpp](../src/Core/SessionManager.cpp#L118-L129)) не закрывает Studio и не сбрасывает `Main::freezeTime`.
   - `Eligible()` не исключает смерть, bleedout, ragdoll, мебель/сон, плавание, диалог, `RaceSexMenu`, а `Tick()` не перепроверяет допустимость (ломает камеру под Skyrim Souls).
   - **Исправление:** убрать `Flags::kAllowSaving` (или восстанавливать управление/углы вокруг сохранения), добавить синхронный `PlayerPreview::OnRevert()` в `OnPreLoadGame()` и `OnNewGame()`, вызывать `CloseEditor()`/`SetGamePaused(false)` в `OnNewGame()`, расширить `Eligible()` и проверять её в `Tick()`.

3. **Софт-лок при применении ядов и конфликт `Inventory3DManager` при чтении книг**
   - Ссылки: [InventoryModel.cpp](../src/Game/InventoryModel.cpp#L543-L562), [HotkeyManager.cpp](../src/UI/HotkeyManager.cpp#L201-L241)
   - Яды вызывают `EquipObject(player, poison)`, который открывает ванильный `MessageBoxMenu` («Отравить оружие? Да/Нет») **под** окном Elerium, пока `HotkeyManager` подавляет 100% игрового ввода — игрок намертво застревает.
   - Для книг `AddMessage("EleriumInventoryMenu", kHide)` асинхронно, но `EquipObject(book)` вызывается синхронно на следующей строке — `BookMenu` и `ItemCapture` одновременно ломают `Inventory3DManager`. Тома заклинаний при этом вообще не должны закрывать инвентарь.
   - **Исправление:** обрабатывать подтверждение яда внутри ImGui (и вызывать `PoisonObject()` / `RemoveItem()`) либо закрывать меню до показа ванильного диалога; тома заклинаний изучать на месте через `book->Read(player)` без закрытия меню, а обычные книги открывать внутри `InventoryMenu::OnHide()`.

4. **Мутация движка Skyrim из DX11-хука `BSGraphics::Renderer::End`**
   - Ссылки: [OverlayRenderer.cpp](../src/UI/OverlayRenderer.cpp#L263), [LootPanel.cpp](../src/UI/LootPanel.cpp#L95-L112), [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L1411), [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L1493), [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L1232)
   - `RefreshContainer()` → `ref->GetInventory()` вызывает `InitInventoryIfRequired()` (раскрывает LeveledLists, меняет `ExtraContainerChanges`, запускает init-скрипты) прямо в конце рендера кадра DX11. Там же вызываются `ApplyQuickLootMode()` и `RE::PlaySound()`.
   - **Исправление:** перенести сканирование контейнеров `LootPanel::Update()` и `ApplyQuickLootMode()` на игровой поток (`Main::Update` / `QueueMainTask`), убрать дублирующие `RefreshContainer()` из `InventoryWindow::Render()`, вызывать `RE::PlaySound` и `QueueAllInventory` через `Core::QueueMainTask`.

5. **Висячие указатели `TESBoundObject*` / `InvItem*` при перезагрузке сейва**
   - Ссылки: [InventoryModel.cpp](../src/Game/InventoryModel.cpp#L490-L499), [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L256-L259), [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L950-L959), [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L173-L181)
   - `InventoryModel::ResetSession()` обнуляет `snap_.revision = 0`; `InventoryWindow::view_` хранит сырые `const InvItem*` и пропускает пересборку, если ревизия снова совпала с `viewRev_`.
   - `ItemCapture::OnRevert()` при `menuOpen_ == true` (из-за асинхронного `RequestClose`) не чистит `job_`, `loaded_`, `liveObj_`, `rotatedNode_` и `"runtime_XXXXXXXX"` в `sprites_`: динамические `0xFF`-формы удаляются, указатели провисают, а при переиспользовании `0xFF` ID на новом сейве отображаются чужие иконки.
   - **Исправление:** сделать `snap_.revision` строго монотонным, в `view_` хранить индексы `std::size_t` вместо `const InvItem*`, в очередях `ItemCapture` хранить `RE::FormID` с резолвом через `LookupByID` перед использованием, а в `OnRevert()` безусловно сбрасывать активные задачи и `"runtime_"`-спрайты.

### 1.2. 3D-захват, DX11 и HUD-движок

6. **Несовпадение регистра ломает ~90% дискового кэша 3D-иконок между сессиями**
   - Ссылки: [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L199) vs [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L817), [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L825), [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L868), [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L878)
   - `MakeKey()` и `GetSpriteByKey()` форматируют FormID в **верхнем регистре** (`{:06X}`, например `skyrim.esm_01397E`), а `ScanDiskCache()` кладёт в `diskKeys_` **нижний регистр** (`ToLower`). Проверка `diskKeys_.contains(a_key)` проваливается для всех FormID с цифрами `A–F` (~90%+ всех предметов), заставляя переснимать PNG на каждом запуске.
   - **Исправление:** нормализовать ключи к нижнему регистру (`{:06x}`) везде или использовать регистронезависимые компараторы `TransparentIHash`/`TransparentIEqual`.

7. **Use-After-Free COM-объектов `ID3D11ShaderResourceView*` в середине кадра**
   - Ссылки: [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L906-L919), [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L1235), [TextureManager.cpp](../src/HUD/TextureManager.cpp#L54-L65), [EditorWindow.cpp](../src/UI/EditorWindow.cpp#L845)
   - Нажатие «Переснять все иконки» (`ResetCache(true)`) или «Перезагрузить текстуры» (`ClearCache()`) вызывает `srv->Release()` прямо во время построения `ImDrawList`, куда эти же `ImTextureID` уже добавлены в начале текущего кадра → обращение к освобождённому SRV в `FastImGuiDX11::RenderDrawData()` в конце того же кадра.
   - **Исправление:** перенести фактический `Release()` COM-объектов (и удаление кэша с диска) в отложенную очередь освобождения, очищаемую на границе следующего кадра перед `ImGui::NewFrame()`.

8. **Проверка знака в `HandleHealthDamage` отбрасывает реальный боевой урон**
   - Ссылки: [CombatTracker.cpp](../src/Game/CombatTracker.cpp#L200-L202)
   - Условие `if (... || a_damage < 0.1f) return;` отбрасывает все обычные удары Skyrim, потому что в SE/AE `Actor::HandleHealthDamage` передаёт **отрицательную** дельту здоровья (`-dmg`, см. `TrueHUD`). В результате Floating Damage и Hit Marker на живом уроне не срабатывают. Также `s_damageHookDepth` не обёрнут в RAII (исключение навсегда выключит трекинг на потоке).
   - **Исправление:** фиксировать `hpBefore` до вызова `orig(...)`, нормализовать знак урона (`-a_damage`), обернуть `s_damageHookDepth` в RAII-гард, учесть VR-индекс vtable (`0x106`).

9. **Гарантированное нарушение стека цветов ImGui в кнопке захвата хоткея**
   - Ссылки: [EditorWindow.cpp](../src/UI/EditorWindow.cpp#L765-L786)
   - `if (capturingEditorKey_) PushActiveButtonStyle();` → внутри `Button` флаг инвертируется `capturingEditorKey_ = !capturingEditorKey_;` → `if (capturingEditorKey_) PopActiveButtonStyle();` проверяет уже изменённый флаг (underflow/assert при старте захвата и утечка 3 цветов при отмене).
   - **Исправление:** сохранить `const bool wasCapturing = capturingEditorKey_;` перед кнопкой и проверять `wasCapturing` в обоих местах.

10. **Неперехваченный `nlohmann::json::type_error` (`std::terminate`) при повреждённом JSON**
    - Ссылки: [HudTypes.cpp](../src/HUD/HudTypes.cpp#L123-L252), [HudLayoutEngine.cpp](../src/HUD/HudLayoutEngine.cpp#L1370-L1473), [SkinManager.cpp](../src/HUD/SkinManager.cpp#L55-L101), [ProfileAutoSwitcher.cpp](../src/Game/ProfileAutoSwitcher.cpp#L44-L66)
    - `json::parse(..., false)` подавляет синтаксические ошибки, но `j.value("key", def)` и `a_j[i].get<float>()` бросают `type_error` при неверном типе значения (например, `null` или строка вместо числа), а `try/catch` отсутствует → падение игры.
    - **Исправление:** внедрить типизированный безопасный хелпер `GetOr<T>()` и обернуть загрузку пресетов/виджетов/скинов/авто-профилей в `try/catch`.

11. **UB в `std::clamp` при `enemyBars.minScale > maxScale`**
    - Ссылки: [HudTypes.cpp](../src/HUD/HudTypes.cpp#L143-L144), [WorldHudRenderer.cpp](../src/HUD/WorldHudRenderer.cpp#L244)
    - Границы валидируются независимо без `maxScale = std::max(minScale, maxScale)`, что нарушает предусловие `lo <= hi` в `std::clamp`.
    - **Исправление:** гарантировать `eb.maxScale = std::max(eb.minScale, eb.maxScale)` в `WorldHudFromJson` (и аналогично для `minOpacity`/`maxOpacity`).

12. **Гонка синхронной и асинхронной записи файлов + detached-потоки при выходе из игры**
    - Ссылки: [FormUtils.cpp](../src/Utils/FormUtils.cpp#L162-L228), [HudLayoutEngine.cpp](../src/HUD/HudLayoutEngine.cpp#L1440), [HudLayoutEngine.cpp](../src/HUD/HudLayoutEngine.cpp#L1574), [OverlayRenderer.cpp](../src/UI/OverlayRenderer.cpp#L150-L154), [ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L797-L804)
    - `SavePreset()` пишет синхронно через `WriteTextFileAtomic` в тот же `<preset>.json.tmp`, не блокируя `s_writeMutex` из `WriteTextFileAtomicAsync` (конфликт на `.tmp` и перезапись нового сохранения старым).
    - Множество `.detach()`-потоков захватывают локальные `static std::mutex`/`std::map` (и `spdlog`), что при выгрузке DLL на выходе из Skyrim даёт классический exit-CTD.
    - **Исправление:** объединить всю файловую запись (включая PNG и UI INI) через единую сериализованную очередь и управляемый рабочий поток (`std::jthread`), корректно завершаемый при выгрузке.

---

## 2. Серьёзные недоработки (высокий приоритет)

### 2.1. Инвентарь, экипировка и лут

- **Схлопывание разных копий (`ExtraDataList`) по `FormID`** ([InventoryModel.cpp](../src/Game/InventoryModel.cpp#L149-L177), [#L596](../src/Game/InventoryModel.cpp#L596), [#L612](../src/Game/InventoryModel.cpp#L612), [#L761-L835](../src/Game/InventoryModel.cpp#L761-L835)):
  - Заточенные/зачарованные/переименованные копии и заполненные/пустые камни душ (`GetSoulLevel()` не читается) сливаются в один слот.
  - `Drop()` передаёт `live.extra` (надетая копия!) вместо `live.freeExtra` — выбрасывание 1 из 2 мечей из сумки выбрасывает **надетый** меч.
  - `TakeEntry()` и `StoreInContainer()` берут только `extraLists->front()`, теряя свойства при переносе нескольких модифицированных копий.
- **Пропадающие надетые предметы и сломанный дуал-вилд** ([InventoryModel.cpp](../src/Game/InventoryModel.cpp#L108-L147), [#L551-L584](../src/Game/InventoryModel.cpp#L551-L584), [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L190)):
  - При `inventoryShowWornInBag = false` любые надетые предметы без слота на кукле — **факелы** (`FormType::Light` не обработан), **свитки** и **все модовые аксессуары в доп. слотах 44–61** (плащи, рюкзаки, сумки, очки, серьги) — полностью исчезают из интерфейса, их невозможно снять.
  - При дуал-вилде двух одинаковых клинков `Unequip()` вычисляет `left = wornLeft && !worn` (всегда `false`) — снятие левой руки снимает правую; `Use(item, true)` не использует `freeExtra`.
  - `UnequipOthersInSlot()` принудительно снимает законные ванильные комбинации (перчатки + наручи, капюшон + обруч, модовые кольца). Свитки помечены как `consumable` вместо экипируемых в руку.
- **Ошибки лута, преступлений и квестовых контейнеров** ([InventoryModel.cpp](../src/Game/InventoryModel.cpp#L676-L782), [InventoryMenu.cpp](../src/UI/InventoryMenu.cpp#L40-L58), [#L170](../src/UI/InventoryMenu.cpp#L170)):
  - `IsLootable()` не проверяет `IsActivationBlocked()` (обход квестовых скриптов/ловушек/витрин) и `IsSummoned()`, не поддерживает кучки пепла (`GetAshPileRef()`), а `replaceContainerMenu` перехватывает удалённые/облачные контейнеры (`!Is3DLoaded()`, напр. Deep Storage), после чего `OnShow()` их отбрасывает и открывает пустой инвентарь.
  - Проверка воровства не учитывает дружеский лимит стоимости (`IsPlayerAllowedToTakeItemWithValue`) и `ExtraOwnership` на отдельных предметах (штраф за взятие законных вещей у друзей и своих вещей из чужого сундука; вещи на трупах ошибочно получают метку `stolen`).
  - В луте трупов не собирается `ExtraDroppedItemList` (`GetDroppedInventory()` — выбитое оружие/щиты врагов невидимы) и не вызываются `ClearExtraArrows()` / `HandleRemoveItemFromContainer()` / `AddPlayerAddItemEvent()`.
- **Конфликты клавиш и модальных окон в `InventoryWindow` и `LootPanel`** ([InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L273-L307), [#L910-L914](../src/UI/InventoryWindow.cpp#L910-L914), [#L1352-L1388](../src/UI/InventoryWindow.cpp#L1352-L1388), [HotkeyManager.cpp](../src/UI/HotkeyManager.cpp#L17-L36), [#L146](../src/UI/HotkeyManager.cpp#L146), [LootPanel.cpp](../src/UI/LootPanel.cpp#L80-L196)):
  - `Shift+E` открывает диалог количества и в **том же кадре** `IsKeyPressed(E)` мгновенно его подтверждает.
  - `HandleItemInput` использует `AllowWhenBlockedByPopup` без проверки `!IsPopupOpen` — клики/клавиши пробивают попапы насквозь.
  - В режиме передачи клавиша `R` одновременно забирает всё из контейнера **и** выбрасывает предмет под курсором из сумки.
  - `HotkeyManager` перехватывает `Esc`/`Tab` безусловно — нельзя закрыть диалог количества или снять фокус с поиска, не закрыв весь инвентарь; `Ctrl+Z` в редакторе срабатывает даже при вводе текста в `InputText`.
  - В `FallbackInputSink` нет проверки `inMenu`, нет `LootPanel::ConsumeInput` и сломано колёсико мыши в инвентаре (`IsEditorOpen()` вместо `IsInteractive()`).
  - Смена `lootMode` в настройках при выключенном HUD оставляет QuickLootIE отключённым навсегда; при входе в загрузку/редактор `LootPanel::visible_` залипает в `true`; отсутствуют проверки `InBeastForm()`, `IsDead()`, `IsGrabbing()`, `HasActorDoingCommand()`.
- **Сломанный русский поиск/сортировка и отсутствующие глифы шрифта** ([FormUtils.cpp](../src/Utils/FormUtils.cpp#L32-L39), [OverlayRenderer.cpp](../src/UI/OverlayRenderer.cpp#L195-L200), [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L1053)):
  - `FormUtils::ToLower` работает только с ASCII → запрос `"железный"` не находит `"Железный меч"`.
  - Символы `✕` (`U+2715`) и `—` (`U+2014`) отсутствуют в загруженных диапазонах шрифта и отображаются как `?`.
- **Сбой `ImGuiListClipper` и отсутствие клиппера в контейнере** ([InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L926-L930), [#L1068-L1087](../src/UI/InventoryWindow.cpp#L1068-L1087)):
  - `Dummy(0, gap - ItemSpacing.y)` получает отрицательную высоту (`-2 px`), сбивая реальный шаг строки относительно `clipper.Begin(rows, cell + gap)` (нарастающее смещение скролла и обрезка нижних строк). Сетка контейнера вообще не использует клиппер.

### 2.2. 3D-захват, рендер, HUD и редактор

- **Подмена иконок в `ItemCapture`** ([ItemCapture.cpp](../src/HUD/ItemCapture.cpp#L342-L402), [#L980-L985](../src/HUD/ItemCapture.cpp#L980-L985)):
  - Дедупликация по пути `.nif` игнорирует `TESModelTextureSwap` (книги, робы, кольца, зелья с разными текстурами получают чужую иконку навсегда).
  - При ошибке загрузки модели `FindLoadedModel` берёт `loadedModels.back()` — иконку **предыдущего** предмета и сохраняет её на диск.
  - Чтение `loadedModels` происходит без `UI3DSceneManager::lock`, пока `IOManager` грузит модель в фоне.
  - `ClearRect()` молча не работает без `ID3D11DeviceContext1` (часть прокси ENB/DXVK), `IsSupportedFormat()` отклоняет HDR `R16G16B16A16_FLOAT` и MSAA (Community Shaders/ENB HDR), альфа-маттинг считается в нелинейном sRGB, а при `1440p/4K` лимит `kCapMax = 1024` обрезает длинное оружие.
- **Проблемы `FastImGuiDX11` и ресайза окна** ([FastImGuiDX11.cpp](../src/UI/FastImGuiDX11.cpp#L215-L315), [#L480-L517](../src/UI/FastImGuiDX11.cpp#L480-L517), [#L604-L664](../src/UI/FastImGuiDX11.cpp#L604-L664), [OverlayRenderer.cpp](../src/UI/OverlayRenderer.cpp#L136-L141), [#L287-L301](../src/UI/OverlayRenderer.cpp#L287-L301), [#L385-L410](../src/UI/OverlayRenderer.cpp#L385-L410)):
  - `vbCursor`/`ibCursor` сбрасываются в `0` **до** успешного `Map(DISCARD)` — при отказе `Map` следующий кадр перезапишет занятую GPU геометрию через `NO_OVERWRITE`.
  - Не проверяются `HRESULT` создания D3D11-стейтов, утечки при частичном провале `CreateDeviceObjects`/`InitImGui`, scissor-прямоугольники не ограничены `>= 0`, `ResetRendererCaches()` нигде не вызывается (залипание разрешения после `ResizeBuffers`/Alt-Tab), а `WndProcHook` и `RenderFrame` одновременно шлют в ImGui нескалированные и RT-скалированные координаты мыши (дребезг при апскейлерах/DPI).
  - `TextureManager.cpp:116` и `ItemCapture.cpp:835` вызывают `CoInitializeEx(COINIT_MULTITHREADED)` на главном UI-потоке без `CoUninitialize()`, ломая STA COM-вызовы.
- **Артефакты `BarPrimitives` и поломки системы скинов v0.5** ([BarPrimitives.cpp](../src/HUD/BarPrimitives.cpp#L453-L475), [#L510](../src/HUD/BarPrimitives.cpp#L510), [#L627-L693](../src/HUD/BarPrimitives.cpp#L627-L693), [SkinManager.cpp](../src/HUD/SkinManager.cpp#L560-L679), [HudLayoutEngine.cpp](../src/HUD/HudLayoutEngine.cpp#L335-L591)):
  - `ThreeStop` и `sheen` красят вершины **одного целого полигона** и режут его `PushClipRect` — в центре каждого `ThreeStop`-бара (включая дефолтный `EleriumHearth`!) образуется жёсткая ступенька цвета, а клип-ректы дробят один бар на 4–6 draw calls.
  - `DrawRadialBar` игнорирует `pulseWhenLow`, `GradientMode` и `glow`.
  - `SaveSkinFromPreset` не сохраняет новые поля v0.5 (`gradient`, `gloss`, `sheen`, `glow`, `leadingEdge`, `ticks`, `mid`-цвета); `ApplySkinToPreset` превращает `BarShape::Orb` (сферы) в прямоугольники и стирает пользовательские текстуры; 4 встроенных пресета (`MinimalistCenter`, `VerticalSidebars`, `MageArcane`, `StealthArcher`) меняют имя `activeSkin`, но не применяют сам скин, оставаясь в палитре Hearth.
- **Ошибки компаса, телеметрии, условий, авто-профилей и SDK**:
  - [CompassTracker.cpp](../src/Game/CompassTracker.cpp#L107-L147): сырые `TESQuestTarget*` и `teleportPath` читаются после освобождения `GetQuestTargetsLock()`; маркеры карты обрезаны первыми 512 штуками; направление берётся из `player->GetAngleZ()` (тела), а не камеры (ошибка при свободном обзоре от 3-го лица и верхом); radiant-теги `<Alias=...>` не подставляются.
  - [GameTelemetry.cpp](../src/Game/GameTelemetry.cpp#L162-L190), [#L472](../src/Game/GameTelemetry.cpp#L472): макс. заряд пользовательского зачарования не читается из `ExtraEnchantment::charge` (зажимается в 1000), разряженное до 0 оружие откатывается к `100%`, не проверяется `ExtraWorn`/`ExtraWornLeft`, опечатка `snap.leftHand.cooldownRem = snap.shoutRem;`, нет `ResetOnLoad()`.
  - [CombatTracker.cpp](../src/Game/CombatTracker.cpp#L366-L397), [HudLayoutEngine.cpp](../src/HUD/HudLayoutEngine.cpp#L1048-L1049): `HasBoss`/`HasCompanions` не включают скан в `PublishLocked`, кэш акторов не чистится при выключении скана, лечение игрока пропускается, а HoT-лечение не проходит порог `>= 3.0` за 1 кадр; `DamageKind::Crit` в живом бою вообще никогда не возвращается.
  - [ProfileAutoSwitcher.cpp](../src/Game/ProfileAutoSwitcher.cpp#L158-L238): гонка на `candidateBuild_` вне мьютекса; авто-переключение перетирает `activePreset` в INI, засоряет `undoStack_` и перетирает пресет персонажа после загрузки; лучник с убранным луком никогда не переходит в `Exploration`; перетаскивание слайдера задержки синхронно пишет на диск каждый кадр.
  - [DataBindingProvider.cpp](../src/Game/DataBindingProvider.cpp#L72-L97), [#L262](../src/Game/DataBindingProvider.cpp#L262), [#L500-L503](../src/Game/DataBindingProvider.cpp#L500-L503): `LookupByEditorID` не находит Перки/Заклинания/Предметы без PO3 Tweaks (и навсегда кэширует промахи по каждой набранной букве); `ApplyStages` идёт после `invertFill` (инвертированный голод красится наоборот); смена Survival-пресета не обновляет `maxVal`.
  - [EditorWindow.cpp](../src/UI/EditorWindow.cpp#L465-L616): сломан Undo/Redo — слайдеры позиции/размера/3D HUD не пушат снимок вообще, а пикеры цвета и остальные слайдеры пушат по 60 полных копий пресета в секунду.
  - [EleriumApiServer.cpp](../src/API/EleriumApiServer.cpp#L86-L146): виджеты, зарегистрированные до `kPostPostLoad` или при смене пресета, теряются; `autoSpawnInPreset` (включая Demo-виджет) навсегда засоряет JSON-пресет пользователя на диске.

---

## 3. Проблемы среднего и низкого приоритета (производительность, DX11, UX, гигиена)

- **Нарушение «zero-alloc / lock-free» горячих циклов**:
  - [OverlayRenderer.cpp](../src/UI/OverlayRenderer.cpp#L440) (и 6 мест в `InventoryWindow`/`LootPanel`) каждый кадр вызывают `ConfigManager::Get()` (блокировка + копирование 2 `std::string`) вместо быстрых атомиков.
  - [GameTelemetry.cpp](../src/Game/GameTelemetry.cpp#L465-L511) каждый кадр глубоко копирует `unordered_map` (`widgetBindings`, `widgetConditions`), `activeEffects` и 4 `EquippedSlotInfo` (~30 строк), хотя они обновляются раз в 6–20 тиков.
  - [CompassRenderer.cpp](../src/HUD/CompassRenderer.cpp#L15-L45) делает по 2 `shared_lock` + 2 поиска в `TextureManager` на каждый маркер каждый кадр (до 48 локов/кадр при отсутствии иконок).
  - [InventoryMenu.cpp](../src/UI/InventoryMenu.cpp#L198-L203) принудительно перестраивает весь инвентарь и контейнер каждые 0.5 сек даже на паузе (вместо подписки на `TESEquipEvent`).
  - [PlayerPreview.cpp](../src/Game/PlayerPreview.cpp#L533-L674) делает до 40 Havok-рейкастов за кадр при открытии и рейкастит каждый кадр на паузе, а `UpdateObstructions` может скрыть целую стену/пол интерьера.
- **Коллизии и баги UI/кэшей**:
  - [IconRenderer.h](../include/HUD/IconRenderer.h#L98): `formCache_` индексируется только локальным `FormID` без имени плагина (коллизии `0x000800` между модами); в `ItemCapture::sprites_` и `TextureManager::cache_` нет LRU-лимита VRAM.
  - [EditorPanels.cpp](../src/UI/EditorPanels.cpp#L491) и [#L518](../src/UI/EditorPanels.cpp#L518): коллизия ImGui ID `"Duration (s)"` в 3D World; вкладки и заголовки без стабильных `###id` сбрасываются при переключении языка EN/RU.
  - [VanillaHudSuppressor.cpp](../src/Game/VanillaHudSuppressor.cpp#L119-L138): при показе принудительно ставит `_alpha = 100` (проявляет скрытые игрой полоски), а `ResetCache()` освобождает `GFxValue` без `SafeStage`.
  - [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp#L593-L1488) и [LootPanel.cpp](../src/UI/LootPanel.cpp#L217-L285): жёсткие пиксельные размеры режутся при `uiScale >= 1.5`; локально захардкожены цвета Hearth (игнорируется `Slate`); обрезка названий в `LootPanel`; ванильная подсказка `[E] Обыскать` не скрывается.
  - [WorldHudRenderer.cpp](../src/HUD/WorldHudRenderer.cpp#L170-L171): призванные существа красятся цветом нейтралов вместо союзников.
  - [Config.cpp](../src/Core/Config.cpp#L58) и [EleriumUI.ini](../config/EleriumUI.ini): шаблон INI устарел (нет секции `[Loot]` и половины настроек v0.5); UTF-8 BOM из Блокнота молча ломает секцию `[Hotkeys]`.
  - **Поддерживаемость и лицензия**: [InventoryWindow.cpp](../src/UI/InventoryWindow.cpp) разросся до 1546 строк (стоит разбить на `PaperDoll` / `Grid` / `Popups` / `ContainerPane`); неиспользуемые поля (`InvItem::extra`, `InvSnapshot::carryBonus`, `contCell_`, `capturingHudKey_`, `capBlack_`/`capWhite_`); в [THIRD_PARTY.md](./THIRD_PARTY.md) указана GPL-3.0 (из-за `PlayerPreview`), но файла `LICENSE` в корне репозитория нет.

---

## 4. Унифицированные архитектурные улучшения (закрывают сразу группы проблем)

1. **Единая очередь отложенного освобождения GPU-ресурсов (`DeferredReleaseQueue`) + 1 фоновый `std::jthread` для I/O**:
   - Устраняет одновременно: UAF в `ItemCapture::ResetCache` и `TextureManager::ClearCache`, гонку синхронной/асинхронной записи `FormUtils`, exit-CTD от detached-потоков `SavePngAsync`/`SaveUiIniAsync`/`WriteTextFileAtomicAsync`.
2. **Хранение `RE::FormID` (и ключа `(plugin, localId)` в нижнем регистре) вместо сырых `TESBoundObject*`/`ExtraDataList*` + единый цикл `SessionLifecycle`**:
   - Решает сразу: 90% промахов дискового кэша, висячие указатели на `0xFF`-формах, коллизии `IconRenderer::formCache_`, утечки состояния `PlayerPreview`/`GameTelemetry`/`InventoryMenu`/`LootPanel` при загрузке и новой игре.
3. **Offscreen Render Target (MSAA + встроенный студийный свет) и GPU-шейдер альфа-маттинга для `ItemCapture`**:
   - Вместо копирования 4K backbuffer (`CopyResource` + `ClearView`) рендерить `UI3DSceneManager` в собственный `512×512` offscreen RT с нейтральным 3-точечным светом, извлекать альфу в линейном пространстве + делать дилатацию краёв и даунсэмпл на GPU, и упаковывать спрайты в LRU-атлас `2048×2048`. Это разом чинит HDR/MSAA/ENB/DXVK, обрезку на 4K, тёмные ореолы, тёмные иконки из пещер, «коричневую коробку» live-превью и ускоряет readback на порядок.
4. **Неизменяемые `shared_ptr<const ...>` суб-снимки + переход на `lastHitData` и `Main::Update`**:
   - Перевести `GameTelemetry`, `CombatTracker`, `CompassTracker`, `InventoryModel` на публикацию `shared_ptr<const>` (ноль глубоких копий в кадре), вынести `LootPanel` и инициализацию контейнеров из `Renderer::End` на `Main::Update`, а классификацию урона брать напрямую из `actor->currentProcess->middleHigh->lastHitData` (как в TrueHUD — сразу чинит знак урона, криты и рассинхрон с `TESHitEvent`).
5. **Безопасный слой JSON (`GetOr<T>`) + коалесцируемый Undo (`IsItemActivated`) + единый ввод (`ModalStack`)**:
   - Защищает от `json::type_error` во всех загрузчиках, чинит Undo/Redo на всех слайдерах/цветах, и вводит единый приоритет закрытия по `Esc` (Попап → Поиск → Инвентарь/Студия) без конфликтов клавиш.

---

## 5. Что было бы полезно добавить

1. **Наборы снаряжения (Equipment Loadouts / Gear Sets) и радиальное колесо (Wheeler-стиль) / Hotbar (Soulsy-стиль)**:
   - В Elerium уже есть и кукла экипировки, и 3D-иконки предметов, и HUD-композитор — добавление 4–8 пресетов экипировки с переключением хоткеем или круговым колесом с замедлением времени идеально свяжет HUD и инвентарь в единую экосистему.
2. **Умное управление инвентарём и большими сундуками**:
   - Поиск, фильтрация по категориям и сортировка **внутри панели контейнера** (критично для домашних сундуков с 500+ предметами).
   - Кнопки **«Сложить совпадающие стаки»** (Deposit Matching — автоматическая раскладка ингредиентов/слитков/камней по сундукам дома) и **«Взять ценное»** (порог цена/вес + золото + отмычки + зелья).
   - Полоска **дополнительных надетых слотов (аксессуары/моды/факелы)** под куклой + чипы быстрых фильтров (`Новое`, `Избранное`, `Краденое`, `Зачарованное`, `Квест`) и кнопка очистки поиска `×`.
3. **Информативные микро-индикаторы предметов (уровень moreHUD / SkyUI / QuickLootIE)**:
   - Уровень заполнения камней душ (`Великий (Великий)` vs `Пустой`), иконка **прочитанной книги** / **изученного зачарования** (можно ли разобрать на пентаграмме), уровень заточки (`Легендарный`), зелёная/красная стрелка «лучше текущего» прямо в быстром луте и контейнере.
   - В `LootPanel` — предпросмотр изменения переносимого веса (`245 + 12 / 300`) и быстрое действие **«Использовать/Съесть/Прочитать прямо из контейнера»** без попадания в сумку.
4. **Полноценная навигация с клавиатуры и геймпада + кастомные текстовые шаблоны HUD**:
   - Поддержка WASD/стрелок/D-pad в сетке инвентаря, `LootPanel` и в редакторе Studio, динамические подсказки клавиш из `ControlMap`.
   - Виджет **многострочного шаблона текста** (`{hp}/{hpMax} | AR {armor} | {global:EDID}`) и реактивные анимации виджетов (вспышка при крите/лечении/нехватке ресурса, TrueHUD-полоса равновесия/stagger через SDK).
5. **Студийное освещение и контекстные ракурсы в `PlayerPreview`**:
   - Мягкий временный key/rim-свет вокруг персонажа (чтобы броню было видно в тёмных подземельях) и плавный зум на нужную зону тела при наведении на слот куклы (голова для шлемов/обручей, торс для кирас, полный рост по умолчанию).
