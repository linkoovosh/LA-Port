<p align="center"><img src="assets/linkoarts-icon.png" width="200" alt="L/A Port"></p>

<h1 align="center">L/A Port</h1>

<p align="center"><b>GTA VI на ПК — сборка LinkoArts на основе larp + VODKA и свой лаунчер</b><br>
<a href="../../releases/latest">Соло-лаунчер</a> · <a href="https://github.com/linkoovosh/LA-Port/releases/download/launcher-online-v0.8.41/LinkoArts-Launcher-Online.exe">Онлайн-лаунчер</a> · <a href="#english">English</a></p>

<p align="center"><img src="shots/new-1.jpg" width="80%"></p>
<p align="center"><sub>Сборка 0.50 · 42 fps стабильно без генерации кадров · настройки «Высоко»</sub></p>

## Что это

**L/A Port** — готовая к игре сборка порта GTA VI для Windows. Её основа — открытые проекты larp и VODKA, а сверху наш **LinkoArts Launcher**. Лаунчер ставит и обновляет сборку, сам подбирает настройки под ваш ПК и в один клик ставит моды. Файлов игры здесь нет: нужна ваша собственная копия.

## Что нового (22.12.2026)

| | Версия | Что внутри |
|---|---|---|
| **Сборка** | **0.50.0** | новая основа: плавная подача кадров (F10 → «Плавная подача кадров»), исправление Reflex, быстрее подгрузка, дождь без артефактов, без мерцания одежды и волос на NVIDIA; всё из 0.49.11 (без мерцания текстур на RTX 20/30, автосохранение в РП выключено). ⚠ Первый запуск после обновления пересобирает шейдеры ~30 мин |
| **Соло-лаунчер** | **0.8.44** | блок «Рекомендуемые для слабых и средних ПК» с честными замерами; моды игрока не теряются при обновлении; озвучка MGV подключается сама; полный список версий; лицензии и авторы модов |
| **Онлайн-лаунчер** | **0.8.42** | впервые отдельно: онлайн и РП-сервер через MurCHAT |
| **Онлайн-мод** | **.32** | РП-старт, метки мест, работы, банкоматы, такси с прохожими; админ-панель для модераторов |
| **РП-сервер** | обновлён | обязательный свой персонаж, $500–1000 на старте, предыстории и места появления, админы и модераторы |

## Возможности

- **Настройки под ваш ПК.** При первом запуске лаунчер смотрит на видеокарту, процессор и память и выбирает разрешение, DLSS/FSR и качество. Кнопка «Вернуть как было» отменяет рекомендацию.
- **Окно настроек F10 прямо в игре:** экран, разрешение и полноэкранный режим, апскейлинг (DLSS/FSR), качество, управление, моды, поиск по настройкам.
- **Моды в один клик:** Kerosene, Menyoo, ViceMon, Modmee, VISE и другие. Версии проверены со сборкой, лицензии ставятся рядом с модом.
- **Защита памяти на ПК с 16 ГБ ОЗУ:** сборка следит за памятью и предупреждает до вылета.
- **Обновления** приходят автоматически; если GitHub недоступен, их раздаёт зеркало MurCHAT.

## Производительность

**Наш замер** (21.12.2026, сборка 0.49.10, RTX 4060, 1080p, DLSS «Производительность», центр города, без генерации кадров): **46 fps**, 1% кадров тяжелее 36 мс. Разброс между заходами ±2–3 fps.

**У игроков** (отчёты лаунчера за 7 дней, сборки 0.49.x, медиана по ПК; **настоящие кадры без генерации**, с генерацией кадров на RTX 40/50 на экране их заметно больше):

| Видеокарты | ПК в выборке | Средний fps у игроков (замер, 0.49.x, любые настройки) | Ожидаемо на 0.50 при 1080p + DLSS «Производительность» (**оценка, не замер**) |
|---|---|---|---|
| RTX 20 | 3 | 24 | ~30–35 |
| RTX 30 | 21 | 28 | ~38–48 |
| RTX 40 | 18 | 29 | ~45–60 |
| RTX 50 | 24 | 35 | ~55–70 |

