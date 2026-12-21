<p align="center">
  <img src="assets/icon-1024.png" alt="LinkoArts Launcher" width="128">
</p>

# LinkoArts Launcher

Запускатель для одного билда — [LinkoArts build](https://github.com/linkoovosh/LA-Port). Он скачивает билд из его выпусков на GitHub, проверяет скачанное, обновляет и запускает игру **с вашей собственной копией файлов игры**.

> **Игры в нём нет.** Запускатель не содержит, не скачивает и не распространяет файлы игры и не связан ни с одним издателем игр. См. [LEGAL.md](LEGAL.md).

*English summary: [below](#in-english).*

## Что он делает

- **Устанавливает билд.** Берёт `LinkoArts-build.zip` из самого нового выпуска `linkoovosh/LA-Port`, сверяет размер и SHA-256 с тем, что сообщает GitHub, и распаковывает. На компьютере ничего не компилируется: Git, Rust и средства сборки не нужны.
- **Обновляет.** Когда выходит новый выпуск, показывает это и по вашему нажатию заменяет билд. Прежний билд сохраняется — к нему можно один раз вернуться.
- **Запускает игру в выбранном режиме** (вкладка «Режим»): DLSS (выкл. / качество / баланс / скорость), генерация кадров (выкл. / по клавише F6 / с самого старта), меньше теней, потолок кадров, панель с цифрами. Запускатель задаёт раннеру ровно те настройки, которые задал бы собственный `scripts\play.ps1` билда; это проверяет тест на 264 сочетаниях ключей.
- **Готовит шейдеры** один раз для каждого нового раннера перед первым запуском (несколько минут).
- **Скачивает файлы NVIDIA** для DLSS по нажатию кнопки — с GitHub самой NVIDIA, с проверкой SHA-256 архива и подписи NVIDIA у каждой библиотеки. В билде и в запускателе этих файлов нет.
- **Сохранения** (вкладка «Сохранения»): экспорт текущего сохранения в ZIP, импорт из ZIP, именованные контрольные точки, «сделать текущим» для любой из них. При нажатии «Играть» можно продолжить, начать заново или сыграть с копии. Ничего не затирается: удаление переносит папку в `deleted-saves`.
- **Журнал запуска** целиком, отчёт о кадрах после каждой игры (среднее, медиана, 5 % и 1 % худших), свой счётчик времени в игре.
- **Место на диске:** сколько занимают билд, прежний билд, кэш шейдеров и сохранения; кэш и прежний билд можно очистить, сохранения — никогда.
- **Языки:** русский и английский (по языку системы или по выбору в настройках).
- **Чужие билды.** Кнопка «Добавить билд» подключает билд другого автора: по ссылке на Git (скачивается и собирается на вашем ПК, нужны Git, Rust и средства сборки C++ — запускатель предложит их поставить) или из ZIP. Это возможность исходного VILauncher; у такого билда его же вкладки «Графика» и «Параметры запуска». Запускатель чужой код не проверяет: добавляйте только то, чему доверяете.

Сохранения и кэш шейдеров лежат там же, где их держат собственные сценарии билда (`%LOCALAPPDATA%\VIctory\…`). Поэтому тем, кто раньше запускал игру через `Играть.cmd`, ничего переносить не надо, и оба способа запуска работают с одними и теми же файлами.

## Чего он не обещает

Это тестовая программа для тестового билда.

- Билд может не запуститься или вылететь. Перед игрой сохраните открытую работу в других программах.
- Цифры в окне — замеры автора билда на Ryzen 5 7500F с RTX 4060 в 1080p. На другом компьютере будет иначе; 30 настоящих кадров в секунду на RTX 4060 получить не удалось.
- Exe не подписан сертификатом. Windows SmartScreen может предупредить о неизвестном издателе, а антивирусы с машинным обучением — пометить свежую сборку. Сверяйте SHA-256 файла со страницей выпуска.

## Что нужно

- Windows 10 или 11, 64-бит, с WebView2 (в Windows 11 он есть).
- Ваша собственная копия игры (папка с `game_scarlett_master.exe`).
- Видеокарта NVIDIA с 8 ГБ видеопамяти и около 24 ГБ свободной оперативной памяти — под это настроен билд.

## Как пользоваться

1. Скачайте `LinkoArts-Launcher.exe` со страницы [выпусков](https://github.com/linkoovosh/LA-Port/releases) — он лежит в выпуске с названием «LinkoArts Launcher» (метка `launcher-v…`) — и запустите. Установка не нужна.
2. Прочитайте уведомление и согласитесь с ним.
3. Нажмите **Установить** — билд скачается (около 7 МБ).
4. Нажмите **Настроить** и укажите папку с файлами игры (или «Найти»).
5. Если нужен DLSS — «Настройки → DLSS и генерация кадров → Получить файлы NVIDIA».
6. Нажмите **Играть**. Перед первым запуском несколько минут готовятся шейдеры.

## Где что лежит

| Папка | Что в ней |
| --- | --- |
| `%LOCALAPPDATA%\LinkoArts-Launcher` | Билд (`repos`), прежний билд (`previous`), журналы (`logs`), фоновые картинки. Папку можно сменить в настройках. |
| `%APPDATA%\LinkoArts-Launcher\settings.json` | Настройки запускателя |
| `%LOCALAPPDATA%\VIctory\data-coolfox` | Сохранения (общие со сценариями билда) |
| `%LOCALAPPDATA%\VIctory\cache-victory-nvidia-b2` | Кэш шейдеров (общий со сценариями билда) |
| `%LOCALAPPDATA%\VIctory\nvidia-sdk\Streamline\bin\x64` | Файлы NVIDIA для DLSS |

Обновление, откат и очистка кэша сохранения не трогают.

## Проверка без окна

```powershell
LinkoArts-Launcher.exe --print-launch    # с чем была бы запущена игра: раннер, аргументы, все переменные. Ничего не запускает
LinkoArts-Launcher.exe --install-build   # установить или обновить билд, напечатать журнал
LinkoArts-Launcher.exe --dump-snapshot   # состояние запускателя в JSON
LinkoArts-Launcher.exe --update          # обновить сам запускатель до самого нового выпуска
```

У exe нет консоли, поэтому вывод виден только через конвейер: `.\LinkoArts-Launcher.exe --print-launch | more`.

## Обновления

- **Билд.** Запускатель сам проверяет, вышел ли новый выпуск LinkoArts build, и показывает кнопку «Обновить».
- **Сам запускатель.** При старте он смотрит выпуски этого же репозитория с метками `launcher-v…`. Если есть новее — предлагает обновиться: скачивает новый exe, сверяет его SHA-256 с GitHub, заменяет себя и запускается заново. Прежний exe остаётся рядом как `LinkoArts-Launcher.vilauncher-previous.exe`.

Исходники запускателя лежат в ветке [`launcher`](https://github.com/linkoovosh/LA-Port/tree/launcher) репозитория билда; exe для выпусков собирает GitHub Actions из этой ветки, а не чей-то компьютер.

## Сборка из исходников

Нужны Node.js 22, pnpm 10 и Rust stable с MSVC и средствами сборки C++.

```powershell
pnpm install
pnpm tauri dev                 # запуск с горячей перезагрузкой
pnpm tauri build --no-bundle   # src-tauri\target\release\LinkoArts-Launcher.exe
pnpm ci:check                  # те же проверки, что в CI
```

Окно можно открыть и в обычном браузере с подставным бэкендом: `pnpm dev`, затем `http://localhost:1420/?state=fresh` (`ready`, `update`, `job`, `nonvidia`; `&lang=ru` или `&lang=en`).

## Откуда он взялся

LinkoArts Launcher — форк [VILauncher](https://github.com/dazacode/vilauncher) 1.2.2 команды VIPortLive, сделанный с разрешения его автора. VILauncher, в свою очередь, — форк [Mandyhub](https://github.com/TheGameOnAddict/mandyhub-sinkfinger) от Zettrox. VILauncher умеет вести много проектов сообщества; здесь он урезан до одного билда и дополнен его режимами. Что именно изменено — в [CHANGES.md](CHANGES.md).

## Благодарности и лицензии

Билд и лаунчер стоят на работе этих людей:

- [VODKA](https://github.com/skuza-oss/vodka) — skuza: основа билда, GPL-3.0-or-later
- [larp (LarpCity)](https://github.com/larpcity/larp) — LarpCity: основа, из которой выросла VODKA, GPL-3.0-or-later
- [VIctory](https://github.com/Marvisak/VIctory) — Marvisak и участники; VIctory-NVIDIA — trustno1-coder
- [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) — outcome: поддержка широких экранов, MIT

Моды, которые ставит лаунчер, — их авторов. Лаунчер берёт их с GitHub авторов, под их лицензиями. Файлы лицензий и уведомлений каждого мода (LICENSE, NOTICE, THIRD_PARTY…) ставятся вместе с ним, в `mods\licenses\<мод>\` билда. Если в архиве мода их нет, берётся LICENSE из репозитория автора на теге выпуска.

| Мод | Автор | Лицензия |
|---|---|---|
| [Kerosene Multi](https://github.com/Satanas1275/Kerosene-multiplayer) | Satanas1275 | CC BY-NC-SA 4.0 (только некоммерческое использование) |
| [Kerosene](https://github.com/ACDevkit/Kerosene) | ACDevkit | MIT |
| [VISE](https://github.com/letilav0/VISE) | letilav0 | MIT |
| [Modmee Character Editor](https://github.com/Modmee/modmee-character-editor) | Modmee | GPL-3.0 |
| [Protagonist Swap](https://github.com/Sweet-Victory/protagonist-swap-mod) | Sweet-Victory | GPL-3.0 |
| [ViceMon](https://github.com/PEVsufferer/ViceMon) | PEVsufferer | GPL-3.0; внутри Dear ImGui (MIT) |
| [Menyoo DX12](https://github.com/joeplenty/menyoo-dx12) | joeplenty | MIT |
| [Meritline](https://github.com/iamdopamine/Meritline) | iamdopamine | MIT |

Лаунчер:

- VILauncher — команда VIPortLive; редизайн — ellion369; порт на macOS — Dolo22; поддержка Linux — karrot0
- Mandyhub — Zettrox и участники; выбор сохранений, контрольные точки и отслеживание сборок — TheGameOnAddict
- Русский перевод VILauncher — Le-Maxime
- Шрифты: Inter и Schibsted Grotesk (SIL Open Font License), Yellowtail (Apache License 2.0), через Fontsource

## Лицензия

GPL-3.0-or-later, см. [LICENSE](LICENSE). Сторонние компоненты остаются под своими лицензиями.

---

## In English

LinkoArts Launcher installs, updates and starts [LinkoArts build](https://github.com/linkoovosh/LA-Port), a runner for a game you already own, and can keep other builds you add yourself (from a Git link or a ZIP). It downloads the build's ZIP from its GitHub releases, checks it against the size and SHA-256 GitHub gives, and starts the game with **your own copy of the game files** in the mode you choose (DLSS, frame generation, fewer shadows, a frame cap). Nothing is compiled on your PC. The window speaks Russian and English.

**No game is included**, and none is downloaded. The build is test software: it can crash, and the frame rates shown are its author's measurements on one PC. The exe is not code-signed; compare its SHA-256 with the release page.

It is a fork of [VILauncher](https://github.com/dazacode/vilauncher) 1.2.2 by the VIPortLive team, made with its author's permission, which is itself a fork of [Mandyhub](https://github.com/TheGameOnAddict/mandyhub-sinkfinger) by Zettrox. What was changed is listed in [CHANGES.md](CHANGES.md). Licence: GPL-3.0-or-later. Legal notice: [LEGAL.md](LEGAL.md).

**Thanks and licences.** The build stands on [VODKA](https://github.com/skuza-oss/vodka) by skuza (GPL-3.0-or-later), a fork of [larp (LarpCity)](https://github.com/larpcity/larp), which grew from [VIctory](https://github.com/Marvisak/VIctory) by Marvisak; [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) by outcome (MIT). The mods the launcher installs are their authors' and come from their GitHub under their licences: Kerosene Multi by Satanas1275 (CC BY-NC-SA 4.0), Kerosene by ACDevkit (MIT), VISE by letilav0 (MIT), Modmee Character Editor by Modmee (GPL-3.0), Protagonist Swap by Sweet-Victory (GPL-3.0), ViceMon by PEVsufferer (GPL-3.0, with Dear ImGui, MIT), Menyoo DX12 by joeplenty (MIT), Meritline by iamdopamine (MIT). Each mod's licence and notice files are installed with it, in the build's `mods\licenses\<mod>\`.
