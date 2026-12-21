<p align="center"><img src="assets/linkoarts-icon.png" width="200" alt="L/A Port"></p>

<h1 align="center">L/A Port</h1>

<p align="center"><b>GTA VI на ПК — сборка LinkoArts на основе larp + VODKA и свой лаунчер</b><br>
<a href="../../releases/latest">Скачать</a> · <a href="#english">English</a></p>

<p align="center"><img src="shots/1.png" width="80%"></p>

## Что это

**L/A Port** — готовая к игре сборка порта GTA VI для Windows. Её основа — открытые проекты larp и VODKA, а сверху наш **LinkoArts Launcher**. Лаунчер ставит и обновляет сборку, сам подбирает настройки под ваш ПК и в один клик ставит моды. Файлов игры здесь нет: нужна ваша собственная копия.

## Возможности

- **Настройки под ваш ПК.** При первом запуске лаунчер смотрит на видеокарту, процессор и память и выбирает разрешение, DLSS/FSR и качество. На RTX 20/30 по умолчанию стоит облегчённая модель DLSS. Кнопка «Вернуть как было» отменяет рекомендацию.
- **Окно настроек F10 прямо в игре:** экран, разрешение и полноэкранный режим, апскейлинг (DLSS/FSR), качество, управление, моды. Есть поиск по настройкам.
- **Моды в один клик:** Kerosene, Menyoo, ViceMon, Modmee. Версии проверены со сборкой, обновления приходят через лаунчер.
- **Онлайн и РП-сервер** через MurCHAT: работы, свой персонаж, дома, метки мест на карте.
- **Защита памяти на ПК с 16 ГБ ОЗУ:** сборка следит за памятью и предупреждает до вылета.
- **Обновления** приходят автоматически; если GitHub недоступен, их раздаёт зеркало.

## Цель серии 0.49

**30–40 стабильных fps на RTX 30** (эталон: RTX 3060 + i5-11400F, 1080p) без генерации кадров. Потом RTX 20 и GTX 10.

## Установка

1. Скачайте `LinkoArts-Launcher.exe` из [последнего выпуска](../../releases/latest).
2. Запустите его и укажите папку с вашей копией игры.
3. Лаунчер скачает сборку, подберёт настройки и запустит игру. Настройки в игре — клавиша **F10**.

В выпуске лежит и `LinkoArts-build.zip`: та же сборка для установки вручную.

**Системные требования:** Windows 10/11 x64, видеокарта NVIDIA RTX 20 и новее (лучше всего RTX 30/40), 16 ГБ ОЗУ (лучше 32), SSD.

## Снимки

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