**Откуда оценка** (прогноз, а не измерение; заменим на реальные отчёты игроков с 0.49.11 через несколько дней):
- основа — наш замер на **RTX 4060: 46–48,5 fps** в центре города на 0.49.11-уровне (1080p, DLSS «Производительность», без генерации кадров), пересчитанный на другие карты по их относительной мощности;
- у игроков в замере стоят самые разные настройки (часто 1440p/4K и высокое качество), поэтому их средний fps ниже, чем на рекомендуемых;
- на RTX 20/30 по умолчанию облегчённая модель DLSS; плюс блок «Рекомендуемые для слабых и средних ПК» в лаунчере 0.8.42 (+5% на нашем замере);
- на быстрых картах верх диапазона может ограничивать процессор; с генерацией кадров (RTX 40/50) на экране кадров ещё больше.

Цель серии 0.49/0.50 — **30–40 стабильных fps на RTX 30** (RTX 3060 + i5-11400F, 1080p) без генерации кадров. Дальше — RTX 20 и GTX 10.

## Онлайн и РП

Онлайн и РП-сервер — **только в онлайн-лаунчере** (соло-лаунчер — для одиночной игры).

- Аккаунт: регистрация в **MurCHAT** — https://linkoarst-murchat.ru
- **Свой персонаж обязателен:** редактор внешности, тату, одежды и имени. Джейсона и Лючии в РП нет.
- **Предыстория** решает, где вы появитесь: «Рабочая виза» (аэропорт), «Турист» (пристань), «Бедолага» (трейлерный парк). Дальше — там, где вышли.
- **Старт:** $500–1000 у каждого нового персонажа.
- **Работы:** курьер, механик, такси (заказы игроков и прохожих), дальнобойщик, автобус и другие; базы отмечены на карте.
- **Карта:** все места подписаны по-русски и со своими значками; банкоматы по городу.
- **Меню РП** — клавиша **Home**; настройки — **F10**.

## Установка

**Одиночная игра**
1. Скачайте `LinkoArts-Launcher.exe` из [последнего выпуска](../../releases/latest).
2. Запустите и укажите папку с вашей копией игры (где лежит `game_scarlett_master.exe`).
3. Лаунчер скачает сборку, подберёт настройки и запустит игру. ⏳ Первый запуск 10–30 минут: игра собирает шейдеры под вашу видеокарту.

