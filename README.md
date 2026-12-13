# LinkoArts build

[![Билд](https://img.shields.io/github/v/release/linkoovosh/LinkoArts-build?include_prereleases&filter=v*&label=%D0%B1%D0%B8%D0%BB%D0%B4)](https://github.com/linkoovosh/LinkoArts-build/releases?q=v0&expanded=true)
[![Лаунчер](https://img.shields.io/github/v/release/linkoovosh/LinkoArts-build?filter=launcher-v*&label=%D0%BB%D0%B0%D1%83%D0%BD%D1%87%D0%B5%D1%80)](https://github.com/linkoovosh/LinkoArts-build/releases/latest)
[![MurCHAT](https://img.shields.io/badge/MurCHAT-%D1%81%D0%B5%D1%80%D0%B2%D0%B5%D1%80-8b6cff)](https://linkoarst-murchat.ru/invite/QwhNDBD9)
[![Boosty](https://img.shields.io/badge/Boosty-%D0%BF%D0%BE%D0%B4%D0%B4%D0%B5%D1%80%D0%B6%D0%B0%D1%82%D1%8C-f15f2c)](https://boosty.to/linkoarts)

**Сборка для обычных ПК и свой лаунчер, который сам подбирает настройки под ваше железо.**
Основа — [larp (LarpCity)](https://github.com/larpcity/larp), слой совместимости, который запускает Xbox-версию
игры на Windows из **ваших собственных файлов**. Сверху — исправления и функции LinkoArts.

> **Здесь нет файлов игры.** Нужна ваша собственная копия. Проект не связан с разработчиком или издателем игры.

*English summary at the [bottom](#english).*

---

## Последние версии — 10 декабря 2026 (вечер)

| Что | Версия | Главное |
|---|---|---|
| **LinkoArts build** | **0.48.7** | ограничение кадров по умолчанию 60, а не 30 игры: у многих игроков кадры стояли ровно на 30 (замер на RTX 4060: 30 → 34); с 0.48.6 — три исправления larp против сброса видеокарты (`0x887A0005`), кадров столько же; с 0.48.5 — исправлен вылет `+0x4f3fc13` в плотной части карты (кончался пул графических записей); с 0.48.4 — генерация кадров подстраивается под то, сколько кадров реально даёт игра: на мониторах 59-75 Гц больше не снижается с 3x до 2x без пользы (из-за этого после 0.48.3 «упал FPS»); с 0.48.3 — онлайн LinkoArts на 30 человек: свой сервер, вкладка F10 → «Онлайн» со сменой сервера, урон между игроками; на мониторе 60 Гц генерация кадров больше не опускает игру до 15 кадров (кратность подстраивается под частоту монитора); на видеокартах AMD ещё два исправления от зависания видеокарты; с управлением «мышь и клавиатура» мышь захватывается сама, как только окно игры становится активным, и окно игры при запуске выходит на передний план; подключённый руль или геймпад с дрейфом стика больше не отключает клавиатуру и мышь; с 0.48.2 — на видеокартах AMD Radeon больше не сбрасывается видеокарта в первые минуты (включены исправления larp для AMD); с 0.48.1 — после вылета или «Стопа» следующий запуск больше не уходит в «безопасный режим» (без модов, онлайна, генерации и с новой сборкой шейдеров); с 0.48 — основа larp от 12.12 (419 правок): исправлен вывод кадров генерации, на котором падал драйвер NVIDIA; безопасный режим после вылетов; шейдеры переводятся быстрее; с 0.47 — на ~10 % больше кадров (замер на RTX 4060): из VODKA — 16-битные числа в шейдерах одной операцией, быстрая математика, DLSS пресет K; основа larp от вечера 11.12; кэш шейдеров собирается заново; с 0.46 — настройки графики, которые игра применяет «сбросом кадра» (тени, синхронизация и др.), меняются со следующего запуска, а не на ходу — смена на ходу роняла игру; с 0.45 — основа larp от 11.12 (322 правки: нижний предел подгрузки 2400 МБ против `+0x2279daa`, ожидание видеокарты не дольше 60 с, «Вождение с клавиатуры» без перезапуска, рекомендуемые настройки под ПК); слишком старый процессор (без AVX2) останавливается с причиной, а не виснет; с 0.44 — газ на W/S не перескакивает на мышь; с 0.43 — на картах до 10 ГБ лимит подгрузки растёт, пока на видеокарте есть место, — против зависаний (полный пул при свободной памяти); с 0.42 — основа larp от 10.12, меньше вылетов `0xc0000005`, повтор при нехватке памяти; с 0.41 — квадратные тени на RTX 50, с 0.40 — вылет `0x80000003` |
| **LinkoArts Launcher** | **0.7.7** | перепутанные клавиши из старых билдов возвращаются к Classic PC (копия файла сохраняется); своё окно для зависания на старте; с 0.7.6 — журналы с концом, предупреждение о сборке шейдеров при первом запуске, проверка процессора; с 0.7.5: журналы игр и отчёты о вылетах разработчику по одному согласию; узнаёт вылет `+0x2279daa` (не хватило памяти под подгрузку); после потери видеокарты включает DRED; без ошибки «Warm-up failed»; ViceMon 1.1; переключатели «Строка статуса» и «Ники над игроками»; честно пишет, если видеокарта не подходит; скачивает с сервера MurCHAT, если GitHub не открывается |
| **Kerosene Multi** (версия LinkoArts) | **1.1.1-linkoarts.1** | лобби — в F10 → Linkomods → «Пати», ники игроков над головой, плавное движение игроков, машины видно, приглашения через MurCHAT |

Полный список изменений — в [релизах](https://github.com/linkoovosh/LinkoArts-build/releases) и в
[`linkoarts/CHANGES.txt`](linkoarts/CHANGES.txt).

## Как начать

1. **Скачайте лаунчер:** [LinkoArts-Launcher.exe](https://github.com/linkoovosh/LinkoArts-build/releases/latest/download/LinkoArts-Launcher.exe).
   Если GitHub у вас не открывается — [то же самое с нашего сервера](https://linkoarst-murchat.ru/linkoarts/mirror/launcher/LinkoArts-Launcher.exe)
   (одновременно качают двое; если пишет «занято» — подождите минуту).
2. Запустите его, укажите папку со **своей** копией игры (где лежит `game_scarlett_master.exe`).
3. Нажмите **«Установить»**, потом **«Играть»**. Лаунчер сам подберёт настройки под ваш ПК и сам будет обновляться.

Первый запуск каждой новой версии долгий: шейдеры игры переводятся заново. Если после этого экран однотонный —
нажмите **Enter** (на геймпаде Start или A).

## Что подойдёт

| | Нужно |
|---|---|
| Видеокарта | **NVIDIA RTX 20 и новее** или **AMD RX 6000 и новее**. GTX 16xx работает. Intel Arc A-серии (A380–A770) не подходит: у неё нет SV_Barycentrics, билд не запустится. |
| Не запустится | GTX 10xx и старше, AMD RX 400/500/5000, Vega, встроенная графика Intel — у них нет mesh-шейдеров (Shader Model 6.6). Лаунчер пишет об этом в «Ваш ПК». |
| Память | 16 ГБ минимум, лучше 32 ГБ; файл подкачки — по выбору системы или 16–32 ГБ |
| Диск | SSD; на диске с кэшем — 10 ГБ свободно и больше |
| Система | Windows 10 или 11 (64-бит) |

## Что умеет

**Лаунчер**
- подбирает настройки под видеокарту и память; сам поднимает кэш шейдеров драйвера NVIDIA (меньше вылетов `0x887A0005`);
- настройки из меню **F10** не сбрасываются при обновлении;
- **моды одной кнопкой** с GitHub их авторов: Kerosene, Kerosene Multi, VISE, Modmee, Protagonist Swap, ViceMon, Menyoo DX12, Meritline;
- **LinkoArts Online**: мультиплеер и MurCHAT одной галочкой — ник и аватарка, друзья, «Позвать» и «Присоединиться к другу» прямо из игры;
- **отчёты о вылетах** автору через MurCHAT — только с вашего согласия;
- если GitHub недоступен — скачивает с **зеркала на сервере MurCHAT**; каждый файл сверяется с подписанным списком, подменить его нельзя.

**Билд** (меню F10)
- меню в стиле лаунчера, с мышью и геймпадом, на русском;
- переназначение клавиш, вкладка **Linkomods** (настройки модов прямо в игре), раздел **«Пати»** для мультиплеера;
- полёт на вертолёте и самолёте мышью, выравнивание камеры за машиной (F8);
- исправления основы, которые ещё не приняты у её авторов (их номера — в заметках к релизам).

## Если что-то не так

| Что видите | Что делать |
|---|---|
| `0x887A0005` (видеокарта «потерялась») | обновите лаунчер — он поднимет кэш шейдеров NVIDIA; в F10 → «Кадры» снизьте генерацию кадров |
| `0x80000003`, адрес `+0x2279daa` | исправлено в 0.40; если повторится — F10 → «Память» → «Бюджет стриминга» → 3000 MB |
| квадраты на земле и в тенях (RTX 50) | исправлено в 0.41 |
| «unsupported GPU», код 78 | видеокарта не подходит (см. «Что подойдёт») |
| лаунчер пишет, что GitHub недоступен | лаунчер 0.7.0+ сам возьмёт файлы с сервера MurCHAT |

Сообщить о проблеме: кнопка в лаунчере, отчёт о вылете через MurCHAT или [обращение здесь](https://github.com/linkoovosh/LinkoArts-build/issues/new/choose) —
с журналом из лаунчера.

> ⚠️ **Никогда не вставляйте в PowerShell команды из комментариев на GitHub или из личных сообщений** (вида `iex (irm ...)`).
> Это вирус под видом «совета». Мы такие команды не публикуем.

## Где что лежит

| Ветка / место | Что там |
|---|---|
| **`larp`** (эта) | исходники билда: основа larp + правки LinkoArts; пакет игрока — в [`linkoarts/`](linkoarts) |
| [`launcher`](https://github.com/linkoovosh/LinkoArts-build/tree/launcher) | исходники LinkoArts Launcher |
| [`main`](https://github.com/linkoovosh/LinkoArts-build/tree/main) | архив прежней линии (Darner / VIctory-NVIDIA, билды до 0.22) |
| [Релизы](https://github.com/linkoovosh/LinkoArts-build/releases) | `v0.xx` — билд (тестовые), `launcher-v0.x.x` — лаунчер, `mirror` — подписанный список для зеркала |
| [Kerosene Multi (LinkoArts)](https://github.com/linkoovosh/Kerosene-multiplayer) | наша версия мода Satanas1275 |

Всё собирает GitHub Actions — ни один файл релиза не собран на чьём-то ПК; у каждого файла есть SHA-256.

## Авторы и лицензии

- Основа: [larp / LarpCity](https://github.com/larpcity/larp) (её README — [`docs/README-larpcity.md`](docs/README-larpcity.md)), выросшая из
  [VIctory](https://github.com/Marvisak/VIctory) (Marvisak). Лицензия GPL-3.0-or-later ([LICENSE](LICENSE)).
- Лаунчер — форк [VILauncher](https://github.com/dazacode/vilauncher), GPL-3.0.
- Kerosene Multi — мод [Satanas1275](https://github.com/Satanas1275/Kerosene-multiplayer), CC BY-NC-SA 4.0: только некоммерческое использование.
- Остальные моды скачиваются с GitHub их авторов, под их лицензиями.
- Файлов игры и файлов NVIDIA здесь нет.

---

## English

**LinkoArts build** runs the Xbox version of the game on Windows from **your own game files**, on top of
[larp (LarpCity)](https://github.com/larpcity/larp), with LinkoArts' fixes and its own **LinkoArts Launcher**, which
picks settings for your PC, installs mods in one click, links to MurCHAT for online play and updates itself
(from a signed mirror on the MurCHAT server when GitHub cannot be reached). Latest: build **0.48.7**, launcher **0.7.14**.
Get the launcher from [the latest release](https://github.com/linkoovosh/LinkoArts-build/releases/latest), point it at
your own copy of the game, press Install, then Play. Needs an NVIDIA RTX 20+ or AMD RX 6000+ card (Intel Arc A series does not fit);
GTX 10-series, RX 400–5000, Vega and Intel integrated graphics lack mesh shaders and cannot run it.
**No game files here.** Never paste PowerShell commands from issue comments: they are malware.