**Онлайн и РП**
1. Скачайте [`LinkoArts-Launcher-Online.exe`](https://github.com/linkoovosh/LA-Port/releases/download/launcher-online-v0.8.41/LinkoArts-Launcher-Online.exe) (или кнопка «Играть по сети / РП» в соло-лаунчере) и поставьте в **отдельную папку**.
2. Укажите папку с игрой, войдите аккаунтом MurCHAT, выберите **LinkoArts RP** → «Играть».

В выпусках сборки лежит и `LinkoArts-build.zip` — та же сборка для установки вручную.

**Системные требования:** Windows 10/11 x64, NVIDIA RTX 20 и новее (лучше RTX 30/40/50), 16 ГБ ОЗУ (лучше 32), SSD, свежий драйвер NVIDIA.

## Снимки

<p align="center"><b>Новое на 0.50: 42 fps стабильно без генерации кадров, настройки «Высоко»</b></p>
<p align="center"><img src="shots/1.png" width="100%"></p>
<p align="center"><img src="shots/new-2.jpg" width="48%"></p>
<p align="center"><sub>Сборка 0.50, RTX 4060, ПК автора порта. Снимки игры без обработки.</sub></p>

| Окно настроек F10 | Поиск по настройкам |
|---|---|
| <img src="shots/f10-screen.png"> | <img src="shots/f10-dlss.png"> |
| **Моды в F10** | **Лаунчер** |
| <img src="shots/f10-linkomods.png"> | <img src="shots/launcher.png"> |
| **Моды в один клик** | **Игра** |
| <img src="shots/launcher-mods.png"> | <img src="shots/3.png"> |
| <img src="shots/2.png"> | <img src="shots/4.png"> |
| <img src="shots/5.png"> | <img src="shots/6.png"> |

## Сообщество

Новости, помощь и онлайн — в **MurCHAT**. Журнал вылета лаунчер отправляет нам в один клик: по таким отчётам мы и чиним.

---

<a name="english"></a>
## English

**L/A Port** is a ready-to-play GTA VI PC build for Windows. It is based on the open larp and VODKA projects, with our own **LinkoArts Launcher** on top.

- **Settings for your PC.** The launcher picks resolution, DLSS/FSR and quality from your GPU, CPU and RAM. RTX 20/30 get the lighter DLSS model by default, and one click undoes it.
- **In-game F10 settings window**: display, resolution, fullscreen, upscaling, quality, controls, mods, with search.
- **One-click mods**: Kerosene, Menyoo, ViceMon, Modmee, version-checked against the build.
- **Online and an RP server** via MurCHAT.
- **Memory guard** for 16 GB PCs, automatic updates and an update mirror.

**Install:** download `LinkoArts-Launcher.exe` from the [latest release](../../releases/latest), run it, point it at your own game folder. **No game files are included.**

**Requirements:** Windows 10/11 x64, NVIDIA RTX 20 or newer (RTX 30/40 recommended), 16 GB RAM (32 GB recommended), SSD.

**Goal of the 0.49 series:** stable 30–40 fps on RTX 30 (RTX 3060 + i5-11400F, 1080p), native, without frame generation.

## Благодарности и лицензии / Credits & licenses

L/A Port стоит на плечах этих проектов. Спасибо их авторам!
L/A Port is built on these projects — thank you to their authors!

**Отдельное спасибо [PEVsufferer (sott)](https://github.com/PEVsufferer)** — автору [ViceMon](https://github.com/PEVsufferer/ViceMon), ViceCam, VImenu, ViceCrash и ViceASI.
**Special thanks to [PEVsufferer (sott)](https://github.com/PEVsufferer)**, author of [ViceMon](https://github.com/PEVsufferer/ViceMon), ViceCam, VImenu, ViceCrash and ViceASI.

| Проект / Project | Автор / Author | Лицензия / License |
|---|---|---|
| [VODKA](https://github.com/skuza-oss/vodka) | skuza-oss | GPL-3.0 |
| larp (LarpCity) | LarpCity / CNF | — |
| [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) | outcome | MIT |
| [ViceMon](https://github.com/PEVsufferer/ViceMon) | **PEVsufferer** | GPL-3.0 (+ Dear ImGui, MIT) |
| [Kerosene](https://github.com/ACDevkit/Kerosene) | ACDevkit | MIT |
| [Kerosene Multiplayer](https://github.com/Satanas1275/Kerosene-multiplayer) | Satanas1275 | see repository |
| [VISE](https://github.com/letilav0/VISE) | letilav0 | MIT |
| [Modmee Character Editor](https://github.com/Modmee/modmee-character-editor) | Modmee | GPL-3.0 |
| [Protagonist Swap](https://github.com/Sweet-Victory/protagonist-swap-mod) | Sweet-Victory | GPL-3.0 |
| [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12) | joeplenty | MIT |
| [Meritline](https://github.com/iamdopamine/Meritline) | iamdopamine | see repository |

Моды скачиваются из официальных выпусков их авторов вместе с файлами лицензий. Исходный код наших изменений — в ветках `larp` (сборка) и `launcher` (лаунчер) этого репозитория.
Mods are downloaded from their authors' official releases together with their license files. The source of our changes is in this repository's `larp` (build) and `launcher` (launcher) branches.
