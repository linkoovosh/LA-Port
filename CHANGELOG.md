# Changelog

The release notes for each tag are taken from the section for that version.

LinkoArts Launcher starts from VILauncher 1.2.2. VILauncher's own history is in
[its changelog](https://github.com/dazacode/vilauncher/blob/main/CHANGELOG.md); what was changed
from it is in [CHANGES.md](CHANGES.md).

## 0.8.28

- **Нитро — теперь одно, в онлайн-моде, и в одиночной игре, и на серверах.** Скрипт VISE `linkoarts_nitro.luau` из 0.8.25 больше не ставится, лаунчер убирает его из билда при каждом запуске (иначе на одной машине работали бы два нитро). Нитро делает онлайн-мод (Kerosene Multi): держите **Левый Shift** за рулём, на земле и быстрее 20 км/ч — машина разгоняется, из выхлопа пламя, которое видят и другие игроки; шкала «НИТРО» над миникартой пустеет и снова наполняется, когда отпустите; 5 секунд без перерыва — перегрев. В одиночной игре и в лобби нитро есть на любой машине (уровень 2), на РП-сервере — только на своей машине с тюнингом из автомастерской (уровни 1–3). В «Раскладке» нитро включается и выключается, а клавиша меняется (как и всё на странице — после «Сохранить») (её пишут в `mods\Multi\settings.ini`: `nitro`, `nitro_key`); E запрещена. Нужен включённый Kerosene Multi, VISE для нитро больше не нужен.
## 0.8.27

- **Импорт настроек F10 переносит в игру всё, что в файле, во всех режимах.** Лаунчер теперь пишет каждую настройку так, как её пишет и читает сам билд, а проверяет это тест, в котором файлы лаунчера читает код самого билда (0.48.31): 115 настроек, 22 строки меню и 45 клавиш управления, все доходят. Что было сломано:
  - **Клавиши своей раскладки с двумя кнопками** (`cover = Q, MOUSE3`, `enter_vehicle = F, E` — так их пишет экспорт F10) пропускались как «значение, которое билд не принимает». Теперь берутся, имена клавиш записываются так, как их называет билд.
  - **Клавиша под старым именем** (`moveup`, `a`, `lb`…) оставалась в `controls.ini` и перекрывала новую: билд читает старое имя первым. Теперь старые имена убираются, как это делает F10.
  - **Раскладка с выбором Classic PC и своими клавишами** записывалась без остальных клавиш Classic PC — в игре недостающие брались из Modern PC. Теперь сначала пишется вся Classic PC, потом свои клавиши, и раскладка становится «Своей», как при импорте в F10.
  - **Настройка, записанная в `settings.ini` дважды** (руками или старыми версиями), менялась в первой строке, а билд читает последнюю. Теперь меняется та, что читает билд, а лишние убираются.
  - **Строки меню** (`style`, `prompts`, `panel_scale`…) записывались как в файле, в любом регистре и с любым значением, а билд принимает только точное. Теперь значение проверяется и пишется так, как его пишет F10; своё значение билда — без строки.
  - **Чувствительность мыши, инверсия, выравнивание камеры в машине** пишутся в виде, который читает билд (`1.50`, `1`/`0`, `auto`).
  - **Числа вместо названий** (`texture_detail = 1`, `upscaler_mode = 0.58`) берутся по числам самого билда, как в F10.
- **Импорт во время игры (билд 0.48.33 и новее) говорит, что применится только при следующем запуске:** разрешение, качество со сбросом кадра, часть строк меню, выравнивание камеры в машине. Остальное игра берёт сразу. Как договорено с билдом 0.48.33: смена «тонированных теней» на ходу роняла игру (вылет `+0x7b5799`), поэтому они и ещё 12 непроверенных настроек применяются при следующем запуске, а непроверенные настройки в составе импорта — тоже при следующем запуске. Если файл меняет одну непроверенную настройку, которую игра возьмёт сразу, окно называет её и советует импортировать при закрытой игре.
- **MVFG выше 2x на RTX 20 и 30 — предупреждение.** На этих картах генерация кадров выше 2x приводила к потере видеокарты (RTX 3070 на 3x и 4x — за несколько минут). Окно импорта и список «Настройки игры (меню F10)» предупреждают об этом, а «Применить рекомендуемое» ставит таким картам 2x вместо 3x.
- **Ключи, которых нет в этом билде, больше не теряются.** Настройка из более нового билда сохраняется в файлах F10 как есть (более новый билд её прочтёт), а сам импортированный файл кладётся рядом как `linkoarts-last-import.ini`. Окно импорта говорит, какие ключи так сохранены.
- **Экспорт из лаунчера — как экспорт F10:** кроме настроек в файл теперь попадают меню (`[menu]`) и раскладка (`[controls]`, у своей раскладки — каждая клавиша). Раньше экспорт лаунчера терял меню и управление.
- **Окно импорта говорит, что ещё решает при запуске:** ваши строки в «Ваших параметрах», MFG Unlocker в «Настройках», а для переключателя мыши — способ игры (при «мышь и клавиатура» он не читается).
- **Настройки F10 синхронизируются с игрой сразу, во всех режимах.** Лаунчер следит за `settings.ini`, `menu_style.ini` и `controls.ini` одиночки, онлайна (`<папка данных>-online`) и РП (`-rp`). Изменённое в игре (F10 → «Применить») за полсекунды попадает в остальные папки и в окна лаунчера: «Настройки игры (меню F10)», «Готовые наборы», «Раскладку». Перезапускать лаунчер не нужно, вверху коротко видно «Синхронизировано с игрой ✓». Раньше (0.8.20) папка режима получала настройки только перед запуском, а отдавала обратно при выходе из игры.
- **Правка в лаунчере во время игры доходит до игры.** Билд 0.48.33 и новее сам перечитывает файлы F10 во время игры и применяет то, что умеет применить на лету. Лаунчер пишет файлы атомарно (новый файл, затем замена), так что игра никогда не читает половину файла. Файл, который совпадает с остальными, никуда не переписывается, поэтому лаунчер и игра не перетирают друг друга по кругу. Со старым билдом лаунчер, как и раньше, просит сначала закрыть игру: такой билд записал бы свои настройки поверх.
- **Новый профиль сохранений помнит импорт:** список импортированных настроек переносится вместе с `settings.ini`, и таблица билда не ставит свои значения поверх импортированных `default`.
- FSR вместо DLSS (AMD, Intel) больше не снимает `upscaler = off`, если его поставил импорт.
- Переключатели старого меню F1 (билды до larp), оставшиеся в его файле, больше не закрепляют настройки F10 при запуске.

## 0.8.26

- **Лаунчер больше не сбрасывает вашу раскладку клавиш.** С 0.7.7 при первом запуске каждого нового билда своя раскладка в `controls.ini` возвращалась к Classic PC (старый файл оставался рядом как `controls.<билд>.bak.ini`), и появлялось окно «Клавиши возвращены к раскладке Classic PC». Теперь лаунчер файл управления не трогает, окна нет. Если в старой раскладке перепутаны прыжок и удар (Space бил, Shift прыгал), билд сам исправляет только эту пару и один раз коротко говорит об этом в игре; раскладку, которую вы вернули себе из `.bak.ini`, он не трогает. Сохранённые `controls.<билд>.bak.ini` остаются, где были.
- **«Вернуть мою раскладку».** Внизу страницы «Раскладка» — «Копии вашей раскладки»: те, что снял прежний лаунчер при обновлении (с номером билда), и те, что делаются теперь перед каждой записью, с датой. Кнопка «Вернуть» ставит выбранную копию на место; раскладка, которая была перед этим, тоже сохраняется копией.
- **«Сохранить» и «Отменить изменения».** Изменения на странице «Раскладка» (клавиши игры, модов и нитро, выбор Classic PC или Modern PC) сначала только показываются и ничего не записывают. «Сохранить» записывает их, а перед этим сохраняет копию прежней раскладки; «Отменить изменения» возвращает всё как было. Копия делается и перед выбором Classic PC или Modern PC в настройках, и перед импортом настроек. Хранятся 20 последних копий; копии, снятые прежним лаунчером, не удаляются.
- **Обновление билда раскладку не меняет.** Лаунчер дописывает в `controls.ini` только недостающие строки настроек (например, выравнивание камеры в машине) и не меняет ни одной вашей строки.

## 0.8.25

- **Новая страница «Раскладка».** Все клавиши в одном месте: управление игры (то же, что F10 → Управление, файл `controls.ini`), клавиши Kerosene (меню F5, призрак, noclip, вид от первого лица, режим записи) и онлайн-мода (строка статуса F3, список игроков), свои клавиши билда (F5–F10, Home — меню игрока, T — чат), меню VISE (F4), редактор Modmee (F2), «Зажмите E» у мест на РП и клавиши скриптов VISE, если они лежат в билде. Клавиши игры, Kerosene, онлайн-мода и нитро меняются кнопкой «Изменить» и нажатием нужной клавиши; изменённая клавиша игры делает раскладку своей, как в F10, а Classic PC и Modern PC возвращают раскладку целиком. Изменения вступают в силу при следующем запуске игры.
- **«Раскладка» показывает клавиши, занятые дважды.** Если одна клавиша делает два дела одновременно, вверху страницы видно, какие и где (одиночная игра, онлайн, РП). Например, в Classic PC клавиша E — «сесть в машину и выйти», а на РП-сервере та же E — «Зажмите E» у места, в одиночной игре — ещё и «Horn Boost (Hold E)» меню VISE.
- **Нитро в одиночной игре.** Почему оно не работало: нитро было только в меню VISE (F4 → транспорт → «Horn Boost (Hold E)», по умолчанию выключено) и в примере VISE `vehicle_sandbox.luau`, который сам не запускается. Оба вешают нитро на E, а в Classic PC клавиша E за рулём высаживает из машины. На наших серверах меню VISE и все его скрипты убираются, поэтому там нитро не было вовсе. Теперь лаунчер сам ставит скрипт нитро VISE (`linkoarts_nitro.luau`) в одиночную игру: зажмите X за рулём, и машина ускоряется, пока не опустеет шкала; отпустите — шкала снова заполняется. X в Classic PC — ещё и газ за рулём, так что газ и нитро идут вместе. Клавишу можно сменить, а нитро выключить в «Раскладке». Нужен включённый VISE. На серверах нитро нет: на РП-сервере оно станет тюнингом, который покупают там (это сделают сервер и мод).
- **Если Windows 11 блокирует игру «Интеллектуальным управлением приложениями», лаунчер говорит, что делать.** При ошибке запуска `os error 4551` (и `1260`) вместо общего окна «Windows не запустила программу игры» теперь своё: Smart App Control блокирует неподписанные программы; путь «Безопасность Windows → Управление приложениями и браузером → Интеллектуальное управление приложениями → Выкл.» и кнопка, которая открывает этот раздел. Окно предупреждает, что включить эту защиту обратно Windows позволит только переустановкой. Отчёт о вылете в этом случае не отправляется и не предлагается.

## 0.8.24

- **Перед запуском в онлайн и РП больше не спрашивается, с какого сохранения начать.** У онлайна и РП свои папки, а этот выбор («Продолжить», «Начать заново», копия) касается только одиночной игры. Теперь такой запуск сразу продолжает игру, а одиночные сохранения не трогаются. В одиночной игре вопрос остаётся.

## 0.8.23

- **В одиночной игре снова есть меню Home и смена Джейсона и Люсии.** Онлайн-мод версии linkoarts.19 и новее теперь ставится и в одиночную игру, если он включён: там он работает в своём одиночном режиме, без сети, лобби и онлайн-команд F10, только ради смены персонажа. Лаунчер сообщает моду об одиночной игре пустым профилем сохранений (`VICTORY_SAVES_PROFILE=`). Мод старше .19 в одиночную игру, как и с 0.8.17, не ставится.

## 0.8.22

- **Игра, закрытая снаружи, — не вылет.** Если игру закрыли через диспетчер задач, другой программой или окном Windows «программа не отвечает» (коды 0xCFFFFFFF, 0xFFFFFFFF и 1 без ошибки самой сборки), лаунчер считает, что игра закрыта: окна вылета и отчёта о вылете нет. Отчёт о сессии отправляется как обычно (с согласия игрока), в нём сказано, что игру закрыли снаружи. Если в журнале есть настоящая причина (потеря видеокарты, исключение), это по-прежнему вылет.

## 0.8.21

- **Облики из онлайн-меню:** для Modmee 0.35.2 лаунчер сам скачивает сборку LinkoArts его ядра (`modmee_core.dll`: родной Modmee плюс вход «надеть облик» для онлайн-мода) и ставит её вместо родной, проверив SHA-256; рядом кладётся NOTICE. Если Modmee другой версии, остаётся родное ядро, и облики из меню тогда не надеваются; в журнале об этом есть строка. Сборка под GPL-3.0, как Modmee; исходники — патч к 744dc73 в выпуске `modmee-linkoarts-0.35.2-1`.

## 0.8.20

- **Онлайн и РП играют из своих папок данных — персонаж не переносится в одиночную игру.** Онлайн запускается с папкой `<папка данных>-online`, РП — с `<папка данных>-rp`: у каждого свои сохранения, хранилище (storage) и достижения. Одиночная игра — в прежней папке. Настройки F10 и кнопки общие: перед запуском в онлайн или РП они берутся из одиночной папки, а изменённое в F10 возвращается туда после игры. Кэш шейдеров общий.
- Онлайн- и РП-сохранения из прежнего места один раз переносятся в новые папки, после копии.
- **Копии и «Восстановить сохранения из копии» охватывают все три папки:** сохранения, хранилище и настройки F10 одиночной игры, онлайна и РП. Копии из 0.8.19 тоже восстанавливаются, каждая часть — на своё место.

## 0.8.19

- **Онлайн и РП больше не трогают сохранения одиночной игры.** Любой запуск в онлайн играет на своих сохранениях: РП — на сохранениях РП, остальные серверы (официальный, ROCKNITE, сервер без аккаунтов, свой сервер) — на онлайн-сохранениях. Сохранения одиночной игры получает только одиночная игра. Настройки F10 и кэш шейдеров остаются общими.
- **Копии сохранений делаются сами:** перед каждым запуском в онлайн и РП и раз в день лаунчер копирует сохранения игры (одиночные, онлайн и РП) в `backups\saves\<дата-время>`. Хранятся последние 10 копий.
- **Вкладка «Сохранения» — «Восстановить сохранения из копии»:** список копий с датой и причиной; при восстановлении текущие сохранения сначала копируются, так что его можно отменить.

## 0.8.18

- **Запись данных о сбое видеокарты больше не снимается случайным коротким запуском.** После потери видеокарты следующий запуск записывает, где она остановилась; теперь эту запись снимает только игра, которая дошла до мира без сбоя, а не запуск, остановленный или закрытый сразу.

## 0.8.17

- **Одиночная игра без онлайн-мода:** он больше не тормозит одиночку. В одиночной игре (онлайн выключен или выбрана «Одиночная игра») онлайн-мод на этот запуск не ставится в сборку; его настройки остаются, и при запуске в онлайн он возвращается сам. Остальные моды — как раньше.
- **На RTX 50 со старым драйвером лаунчер предупредит и даст ссылку на новый.** Если драйвер NVIDIA старше 621, перед «Играть» (один раз за запуск лаунчера) и в окне вылета при зависании видеокарты (0x887A0006) — совет обновить драйвер до 621.47 или новее, с кнопкой «Скачать драйвер».

## 0.8.16

- **Убраны рывки, которые давал щадящий режим для кэша шейдеров 512 МБ.** Лаунчер больше не запускает игру без удержания уже нарисованных конвейеров; вопрос, не поднять ли кэш шейдеров, при «Играть» остался.
- **Обновление сборки не падает с «Отказано в доступе».** Если старую сборку ещё держит программа (только что закрытая игра, антивирус, окно папки), лаунчер подождёт до ~20 секунд; если не отпустит — скажет, какие файлы заняты и что сделать, а установленная сборка останется как была.

## 0.8.15

- **Новый игрок: скачал лаунчер — всё ставится само.** Билд, моды для онлайна (Kerosene, Kerosene Multi, Modmee, VISE), онлайн на официальном сервере, РП-пак и файлы видеокарты (NVIDIA DLSS или AMD FSR) ставятся сами, без «Играть». Игроку нужно только указать папку игры, если лаунчер не нашёл её сам.
- **Экран первого запуска с прогрессом:** каждый шаг с тем, где он сейчас, и подсказка про MurCHAT для покупок за токены и РП (для обычного онлайна он не нужен).
- Мод, который игрок выключил или удалил сам, лаунчер больше сам не включает.
- «Готово к онлайну и РП» теперь значит, что и РП-пак уже скачан: выбор РП не ждёт загрузки.

## 0.8.14

- **Всё для онлайна и РП готовится само.** Лаунчер сам готовит всё для онлайна и РП при запуске и раз в 30 минут: новый билд, моды, РП-пак, файлы NVIDIA/AMD FSR. В боковой панели — строка «Готово к онлайну и РП» (или что сейчас обновляется, или что не скачалось, с кнопкой «Повторить»). После нового билда там же сказано, что первый запуск соберёт шейдеры.
- **Кэш шейдеров можно поднять сразу при запуске** лаунчера, не дожидаясь «Играть».
- Пока игра запущена — ничего не трогает: обновит после её закрытия.

## 0.8.13

- **ViceMon больше не роняет игру при запуске.** Если игра теряет видеокарту при запуске с ViceMon, лаунчер сам выключает ViceMon и говорит об этом в окне вылета; включить обратно — «Моды». Если без ViceMon игра падает так же, окно подскажет, что причина в другом (кэш шейдеров, таймаут видеокарты, драйвер).

## 0.8.12

- **FSR для видеокарт AMD и Intel.** Лаунчер сам скачивает файлы AMD FSR с GitHub AMD (около 83 МБ, с проверкой). На картах AMD и Intel апскейл и генерация кадров теперь работают через FSR; на любой карте FSR можно выбрать в F10. Файлы и их состояние — в «Настройки» → «Апскейл» и в боковой панели.
- **Импорт настроек F10 переносит всё.** Все параметры файла, а также меню и управление попадают в игру и больше не сбрасываются при «Играть». Чтобы снова включить наборы лаунчера, выберите готовый набор на вкладке «Режим».
- Щадящий режим для кэша шейдеров NVIDIA больше не включается, если кэш уже поднят до 1 или 2 ГБ.
- **Понятный совет при повреждённых файлах игры.** Если игра вылетает на испорченных архивах .rpf или главный файл игры пустой (OneDrive, антивирус), окно вылета прямо говорит, что делать, и открывает «Файлы игры».

## 0.8.11

- **Исправлен вход на наши серверы с VISE.** Меню VISE (`vise-menu.asi`) на наших серверах теперь отключается всегда, даже если VISE ставили вручную, и сервер больше не отказывает во входе. В одиночной игре меню возвращается.
- **Наши серверы в списке F10 — только при запуске на них.** Если игра запущена в одиночке или на другом сервере, на официальный и РП-сервер заходите через «Где играть?» в лаунчере: там он сам готовит игру к нашим серверам.
- Вход не ломается, если обновление мода перед запуском не удалось.

## 0.8.10

- **РП-сервер LinkoArts.** В «Где играть?» и на странице «Онлайн» появился второй наш сервер — ролевой: паспорт и правила РП. Персонаж там свой: сохранения отдельно от официального сервера и одиночной игры. При выборе сервера лаунчер скачивает его РП-пак (проверяет подпись LinkoArts, размер и контрольную сумму) до запуска игры.
- **На наших серверах — только разрешённые моды.** Остальные моды на время игры там выключаются, консоль ViceHook закрыта, а программы, положенные в билд вручную, перед входом откладываются в сторону и возвращаются в одиночной игре. VISE на наших серверах ставится без своего меню и Luau-скриптов. В одиночной игре всё как было.
- **Modmee на русском, со списком людей и ползунками.** Редактор персонажа полностью переведён (если у вас свой перевод — он не трогается), в «Any person» снова есть все модели, ползунки на месте. Клавиша редактора — F2.
- **Мод больше не откатывается на старую версию.** Лаунчер выбирал «новейший» выпуск мода по порядку в списке GitHub и перед каждым «Играть» ставил онлайн-мод linkoarts.9 вместо более нового. Теперь новейшим считается выпуск с наибольшим номером версии — для всех модов и для билда.
- **Импорт и экспорт настроек F10.** На вкладке «Режим» можно загрузить файл настроек F10 (лаунчер покажет, что изменится) и сохранить свои настройки в такой же файл, чтобы поделиться.
- **Кэш шейдеров NVIDIA.** Если кэш остался на 512 МБ, лаунчер спрашивает про него при каждом «Играть», пока вы дважды не откажетесь. После двух отказов игра запускается с меньшим числом постоянно загруженных шейдеров — проверяем, станет ли меньше вылетов «видеокарта отвалилась». Ответ и итог пишутся в отчёт о вылете.
- **Переменная в аргументах запуска больше не мешает старту.** Если вписать `LARP_…=1` в аргументы вместо «Ваших параметров», лаунчер сам перенесёт её в переменные и напишет об этом в журнале.
- **Зимнее оформление.** С 1 декабря по 14 января — снег, гирлянда и ёлка (можно оставить или вернуть прежнюю тему; «Настройки» → «Внешний вид»). Пока идёт игра, снег и огоньки стоят и не отнимают кадры.

## 0.8.9

- **«Что нового?» у LinkoArts build снова показывает изменения.** Вместо «Установленный коммит отсутствует…» — описания всех выпусков между вашей версией и новой (новые сверху, по-русски), из текстов выпусков на GitHub. Без сети — сохранённый список или номер новой сборки из зеркала MurCHAT.

## 0.8.8

- **Номер сборки больше не обрезается.** В «Вышла новая сборка» и «Восстановить» вместо v0.48.16 (и 0.48.10–0.48.15) показывалось «v0.48.1»: номер обрезался до 7 знаков, как хэш коммита. Теперь до 7 знаков сокращаются только хэши, номера выпусков показываются целиком.

## 0.8.7

- **VIctory-NVIDIA убран из лаунчера полностью.** В списке билдов остался только LinkoArts build. Если VIctory-NVIDIA был установлен, лаунчер один раз удаляет его папки (исходники, сборку, прежний билд, его сохранения, кэш и журналы) и записи о нём в настройках. Сохранения и кэш шейдеров LinkoArts build не трогаются.

## 0.8.6

- **«Windows не запустила программу игры».** Если игра не стартовала вовсе (карантин антивируса, «Интеллектуальное управление приложениями» Windows 11, нет доступа), окно вылета теперь называет причину, которую дала Windows, и подсказывает, что сделать. Раньше отчёт был пустым.
- В отчётах о вылете строка «Итог» больше не содержит путей к папкам игрока.
- Билд 0.48.15: исправлен вылет `+0x4aad563` при поиске машин рядом.

## 0.8.5

- **Вылет при запуске через Steam с модом VISE назван прямо.** Если лаунчер запущен из Steam, оверлей Steam и VISE перехватывают вывод кадра друг у друга по кругу, и игра вылетает в первые секунды (переполнение стека). Окно вылета теперь говорит об этом и даёт три способа: выключить оверлей Steam для лаунчера, запускать лаунчер не из Steam или выключить VISE (кнопка прямо в окне).

## 0.8.4

- **Клавиши ViceHook переживают обновление сборки.** Если вы выбрали в Kerosene свою клавишу перезагрузки модов или консоли, лаунчер сохраняет её после игры и возвращает, когда обновление сборки заменило папку модов.

## 0.8.3

- **Клавиша Insert больше не перезагружает моды.** Случайное нажатие Insert перезагружало все моды и рвало онлайн, а до онлайн-мода linkoarts.10 после этого игра вылетала. Теперь лаунчер при «Играть» выключает эту клавишу ViceHook (`ViceHook.ini`, `reload_key=none`), если вы не выбрали свою в Kerosene (Settings > Hotkeys > Reload Plugins). Выбранную клавишу лаунчер не трогает.
- Онлайн-мод linkoarts.10: игра не вылетает после перезагрузки модов (например, после смены языка в Kerosene).

## 0.8.2

- **Список версий во вкладке «Изменения» больше не уходит за край окна.** Он открывается туда, где есть место, прокручивается колесом и клавишами, у него виден ползунок. Новые версии сверху, так что последняя (0.48.14) видна сразу. То же для всех выпадающих списков лаунчера.

## 0.8.1

- **Онлайн LinkoArts, этап 2.** Новое окно приветствия (открывается, когда вы уже в мире) с «Далее» и «Изменить внешность?». Новое меню **Home**: транспорт за Mur-токены (машины 5, вертолёты и самолёты 10), телепорт (места 5, метка на карте 15, точка появления бесплатно), покупка игровых $ за токены, игроки, правила, жалоба. Чат на **T**, уведомления справа сверху, админ-панель для администраторов.
- **Прогресс на сервере.** Место, здоровье, оружие и $ сохраняются на сервере, при входе вы там, где вышли. Все новые игроки начинают одинаково: $1000, у дома Джейсона.
- **Свои сохранения в онлайне.** На сервере с аккаунтами игра пишет отдельные сохранения с общим стартом для всех. Одиночные сохранения не меняются; язык, звук и управление переносятся.
- **Страница «Онлайн».** Сервер и сколько людей играет, ваш баланс токенов, «Пополнить» (с MurCHAT 1.5.3 открывает вкладку «Токены»), цены и «как играть».
- **Вылеты.** Окно вылета называет моды, если видеокарта отвалилась на старте, и даёт выключить ViceMon. Если кэш шейдеров NVIDIA снова сбросился до 512 МБ, лаунчер ещё раз предложит поднять его до 2048 МБ.
- В игре теперь одна копия ViceHook: мост VISE больше не ставится рядом.
- Онлайн-мод linkoarts.9 (лаунчер обновит его сам при «Играть»), билд 0.48.12.

## 0.8.0

- **Онлайн LinkoArts (тест): полноценный сервер на 50 человек.** Наш сервер на MurCHAT заменён новым. При входе приветствие с текстом и правилами сервера, вход по нику и паролю (по желанию: без аккаунта тоже можно, но персонаж не сохранится), меню игрока на **Home**: персонаж с предпросмотром, магазин, игроки онлайн, правила, «Пожаловаться», настройки, выход с сервера. Пока вы на сервере, слева внизу видно «Home — меню».
- **Редактор персонажа Modmee теперь на F2** (Home занят меню сервера).
- **Пассажир:** F у машины другого игрока сажает на свободное пассажирское место, и все видят вас в его машине.
- **F5 на сервере:** Kerosene теперь ставится из LinkoArts-сборки (тот же Kerosene 0.11.1 от ACDevkit, MIT). На сервере LinkoArts выключено то, что даёт преимущество (бессмертие, телепорт, полёт, оружие, спавн, розыск), меню на языке билда (русский по умолчанию). В одиночной игре всё как раньше.
- На наш сервер пускает только онлайн-мод linkoarts.8 и новее: лаунчер обновит его сам при «Играть». Со старым модом можно играть на своём сервере и серверах друзей.
- Билд 0.48.11.

## 0.7.16

- **Моды обновляются сами при каждом «Играть».** Перед запуском лаунчер сверяет включённые моды с последними версиями (GitHub, а если он не открывается — зеркало MurCHAT) и ставит новые. Так у всех в лобби одна и та же версия онлайн-мода. Если проверить не удалось, игра запускается с тем, что уже стоит; в журнале запуска видно, что обновилось.
- **Свой сервер пускает только свежий онлайн-мод.** Сервер, который запускает хост из лаунчера, не пускает игроков со старой версией онлайн-мода (начиная с linkoarts.6). Такой игрок видит в F10: «Онлайн-мод устарел: перезапустите игру через LinkoArts Launcher».
- **Журнал модов в отчётах.** К отчётам о вылете и сессии (если вы согласились их отправлять) добавляется выжимка из `mods\ViceHook.log`: версии модов, подключение к лобби, задержки онлайн-мода, ошибки. Ники игроков в ней заменены на «player N».

## 0.7.15

- **Series X теперь можно выбрать в F10.** Лаунчер запускал игру с флагом `--console series-s`, и из-за этого строка «Консоль» в F10 была серой («Задано флагом --console»), так что переключиться на Series X не получалось. Теперь консоль по умолчанию (Series S) записывается в выбор меню F10, а флаг не передаётся. Строка «Консоль» снова переключается и применяется при следующем запуске. Если консоль указана в «Параметрах запуска», главным остаётся этот флаг.

## 0.7.14

- **Онлайн LinkoArts.** Если включён онлайн, по кнопке «Играть» открывается окно «Где играть?». В нём наш сервер LinkoArts на сервере MurCHAT (до 30 игроков, всегда включён), ваш собственный сервер, серверы друзей по адресу, общие серверы и кнопка «Одиночная игра».
- **Свой сервер на 30 человек.** На вкладке онлайна на странице «Моды» сервер запускается прямо из лаунчера, игру хосту запускать не нужно. Лаунчер покажет код и адрес, по которым заходят друзья. Каждое событие сервера (вход, выход, кто ведёт мир, убийства) пишется в журнал.
- **Свой персонаж у каждого.** При входе на сервер лаунчер включает редактор Modmee (Home в игре). Другие игроки видят вашу одежду, фигуру, рост и форму лица (голова, глаза, уши, шея).
- **Урон между игроками и сообщения «кто кого убил».** Отключается строкой `pvp=0` в `Multi\settings.ini`.
- **F10 → «Онлайн».** Отдельная вкладка: лобби, игроки, открытые лобби, друзья MurCHAT и смена сервера прямо из игры.
- Билд 0.48.3: мышь и клавиатура захватываются сразу; на мониторе 60 Гц генерация кадров больше не опускает игру до 15 кадров; ещё два исправления для видеокарт AMD.
- Про видеокарты Intel Arc A-серии теперь честно написано, что они не подходят (нет SV_Barycentrics).

## 0.7.13

- **Все моды с PortWatch на странице «Моды».** 74 мода с portwatch-vi.xyz (кроме лаунчеров) карточками с картинкой автора, звёздами, разделом, лицензией, версией и тем, на чём их проверили тестеры. Есть поиск, разделы («Меню», «Мультиплеер», «Развлечения» и другие) и сортировка «Популярные» / «Сегодня». Список обновляется сам раз в 3 часа; без интернета показан последний скачанный.
- Мод с релизом, в котором есть `.asi` (или архив с `.asi` / `.dll`), ставится одной кнопкой в папку модов билда, включается, обновляется и удаляется как наши. Такие моды помечены «LinkoArts не проверял»: они могут не заработать на нашем билде или конфликтовать с другими — тогда выключите их.
- У наших проверенных модов тоже появились картинки.

## 0.7.12

- Проверка обновлений лаунчера переехала из настроек в боковое меню, над «Поддержать на Boosty». Под ней видно версию лаунчера и результат проверки, а после нажатия появляется ответ: «У вас последняя версия» или что не удалось проверить. Если новую версию отложили кнопкой «Позже», эта строка предлагает обновиться.
- Билд 0.48.2: на видеокартах AMD Radeon включены исправления larp от сброса видеокарты в первые минуты игры.

## 0.7.11

- После вылета «Сбросилась видеокарта», если билд сообщил, что Windows сбросила её по короткому таймауту (2 секунды), в окне вылета появляется кнопка «Поднять таймаут видеокарты до 10 с». Тяжёлый кадр, например в катсцене или при сборке шейдеров, больше не будет обрывать игру. Windows спросит права администратора, работать начнёт после перезагрузки ПК. Таймаут только поднимается, вернуть как было: `LinkoArts-VI.exe tdr --reset` от администратора.

## 0.7.10

### Fixed
- **A new build's first start no longer ends at the game's own watchdog.** Until a start of the build has reached the world on this PC, its shaders are still being built (25 minutes to more than an hour), and the game's 30-second watchdog took a long pipeline build for a hang (`watchdog_start`, a player's RTX 5080 of 12 Dec on 0.47). The launcher now turns that watchdog off (`LARP_TITLE_WATCHDOG=0`) until a start of the build has shown the world with no pipeline left to make.
- **Damaged game files are named after fewer bad reads.** Three reads of the game's packed files rejected as damaged before a crash now name the game files (it was five): a player's two crashes of 12 Dec each had four and were shown as unknown.

### Added
- **A crash report carries the game's own crash log.** When the game's crash handler wrote its log (the game's state, memory pools and streaming at the crash), the report to the developer takes it, without the console and session identifiers. Crashes such as `0xcfffffff` and the start crash `+0x1dac734` leave nothing else to go on.

## 0.7.9

### Added
- **Disk space shows the graphics drivers' shader caches and the page file.** Settings, Disk space: the size of NVIDIA's DXCache, AMD's DxCache and Direct3D's D3DSCache (each shader build of the game adds 2-8 GB to them; 43 GB on one PC) with a button that empties them, and the size of the page file on the system drive, which Windows grows by tens of GB while shaders are built. Players of 12 Dec lost 100 GB and found nothing in the launcher's own folders.

### Fixed
- **The console chosen in the game's F10 menu is used.** The build's table starts it with `--console series-s`, and a console on the command line wins over the menu's, so a player who chose Series X in F10 still got Series S (a player's question of 12 Dec). The launcher now puts the menu's choice in the table's place; with none chosen the table's stays.

## 0.7.8

### Added
- **A crash after the game's disk went away is named.** Five or more reads failing with ERROR_DEVICE_NOT_CONNECTED (0x800701b1) before a crash: the crash window says the disk went away (an external or USB drive, a sleeping disk, a loose cable) and how to keep it. A player's report of 11 Dec had 52 such reads in a second and was shown as an unknown crash.
- **A game log's speed and warnings span the whole game.** The launcher keeps a start's speed, memory, warning and error lines apart from its 4000-line log (thinned when many), so a long game's log no longer shows only its last hour. A game log of 11 Dec (4 h 28 min) said nothing of its first three hours.
- **A new graphics driver is said at the start, like a new build.** The launcher reads the driver version of the card the game runs on; when it changed since the last start, it says the shaders will be built again (15 to 25 minutes, and a minute or two more on the same screen after the count reaches zero). A player's logs of 11 Dec: the same build, driver 621.24 then 621.47, and the second full build closed after 8 minutes.
- **A crash in an outside program hooked into the game is named.** When the game ends inside a module that is not the build's, Windows' or a graphics driver's (ReShade, an overlay, a recorder), the crash window says so, names the file and tells how to take it out. A player's report of 11 Dec ended in ReShade64.dll and was shown as an unknown crash.

### Fixed
- **A start the game's F1 menu asked for (SAVE AND RESTART) has its play time and frame rate again.** The first start took the play statistics and the restarted one had none, so its game log would say only "session ended".
- **A crash report starts with what the game was started with.** The start's settings, card and mod lines come first (at most 12 KB), the last lines take the rest. A report of 11 Dec (a GPU loss a minute in) held only the loss's own 200 lines, and nothing said which settings or mods were on.
- **A game log and a crash report hold the last start only.** The job's log keeps every start since the launcher opened, and a report of 11 Dec mixed two games (the first one's play time and frame rate in the second one's report). The crash reading also sees only that start now, so a start-time watchdog is told from one in play.
- **Repeated lines in crash reports and game logs are folded again.** The build colours its lines, and with the colour codes in front the time at the start was not found, so the folding of 0.7.4 never happened: a report of 11 Dec (a GPU loss) held 197 lines of one warning. The time is now read with the colours taken out.

## 0.7.7

### Fixed
- **A watchdog stop before the game's first frame has its own advice.** It is not the shaders: in players' logs of 11 Dec the start stood 30 s with mods hooked in (Kerosene, ViceHook) or MFG Unlocker with DLSS frame generation on an RTX 30. The window says to turn those off, and offers VICTORY_TITLE_WATCHDOG=0 to see whether the game reaches its window.
- The first start's notice says the game *may* build its shaders (a count across the top of the menu), as a build that changes none starts at once.
- **Crossed keys from earlier builds are put back.** At the first start of each new LinkoArts build, a key layout of the player's own in `controls.ini` goes back to Classic PC (the mouse and the other options stay); the old file is kept beside it as `controls.<build>.bak.ini`, and the window says so. `controls.ini` names pad buttons, not actions (`jump` is X, the game's melee; `sprint` is A, its jump): files made by hand or carried over crossed them, and lived on through every update (a player of 11 Dec: the punch key jumps).

## 0.7.6

### Added
- **The first start of each build says it builds its shaders**: 15 to 25 minutes at the main menu with the count across the top, not a hang (game logs of 11 Dec: players closed the game after 12 and 42 minutes of it).
- **The build's refusal of a processor too old (0.45 on) is named** in the crash window, with what it lacks and what it needs.
- **Your PC names a processor too old for the builds**: one without AVX2, FMA, BMI1, BMI2 or LZCNT (Intel before the 4th-generation Core, Haswell, 2013), which the game's code uses and the build cannot do in software. A game log of 11 Dec came from an Ivy Bridge Xeon whose start stood still after its hooks.

### Fixed
- **A crash report cuts a line over 2000 characters**, saying how much it left out: one list of thousands of pipelines took all of a report of 11 Dec (a GPU loss), and nothing of the loss was left in it.
- **A game log keeps its end.** Each part has its own share of the 60 KB (start 14, speed 17, warnings 8, key lines 4, last lines 13 KB), at most 40 speed lines of each kind: a log of 11 Dec lost its last 8 minutes and its last lines to a long start and 270 speed lines.
- A crash for streamed memory (`+0x2279daa`) that the title's crash handler followed with a stop of its own (`+0x22106e0`) was read as unknown; it is named now, and the advice says to turn frame generation off on 8 GB cards.

## 0.7.5

### Added
- **Reports and game logs reach the developer without MurCHAT too.** When MurCHAT is not connected (or not installed), a report the player let go is sent straight to the LinkoArts server over HTTPS (`/linkoarts/report`), marked with this install's random id (kept in `murchat\install-id.txt`, never shown) instead of a nick; a network error is tried again every half minute and after a restart. «Delete my reports» deletes those too. The two rows moved to a group of their own on the Mods page, «Reports and logs to the developer», shown whether online is on or not.
- **One yes sends every log from then on.** After a crash (or a game that ended) the launcher asks once, with «Always send» first; that one answer turns on both crash reports and game logs, and nothing is asked again. Each can be turned off on its own on the Mods page. Reports let go while MurCHAT is closed wait in `murchat\pending-reports.json` and go when it is back, also after the launcher was closed.
- **The crash `0x80000003` at `+0x2279daa`, or after refused hand-outs of streamed memory, is named**: the game ran out of the memory the build sets aside for streaming (8 GB cards, busy places, the map and the pause menu); the advice says to take build 0.43 or newer and set F10, Memory limits, Streaming budget back to default, where that room grows by itself. It said «could not tell» before.
- **The game's log after a start that ended without a crash, to the developer through MurCHAT** (Mods → MurCHAT → «Журнал игры разработчику»: ask, always, never; asked after the game until the player picks): the settings and card lines of the start, FPS, frame times and memory spread over the whole game, each warning once, the play time and frame-rate summary, the launch switches, the last lines, and the hardware, without the player's name, folders or keys, at most 60 KB. A start the player ended with Stop (one that hung or never showed its window) sends it too. From these logs the recommended settings for each card are to be made; MurCHAT keeps them as `problem` reports named "session …". A game closed within 5 minutes sends none; at most 2 an hour, and none once 3 reports went in the last hour, so MurCHAT's 5 an hour stay open for a crash; one refused is not tried again.

## 0.7.4

### Added
- **After a start that lost the GPU (`0x887a0005`), the next start records device-removed data** (`LARP_D3D12_DRED=1`, a small CPU cost): if the GPU is lost again, the log and the crash report name the command each list stopped at and the faulting address, which the reports of 11 Dec lacked. A start that ends well takes it off again.

### Fixed
- **A build download that crawls goes to the MurCHAT mirror.** Some providers slow GitHub's files down to a few KB/s without breaking the download off, so it never failed over to the mirror (a player waited half an hour on 10 Dec). After 40 s a download that would take more than 8 minutes in all is moved to the mirror, if the mirror keeps the same file.
- **A crash report keeps what came before the crash.** After a GPU loss the build repeats one warning a hundred times; those repeats filled the 400 lines a report takes, so the reports of 11 Dec held nothing from before the loss. Lines that differ only in their time are now folded into one, with their count.
- The hint above the player's own launch switches still asked for `VICTORY_NAME=value`; it now says `LARP_NAME=value`, as the reference below it does.

## 0.7.3

### Fixed
- **Launch options list only switches LinkoArts build reads.** The reference under the build's own switches still offered the switches of the old bases (`VICTORY_TEXTURE_ROOM_PERCENT`, `VICTORY_VRAM_BUDGET_MB`, `VICTORY_TEXTURE_SOFT_MB` and others), which the build on larp does not read, so players added them and nothing changed. It now lists switches from the build's own reference, by their `LARP_` names: the audio lock against crackle, skipping the intro, fewer shader threads, no tearing, HDR, sharpening and the hang watcher's seconds.

## 0.7.2

### Fixed
- **No "Warm-up failed" for LinkoArts build.** The build (larp) translates its shaders in the game and has no warm-up command, so "Warm up shaders" in the build's menu and "warm up before Play" from an older setting ended in "Warm-up failed". The menu item is gone for LinkoArts build and Play no longer tries it.
- **ViceMon 1.1.0 is installed.** From 1.1.0 ViceMon comes as a ZIP (`ViceMon-v<version>-win64.zip`) with no loose `ViceMon.asi`, so the launcher stayed on 1.0.1. It now takes `ViceMon.asi` out of the ZIP.
- **A mod from the MurCHAT mirror must be the file the launcher takes that mod from.** A mirror list that names a file of another shape (an older one) is not used for that mod.

### Added
- **The MULTI bar can be hidden for good:** F10 > Linkomods > Kerosene Multi > Status line (on or off, kept for the next starts; with Kerosene Multi 1.1.1-linkoarts it is taken at once). F3 still hides and shows it while playing.
- **Players' names above their heads in LinkoArts Online** (Kerosene Multi 1.1.1-linkoarts): each lobby player's name is drawn over their double, smaller and fainter farther away, none past 150 m. F10 > Linkomods > Kerosene Multi > Names above players turns them off.

### Changed
- **Kerosene Multi is run from LinkoArts' own menus.** With Kerosene Multi 1.1.1-linkoarts the lobby, making a private or public lobby, leaving it and the public lobby list are in F10 > Linkomods > Party (the mod's key-1 page and Kerosene's Addons pages are gone); the launcher's hints and the mod's keys in F10 say so.

## 0.7.1

### Added
- **Cards the build cannot run on are named before the download.** The builds need mesh shaders and SV_Barycentrics (Shader Model 6.6), which NVIDIA cards before Turing (GTX 10 and older, GT, Pascal Quadro), AMD before RDNA 2 (RX 400 and 500, RX 5000, Vega, Radeon VII) and Intel's integrated graphics do not have (larp stops at the start with "unsupported GPU", exit 78). "Your PC" now says so for such a card, with what it needs (NVIDIA RTX 20 or newer, AMD RX 6000 or newer, Intel Arc), instead of "fits your PC". GTX 16 and Intel Arc are not affected.

## 0.7.0

### Added
- **The MurCHAT mirror, when GitHub fails.** For players who cannot reach GitHub, the MurCHAT server keeps one copy of the newest launcher, build and mods (Kerosene, Kerosene Multi, VISE, Modmee, Protagonist Swap, ViceMon, Meritline; not Menyoo DX12, whose core is closed). The launcher still goes to GitHub first, and takes a file from `https://linkoarst-murchat.ru/linkoarts/mirror/` only when GitHub failed: for the build's install or update, its own update, and a mod's install or the check for its update. What it takes is checked: the mirror's list must carry the ed25519 signature that GitHub Actions makes with a key only they have (the launcher carries the public half), the list may not be older than one already seen (no going back to an older build), and each file's size and SHA-256 must be the list's, so a mirror that was broken into could hand out nothing else. The mirror serves two downloads at a time and one per player: the launcher fetches one file at a time, waits its turn when the mirror is busy, and goes on from where a broken download stopped.

## 0.6.9

### Fixed
- **Crash reports carry the hardware again.** A report was made right after the crash, when the PC was still busy (memory 91% full in the first report), and the look at the hardware through PowerShell ran out of its 8 seconds: the report went with no processor, graphics card, memory or Windows. It now takes what the launcher found at its own start. The report's log goes without the terminal colour codes ("[2m...[0m").

## 0.6.8

### Fixed
- **Friends can be invited into a public lobby.** A public lobby of Kerosene Multi has no code, and the launcher knew its room only when the player had typed it in the Mods page, so an invite through MurCHAT (F10's "Invite through MurCHAT", "Play together") waited for a lobby forever. LinkoArts' Kerosene Multi 1.0.1-linkoarts.2 now says the public lobby's room and node in its status, and the launcher sends it to MurCHAT as `room:<id>@<node>` (the id without `public::`, which MurCHAT does not take); joining from an invite puts `public::` back and turns the public lobby on. Private lobbies (with a code) were not affected.

## 0.6.7

### Added
- **Why a MurCHAT invite waits, and a log of the link.** When friends are invited (F10's "Invite through MurCHAT", "Play together", "Invite chosen") and the game has no lobby MurCHAT can carry yet, the Mods page says why: the game is not running, the multiplayer is connecting or off, or a lobby without a code. `murchat.log` in the launcher's `murchat` folder keeps what went to MurCHAT (invites, picker, presence, joins), every refusal with its reason, and why invites waited; the MurCHAT key is never in it. A player whose invites do not go can send that file.

## 0.6.6

### Fixed
- **The car camera's alignment can be changed in F10 again.** The build's table set `VICTORY_VEHICLE_AUTO_CENTER=0` at every start, and a start variable fixes F10's row ("Set by LARP_VEHICLE_AUTO_CENTER: not changed here"). Now the table's value goes into F10's controls file (`controls.ini`, beside its settings) once, where it has none, and the start leaves the variable out: F10 → Controls → the car camera row (on / auto / off) and F8 change it while playing, and the next start keeps what the player chose.

## 0.6.5

### Changed
- **LinkoArts Online — one switch** (on Kerosene × MurCHAT): the Mods page's separate multiplayer and MurCHAT panels are now one section with one switch. On: Kerosene and Kerosene Multi are got and switched on when missing, the multiplayer goes on, and MurCHAT is connected (it asks once). Off: the multiplayer goes off and MurCHAT lets go, its permission kept. The lobby, the name, MurCHAT's friends, party and crash reports sit under the switch.
- **Online is set up before it goes on**: the switch (beside Play and on the Mods page) opens a setup panel of four steps — the mods (one Install button), MurCHAT (Connect), the name in the game, the lobby (a new one, or a friend's code). Each done step turns green; Apply settings lights up only when all four are, and online goes on only then. Until then the game starts as before, without the multiplayer. Switching off is at once.
- **Join a friend** (MurCHAT `join.request`): friends and people from shared MurCHAT servers (MurCHAT's `players`, those playing now with an open lobby, listed under "From your MurCHAT servers") get a Join button on the Mods page, and F10 has "Join a friend…". The friend's launcher answers by itself: with its lobby when online is on and the game has one, otherwise no. On yes the game moves to that lobby (or starts there). Invites and joins go to friends always, and to people from a shared server when they allow messages there (MurCHAT checks).
- **Without MurCHAT the launcher just waits:** while MurCHAT is not running or older than 1.4.6, the Mods page and the online setup say "Start MurCHAT 1.4.6 or newer (Windows)" and connect by themselves once it is there; nothing else changes.
- **LinkoArts Online beside Play**: the LinkoArts build's page shows the same switch next to Play, with one line of where it stands (off, getting the mods, MurCHAT's state, joining, the lobby's code and players); its name opens the Mods page.
- **Kerosene Multi is LinkoArts' version now** (github.com/linkoovosh/Kerosene-multiplayer, a fork of Satanas1275's mod on his 1.0.1, CC BY-NC-SA 4.0, free; releases v1.0.1-linkoarts.<n> built by GitHub): everything of his 1.0.1 (lobbies changed while playing, its page on key 1 with public lobbies, the car a player sits in, weapons, bullets and damage), plus what a player spawns from Kerosene's menu reaches the lobby, other players look as in their own game, walking puppets walk, the status line is on F3, and who is in the lobby and their state goes to F10's Party. Only Multi.asi and its Multi folder are taken. An installed Kerosene Multi shows Update.
- **Its licence is now CC BY-NC-SA 4.0** (non-commercial use), as its author put it; the card says so.
- **A lobby code saved on the Mods page lets go of a public lobby** picked on the game's page (key 1), which the mod would otherwise go back to; the panel says when a public lobby is in use.

### Fixed
- **Kerosene's menu is on F5 in the build, not F7.** Kerosene picks its keys by the name of the program the game runs in, and the build's is neither larp's nor darner's: it put its menu on F7 (the build's first person), the ghost on F9 (the fps panel) and clean mode on F8 (the car camera switch). The launcher now sets Kerosene's keys at Play where Kerosene has none of its own: F5 menu, Page Up ghost (F4 is VISE's), F11 noclip, F12 first person, End clean mode.
- **What F10 saved is what the game gets, and the launcher never changes it.** Players said that after an update "everything resets". The launch table's values for anything F10 shows (the upscaler and its size, frame generation, Reflex, textures, the fps limit, the language, how the game is played, its key prompts, the window) went to the game as start variables, which F10 shows as fixed ("set by the variable LARP_UPSCALER: not changed here") and which won over F10's own choice. Now they go into F10's own files only where F10 has nothing yet; whatever F10 has, it keeps, through later starts, other sets and updates of the build, and no variable fixes it. The key layout (controls.ini) and F10's files were already kept outside the build's folder, so an update does not touch them.

### Added
- **Linkomods.** At every Play the launcher writes `mods\linkomods.ini`: the mods that are on, in the Mods page's order, with their keys and the settings that can be changed in the game. Build 0.39 shows them in a new F10 tab, Linkomods: with only the multiplayer on, only its settings (online on/off, the position rate, the host's street and its radius, a guest's own city, walking people, drivers in cars). A change goes into the mod's file at once; the tab says which are taken while playing.
- **MurCHAT.** On the Mods page, "Connect MurCHAT" links the launcher to MurCHAT for PC on this computer (MurCHAT 1.4.6 or newer, Windows; not the web, Linux or phone versions), through its local channel: MurCHAT asks once ("Allow LinkoArts Launcher?") and gives this launcher a key of its own, kept with Windows' DPAPI; the launcher never sees the MurCHAT password or sign-in, and access can be taken back in MurCHAT's settings. Then: the MurCHAT name is the multiplayer name (Latin, as MurCHAT gives it); the friends show with whether they are online or playing; tick friends and "Play together" starts the game and invites them as soon as the lobby is up (or at once when it runs), with what became of each invite; MurCHAT shows "Playing LinkoArts build · Lobby 3/8". An invite taken in MurCHAT puts its lobby into the multiplayer and starts the game, or the running game joins it within a second; `linkoarts://join?lobby=...` links do the same (registered for this Windows user). F10's Linkomods tab can invite the same friends from the game.
- **An invite asks first.** An invite taken in MurCHAT (or a linkoarts:// link) now asks in the launcher: "X invites you to play online. Join? Yes / No". On yes the launcher gets what is missing (the multiplayer and Kerosene, and the build itself), puts the lobby in and starts the game with the player's own settings and graphics. F10's "Invite through MurCHAT" opens MurCHAT's own friend picker over the game (MurCHAT 1.4.6 with invite.pick).
- **MurCHAT pictures.** The player's own picture beside their MurCHAT name, and each friend's in the list, as MurCHAT gives them (64×64, kept in memory, asked again only when the friend changes it).
- **Crash reports to the developer through MurCHAT, only with the player's yes.** After a crash the launcher asks (or does what the player chose on the Mods page: ask, always, never; nothing goes until they say). A report holds what happened, the hardware (processor, graphics card, memory, Windows) and the end of the log with the player's name, folders and keys taken out, and MurCHAT titles it from the sender's account ("nick#tag · LinkoArts build 0.39 · crash …") and keeps it 30 days in its server's own tab "LinkoArts Launcher: player logs and problems", sorted by build, seen by the author only. "Delete my reports" deletes them. Needs MurCHAT 1.4.6 or newer (Windows).
- **F10 can switch the multiplayer on.** When Kerosene Multi is missing or off, F10's Linkomods tab offers it: the launcher (running beside the game) downloads it with what it needs, switches it on and says how it goes; F10's Restart then starts the game with it.
- **Kerosene Multi's status line on F3**, where the mod knows the key (`hud_key`, LinkoArts' version of the mod): F8 is the build's car camera switch.

### Not checked yet
- Not tried in the game; GitHub builds this version and runs its tests (with new ones for the author's ZIP, the public lobby, the F10 file, the mods' keys, the Linkomods file and MurCHAT's channel, tried against a stand-in MurCHAT on this PC).

## 0.6.4

### Fixed
- **The Mode tab, Apply recommended, Take all F10 changes back and the first-Play settings now reach the game for players with a save profile.** After "Start fresh" or a copied save the game plays from that profile's folder and reads F10's settings.ini and menu_style.ini there, while the launcher read and wrote the ones of the build's own folder: the game kept what F10 had, whatever the launcher showed ("everything is default in the launcher, the game still has my settings"). The launcher now reads and writes the files of the profile the next start plays from.
- **A new save profile keeps the F10 settings** (settings.ini and menu_style.ini) of the one played before, as it already kept the game's own settings; before, it started with F10 at its defaults.
- **No second launcher in the folder after an update.** The previous version stayed beside the new one as LinkoArts-Launcher.vilauncher-previous.exe; the new version now deletes it once it runs.

### Added
- **F10 in Russian.** F10 speaks the language of Windows' own interface, English on many Russian PCs: at Play the launcher writes its own language into F10 once, where F10 has none chosen. F10 can still change it.

### Not checked yet
- Not tried on a player's PC; GitHub builds this version and runs its tests (with a new one for the settings carried to a new profile).

## 0.6.3

### Added
- **Settings chosen for the PC by themselves, from players' logs.** Every device lost (0x887A0005) in the logs players sent on 7-8 Dec 2026 ran with NVIDIA's default 512 MiB shader heap, on an RTX 3090 with 24 GB as on 8 GB cards. At Play on an NVIDIA card with the heap at the default, the launcher now asks Windows once to raise it (1024 MiB up to 10 GB of video memory, 2048 above); the player answers Windows' prompt, and a No is not asked again. And once, while the player has chosen nothing of their own in F10, on the Mode tab's list or in Launch options, the Mode tab's recommendation for the card, its memory and the RAM is put in, and the player is told. 8 GB cards with less than 24 GB of RAM get the lighter set (the logs show such PCs at about 14 fps, and an 8 GB card at 2 fps with its memory full). Frame generation in the recommendation is larp's MVFG for every RTX card, at 3x instead of 6x (players saw artifacts at 6x with few real frames), 2x below 8 GB.
- **A check before Play.** Under 3 GB free on the cache's drive Play is refused, with what to do; on an NVIDIA card without NVIDIA's files for DLSS the launcher starts downloading them and says so.
- **Two mods:** Menyoo DX12 (a trainer menu with co-op of its own; installed into the build's mods folder as its author describes, without its installer or programs, its menu moved from F7, first person in the build, to F3) and Meritline (achievements).
- **Mods that clash:** Menyoo and Kerosene (with Kerosene Multi) are two menus with multiplayer of their own; turning one on turns the other off.

### Fixed
- **F5 with Kerosene, Modmee's editor and Protagonist Swap:** their menus open on F5, which in the build also turned keyboard driving and flight off. While such a mod is on, the build (0.38 and newer) leaves F5 to it.
- **The build's description** spoke of Darner, build 0.21 and frame generation on F5 and F6; it now names larp, the F10 menu and the build's keys (F5 on-foot, F6 mouse, F7 first person, F8 steering auto-centre, F9 frame counter, F10 menu).

### Not checked yet
- None of it in the real launcher on a player's PC: the UI checks and tests ran, GitHub builds this version and runs its tests. The heap prompt and the first-Play settings were not tried on a PC without them.

## 0.6.2

### Changed
- **The game's settings menu is called F10 everywhere, as it is in build 0.37.** The Mode tab, the crash advice and the hints still said F1, the key of the earlier builds, so players looked for an F1 menu or for "Take all F1 changes back" and did not find the reset they wanted.

### Added
- **Disk space in Ready to play?.** The drive of the build's cache and how much is free, marked when less than 10 GB is left: with the drive nearly full the build cannot write its cache (the error "creating …\images", or every start compiling everything again). Pressing it opens Settings, where the cache folder can be moved to another drive. The build-stopped advice says the same.
- **While the game runs, a line under Stop says the plain grey or blue screen after the shaders are prepared is the game waiting for Enter (Start or A on a controller)**, not a hang: players waited at it for most of an hour.

### Not checked yet
- Tried in the window's browser preview with made-up data only; GitHub builds this version and runs its tests.

## 0.6.1

### Added
- **Clearing in Settings (Folders and disk space).** Each part of LinkoArts build's cache with its size, what it holds, and what the next start costs once it is cleared, marked from "Nothing lost" to "Longest start"; a second step asks before anything is deleted, and saves are never touched. The parts: old caches (cache folders of earlier build versions and the pipelines compiled for an earlier graphics driver, which the build no longer reads), the copy of the game program the build prepares before each start (a few seconds to make again; this also helps with the error "creating …\images"), the unpacked textures, the translated shaders, the compiled cache (the driver's pipelines and the list of what the game creates while loading: clearing it makes the first start the longest, minutes on a weak CPU, and new places stutter until it is rebuilt), the whole cache at once, and the launcher's logs. Sizes are measured in the background; nothing can be cleared while the game runs, and Play waits until a clearing ends.

### Not checked yet
- Clearing was tried in the window's browser preview with made-up sizes only; GitHub builds this version and runs its tests, including the clearing's own.

## 0.6.0

### Added
- **Mods.** A Mods page beside Build and Settings, and the mods that are on listed in the sidebar under Ready to play?. Each mod is installed with one press from its author's newest GitHub release, checked against the SHA-256 GitHub lists, turned on and off with a switch, updated and removed there. The launcher keeps them in its own folder and puts the ones that are on into LinkoArts build before every start (an update of the build replaces its folder), and takes out what it put there for mods since turned off; a file in the way that it did not put there is left alone. A mod's own settings files are kept across updates.
- **The catalogue:** Kerosene Multi (co-op in the open world through the ROCKNITE relay servers; built by this repository's GitHub Actions from its author's source, as the author ships no built file), Kerosene (the mod menu Kerosene Multi runs on), VISE (a mod and script loader; its mouse and keyboard bridge is turned off, the build has its own controls), Modmee's character editor (a VISE plugin), Protagonist Swap and ViceMon (a frame counter). Installing one installs what it needs.
- **Multiplayer panel.** The switch, the lobby code and the name, which the game reads again every second, and while the game runs what the mod is doing: connected or not, host or guest, the lobby code to send to friends (with a copy button), players and ping.

### Not checked yet
- None of the mods was started in the game by us before the release, the multiplayer included; the page, the installs and the panel were tried in the window's browser preview only. GitHub builds this version and runs its tests.

## 0.5.4

### Fixed
- **Apply recommended on build 0.36 and newer no longer says "lod_scale is not a setting of the build's menu".** larp renamed that F10 setting to object_detail_distance (Object detail distance), so the recommended set's last row was refused and the distance stayed as it was; the other rows and the DLSS mode were written. The launcher now writes a renamed setting under the name the installed build lists, older or newer, and takes out a line under the other name so the file does not say it twice.

### Not checked yet
- GitHub builds this version and runs its tests. Apply recommended was not pressed with build 0.37 installed before the release.

## 0.5.3

### Added
- **A tutorial at the first start.** After the notice, the launcher walks a new player through nine steps: where the game is, NVIDIA's files, the page file, Apply recommended, the long first start while shaders compile, F10 in the game, what happens after a crash, and where to ask. Steps it can see show their state (game files found, NVIDIA's files ready) and a button to where it is done. It can be skipped, and the Overview opens it again.
- **Support and community.** Two buttons in the sidebar and in the tutorial: Support on Boosty (boosty.to/linkoarts) and the LinkoArts server in MurCHAT.
- **Delete a build.** A build you added (by link or ZIP) has Delete build… in its menu: its files go and it leaves the library in one step. Your saves stay.

### Changed
- **LinkoArts build is reinstalled with one press.** Reinstall clean in its menu downloads the release again and replaces every file of the build, without a question; saves and the shader cache stay. It has no Delete: it is only reinstalled.
- **VIctory-NVIDIA is no longer listed** beside LinkoArts build. Where it is installed it stays in the list until deleted.

### Not checked yet
- GitHub builds this version and runs its tests. The tutorial, the buttons and the menus were tried in the window's browser preview; deleting a build and the reinstall were not run with real files before the release.

## 0.5.2

### Added
- **A crash says at once what to do.** When LinkoArts build stops with an error, the launcher comes up over the desktop with a message: the error code, what it was and the steps for it, taken from the build's list of error codes. It reads the code and the end of the game's log: a reset graphics card (0x887A0005/6, and whether the build said the NVIDIA driver's shader cache is at 512 MB), damaged or incomplete game files (a damaged archive, many failed reads of packed data before the crash, or one of the known places), game files of another version, the game's own watchdog, a crash after a change of resolution, DLSS Native, too little video memory at the start, a card without ray tracing, the AMD driver's shader compiler, too little memory, the build's own stop (exit code 1, with its `Error:` line) and an unknown crash. Where a step is a switch (`VICTORY_D3D12_DRED=1`, `VICTORY_TITLE_WATCHDOG=0`) a button adds it to Your switches; others open the Mode tab or the log. Before, the window only said that the job failed.

### Fixed
- **Switches the game's log advises are taken as written.** Your switches passed over every line that did not begin with `VICTORY_`, without a word, so a player who pasted what the log advised (`LARP_D3D12_DRED=1`, `--set LARP_...`) changed nothing. `LARP_` and `DARNER_` names, also after `--set ` and between backticks, are now passed as the `VICTORY_` switch of the same name, and below the field the launcher shows which lines it renames and which it skips.
- **The guide's first start tells how the shaders really go.** It said the launcher prepares them in 2-5 minutes; on builds 0.30 and newer the game compiles them in its own window, tens of thousands, for 30-60 minutes at 90-100% CPU, sometimes in two rounds. The step says so, that the cache is kept after it and where to move it off C:. A new entry tells where to write a switch the log advises.

### Not checked yet
- GitHub builds this version and runs its tests, those of the crash reading among them (the codes and log lines of players' logs from 7-8 December). The message and the field were tried in the window's browser preview with a made-up crash; the launcher was not run with the game, and no real crash was shown by it, before the release.

## 0.5.1

### Fixed
- **A launcher that cannot open its window says why.** It used to end without a word ("it does not start"). Now a failed start shows a Windows message, in the player's language, with what to do, and writes the error to `launcher-start.log` in the launcher's folder. When the PC has no Microsoft Edge WebView2 Runtime (some stripped-down Windows builds), the message says so and offers Microsoft's download page.

### Not checked yet
- Checked with GitHub's build in an empty profile, WebView2 pointed at an empty folder: Tauri's own English "Could not find the WebView2 Runtime" box comes first, then this launcher's message in Russian with Yes / No and the log's path; `launcher-start.log` holds the error. Not seen on a player's PC that fails for another reason.

## 0.5.0

### Added
- **The keyboard layout is the player's choice.** LinkoArts build 0.33 takes larp's new default, Classic PC (Shift runs, Space jumps, Ctrl crouches, F or E gets in and interacts, T is the phone, W and S drive). The question at Play and Settings → Controls let you pick Classic PC or Modern PC (the layout of 0.30-0.32); the pick goes into the build's `controls.ini` as F10 writes one, so F10 → Controls shows it and can change it.

### Fixed
- **The game's key layout survives an update of the build.** The runner kept `controls.ini` (the F10 Controls tab: profile, keys, mouse options) in the build's own folder, which an update replaces. The launcher now keeps it beside the build's settings in the saves folder and tells the runner to use it; a layout already in the build's folder is taken over once.

### Not checked yet
- GitHub builds this version and runs its tests. The layout choice was tried in the window's browser preview; the launcher was not run with the game before the release. The launcher's own key swaps (Settings → Controls, ready layouts) were made for Modern PC.

## 0.4.9

### Added
- **Buttons that follow what you play with.** A switch in the question at Play and in Settings → Controls (on unless turned off): pick up the gamepad and the game shows its buttons, touch the keyboard or the mouse and it shows keys. A screen changes its buttons the next time it opens. It needs LinkoArts build 0.32 or newer; an older build chooses once at the start, as before.

### Not checked yet
- GitHub builds this version and runs its tests. The switch was tried in the window's browser preview; the launcher was not run with the game before the release.

## 0.4.8

### Added
- **Gamepad or keyboard, asked at Play.** Play asks how you will play. A gamepad keeps the keyboard and mouse working and makes the game show the pad's buttons (PlayStation symbols for a DualSense or DualShock 4, Xbox letters for another pad); the keyboard shows its keys. The answer goes where the build's F10 menu keeps the same choice, so F10 → Controls shows it and can change it. "Don't ask at Play" keeps the answer; Settings → Controls changes it.
- **Gamepad check.** After choosing the gamepad (or from Settings → Controls), the launcher asks for each button, the D-pad and both sticks in turn and shows any that answers as another: the sign of a program (Steam Input, DS4Windows, the pad's own software) remapping it before the game sees it. A pad Windows does not see as an Xbox pad is warned about.

### Fixed
- **Keyboard buttons shown with a gamepad on builds 0.30 and newer (larp).** The build's table started every game with keyboard controls and key prompts, and a start's settings win over F10, so choosing gamepad buttons in F10 changed nothing. A choice in F10 or at Play now wins over the table.

### Not checked yet
- GitHub builds this version and runs its tests. The question and the check were tried in the window's browser preview with a simulated pad; the launcher was not run with a real gamepad and the game before the release.

## 0.4.7

### Fixed
- **Frame rate on LinkoArts builds 0.30 and newer (larp):** the play time card, the session report and the diagnostic summary said "FPS unavailable", because the launcher read only the older builds' speed lines. It reads larp's now, and leaves out the menu and loading pictures (under 100 draws a frame), which larp shows at 60 fps for as long as they are open.
- **Diagnostic summary for larp builds:** its key lines now carry larp's memory lines (the card's memory in use against its budget, and the process's), and a crash that removes the graphics device no longer fills the warnings with one line for each of its 32 command lists, so the warnings before it (an external MFG Unlocker, the NVIDIA shader heap) stay in view.

### Not checked yet
- GitHub builds this version and runs its tests; the window was not run on a PC before the release.

## 0.4.6

### New
- **Recommended for your PC on LinkoArts build 0.30 (larp): 6x frame generation on every RTX card.** "Apply the recommendation" on the Mode tab writes F10 settings into the build's settings.ini and sets DLSS and frame generation: larp's own frame generation (MVFG) at 6x, which works on every RTX card and takes about 21 MB of it, with the game's graphics set for the card's memory: below 8 GB a light set, 8-11 GB the set tested on an RTX 4060 8 GB (textures one level down, sun shadows, global illumination, soft shadows and volumetrics medium, grass 0.5, objects 0.75, DLSS performance; about 20-23 real frames a second there), 12 GB and more the game's own graphics. Only the 8 GB set was measured.

### Changed
- **On a build on larp, what you chose in F10 (or in the Mode tab's F10 list) wins over the build's table** for frame generation and its generator, DLSS and its mode, Reflex, texture detail, the frame cap and the language: before, the table's 2x overrode a 6x chosen in F10.

### Not checked yet
- GitHub builds this version and runs its tests; the window was not run on a PC before the release.

## 0.4.5

### New
- **LinkoArts build 0.30 and newer, on larp:** the Mode tab's game settings are the F10 menu's, read from and written to the same `settings.ini` the game keeps (a change in F10 shows here, a change here shows in F10); the section is titled F10. The build is started as before: larp reads the launcher's switch names, F10's Restart game goes through the launcher, and the NVIDIA shader heap button works.
- **MFG Unlocker for RTX 20 and 30** (Settings → Game): choose the unlocker DLL you checked (`winmm.dll` or `MFGUnlocker.dll`); the launcher keeps a copy, shows its name, size and SHA-256, and loads it at every start of a build on larp with NVIDIA's Streamline files. The launcher never downloads one. RTX 40 and 50 need none: the build has its own (F10 → MFG Unlocker).

### Not checked yet
- GitHub builds this version and runs its tests; it was not run on a PC before the release, and the build on larp was not started by us either.

## 0.4.4

### Fixed
- **The diagnostic summary named the wrong amount of RAM on some PCs.** It took the memory modules' total, and some PCs list only part of their modules (a player's showed 8 GB with 16 GB in use). Now it takes the larger of the modules' total and what Windows uses, which also puts right the memory saving the Mode tab suggests on such PCs.
- **Frames a second were missing from every play since build 0.20** ("FPS unavailable" in the summary and in the play statistics): the launcher looked for the runner's speed line under its old name. Both names are read now.

### Changed
- **The diagnostic summary has key lines:** the runner's last memory, speed and frame-time lines and its last warnings and errors, taken from the last 20,000 lines of the log, so a long play no longer gives only the last 60 lines of shader messages. The terminal's colour codes are taken out of the log lines.

### Not checked yet
- GitHub builds this version and runs its tests; it was not run on a PC before the release.

## 0.4.3

### New
- **The game's F1 settings on the Mode tab** (LinkoArts build 0.22 and newer): every setting of the in-game F1 menu, page by page, with the menu's own explanation, in the window's language (the build lists them: `LinkoArts-VI.exe menu-items`). They are read from and written to the same file F1 saves in, so a change in F1 shows in the window and a change in the window shows in F1; each setting says whether its value is the build's, changed in F1, or set in Launch options. A search box, a "Build's" button per setting and "Take all F1 changes back". DLSS, frame generation, the cap, the panel and the mouse stay with the Mode tab's own controls, as before.
- **F1's restarts work through the launcher** (build 0.22 and newer): "Save and restart", "Prepare shaders" and "Clear shader cache" close the game and the launcher starts it again by itself, after preparing every shader and pipeline or clearing the cache when asked. Before, the menu could only say "restart manually" with this launcher.
- **Memory saving on the Mode tab** (build 0.22's `memory` steps): Off, RAM (shader pipelines made ahead that the game has not asked for are let go and loaded back from the disk when needed), RAM and video memory (also 70% of the card for textures, big textures at half size). The launcher suggests one for PCs with 16 GB of RAM. Not measured yet.
- **NVIDIA shader heap on the Mode tab** (NVIDIA cards): shows the heap the driver gives the build's runner and sets it to 1 or 2 GB, or removes the profile, through the runner's `nv-profile` (Windows asks for administrator rights). Against the drop-outs with `0x887A0005` in cutscenes on 8 GB cards.
- **Launch options explain the switches**: how to write a line, and for 14 switches what they do, their values and on what PCs they help, each with an "Add" button.

### Fixed
- **What was changed in the F1 menu of builds 0.20 and 0.21 was not applied.** Builds on Darner write `DARNER_` names to the menu's file, and the launcher passed over every line that did not begin with `VICTORY_`. They are taken now, under the old name the launch table uses, so a choice made in F1 goes over the table's.

### Not checked yet
- GitHub builds this version and runs its tests; the Mode tab and Launch options were looked at in the window's browser preview with a stand-in launcher. The F1 list, the restarts and the NVIDIA heap need build 0.22 and were not run on a PC yet.

## 0.4.2

### New
- **The game's own graphics settings on the Mode tab** (LinkoArts build 0.21 and newer): as the game has them, High, Medium, Low, Lowest. They go to the build's launch table as `detail`; builds without such steps ignore the choice. Measured with build 0.21 on an RTX 4060 at a busy street with frame generation 2x: Medium 48.7 frames a second on screen (40 with 0.20), Low 35.7 real.
- **NVIDIA, AMD and Intel cards told apart.** The card's maker goes to the launch table as `vendor`, so build 0.21 gives AMD and Intel cards memory settings of their own; an AMD card gets a note of its own on the Mode tab.
- **"Recommended for your PC"** on the Mode tab: the maker, the ready-made set and the game's graphics for the PC, with "Apply the recommendation". The launcher never changes them by itself.
- **Settings in sections:** Game, Controls, Folders and disk space, Launcher, Other builds, About, with a bar at the top that scrolls to each.

### Changed
- The Overview's guide says to apply the recommendation, and what to do about few frames with build 0.21 (frame generation doubles only while the game's window is in front).
- The build's description and lines on the Overview name build 0.21 and its measurement.

### Not checked yet
- GitHub built this version and ran its tests; the Mode tab (an NVIDIA and an AMD card) and the Settings page were looked at in the window's browser preview with a stand-in launcher. The real window of 0.4.2 and a start through it were not run on a PC yet; build 0.21's settings were run with its own script.

## 0.4.1

### New
- **A step-by-step guide on the Overview of LinkoArts build**: install, the game's folder, NVIDIA's files, the page file (click by click: 40 GB on an SSD, a must with 16 GB of RAM), the shaders, the set on the Mode tab, the controls, the first minutes of play. Below it, what to check when something does not work (exit code 3 on Windows 10, crashes with DLSS, 16 GB of RAM, the mouse, few frames, freezes, the launcher not updating) and what to send the author, with the log's path.
- **Builds on Darner**, the new name of the base (LinkoArts build 0.20): a launch table can name the card's video memory (`vram`), so cards of 12 GB and more get the base's own settings and 8 GB cards keep the build's; the player's `DARNER_` variables are cleared before a start as `VICTORY_` ones are.
- **The keyboard layout on the Mode tab** too, besides Settings.

### Fixed
- **Shader preparation was done under another key than the game asks for.** It ran with the cache folder and the wave width alone, while `VICTORY_EARLY_DEPTH=1`, set by every LinkoArts table since build 0.10, is part of the shader cache's key: the shaders prepared ahead were never used and the game translated them again while it was played. Preparation now runs with the start's own switches.
- The mouse switch on the Mode tab is called "Capture the mouse" and says what it does (from build 0.20 the mouse is captured always).
- The build's description and lines on the Overview name build 0.20 and its measurement.

### Known problems
- **Windows Defender** removed the downloaded update of 0.1.3 and 0.1.4 on the author's PC as `Trojan:Win32/Bearfoos.A!ml`, a verdict of its machine-learning check on an unsigned program. The file is built by GitHub Actions from this branch and its SHA-256 is in the release; it is not signed. If the update fails with "os error 225", that is the cause.

### Not checked yet
- GitHub built this version and ran its tests; the guide and the Mode tab were looked at in the window's browser preview with a stand-in launcher. Shader preparation with the start's switches was not run through this launcher on a PC yet (the same switches were run with the build's own script).

## 0.4.0

### New
- **Ready-made sets on the Mode tab of LinkoArts build**, for PCs of different strength: *Light PC* (DLSS Performance, fewer shadows), *Mid PC, as the author's* (the build's default), *Smooth: frame generation* (RTX 40 and RTX 50 only), *Strong PC: picture* (DLSS Quality) and *Without DLSS*. Each card says whom it is for, what it does and what to expect. Above them the tab shows the PC as the launcher found it (card, video memory, RAM), marks the set that suits it, and warns about a card that is not NVIDIA or not RTX, frame generation before RTX 40, under 8 GB of video memory, under 24 GB of RAM and a small page file. The switches below stay as they were, under *Fine tuning*; changing one makes a set of your own.
- **Controls of LinkoArts build in Settings**: four ready-made layouts (*Standard*, *ESDF*, *Arrows and number pad* for the mouse in the left hand, *Stealth on C*) and every one of the build's 25 keyboard actions with its own key, named by what it does on foot and at the wheel. A key chosen for an action is pressed in the window; a key another action had swaps with it, so no key does two things. The mouse: camera speed (50-300 %), response to slow movement, up and down inverted. All of it is for LinkoArts build only: the keys are moved while its runner (`LinkoArts-VI.exe`) is in front, the mouse settings go into its start, other builds are not touched.

### Fixed
- The keyboard keys of *Settings* never worked with LinkoArts build: they looked for a window of `victory.exe`, and the build's runner is `LinkoArts-VI.exe`. Its own controls above replace them for it.

### Known problems
- The launcher moves the keys while the game runs: keep it open. The mouse buttons are not moved here.
- **Windows Defender** removed the downloaded update of 0.1.3 and 0.1.4 on the author's PC as `Trojan:Win32/Bearfoos.A!ml`, a verdict of its machine-learning check on an unsigned program. The file is built by GitHub Actions from this branch and its SHA-256 is in the release; it is not signed. If the update fails with "os error 225", that is the cause.

### Not checked yet
- GitHub built this version and ran its tests; both new parts were looked at in the window's browser preview with a stand-in launcher. Moved keys were not tried in the game, and the hardware a set suits is judged from the card's name and memory, not from measurements on those PCs: frame rates are given only for the RTX 4060 they were measured on.

## 0.3.2

### Fixed
- **A chosen older version is no longer called an update.** After a version of LinkoArts build was chosen on the *Changes* tab, the build's page said "A new build is out" and offered "Update now", also when the chosen version was older than the installed one. It says "Another version is chosen" and "Install it" now.

### Known problems
- **Windows Defender** removed the downloaded update of 0.1.3 and 0.1.4 on the author's PC as `Trojan:Win32/Bearfoos.A!ml`, a verdict of its machine-learning check on an unsigned program. The file is built by GitHub Actions from this branch and its SHA-256 is in the release; it is not signed. If the update fails with "os error 225", that is the cause.

### Not checked yet
- GitHub built this version and ran its tests. The window was not opened on the author's PC: the two new texts were not seen in it, and installing an older release through the launcher is still untried.

## 0.3.1

### New
- **A version of LinkoArts build can be chosen** (the build's *Changes* tab). The list has "Newest" and every release that carries the download (v0.15, v0.14, v0.12 and so on). Install and Update take the chosen one from then on, also when it is older than what is installed; the build it replaces is kept for one restore, and saves are not touched. "Newest" follows new releases again. Choosing an older release is shown as an update on offer: the word is wrong, the result is right.

### Fixed
- **LinkoArts build stood in the list twice** after its own repository, or a release page of it, was added as a build by link; both rows installed the newest release. Such a link is refused with a message now, and a row saved that way before is no longer shown. Reported by a tester.

### Known problems
- **Windows Defender** removed the downloaded update of 0.1.3 and 0.1.4 on the author's PC as `Trojan:Win32/Bearfoos.A!ml`, a verdict of its machine-learning check on an unsigned program. The file is built by GitHub Actions from this branch and its SHA-256 is in the release; it is not signed. If the update fails with "os error 225", that is the cause.

### Not checked yet
- GitHub built this version and ran its tests, and the program was started without a window to read what it offers: the versions v0.14, v0.12, v0.11 and v0.10, a chosen version, and a damaged choice file (ignored). Installing an older release through it, and the list in the window, were not tried.

## 0.3.0

Three more things taken from VILauncher 2 (dazacode/vilauncher, GPL-3.0-or-later), each as its authors' own commit.

### New
- **Changes tab:** a build's page shows the installed version, the update on offer and the previous build, with a link to the releases and a button that goes back to the previous build. In VILauncher it is for builds made from a Git checkout; here it works for LinkoArts build too. Going back swaps the installed and the previous build and leaves saves alone. From VILauncher (#86).
- **What's new?** Under the update notice of a build made from source (VIctory-NVIDIA in the list, or one you added), an expandable list of the commits between your build and the update, with a link to the exact comparison on GitHub. It asks GitHub once and keeps the answer. From VILauncher (#103).
- **Do you trust this project?** Before the first install of a project built from source, the launcher says where its code comes from, with a link to read it, and that the launcher does not review or vouch for it. LinkoArts build itself is not asked about. From VILauncher (#100).

### Known problems
- **Windows Defender** removed the downloaded update of 0.1.3 and 0.1.4 on the author's PC as `Trojan:Win32/Bearfoos.A!ml`, a verdict of its machine-learning check on an unsigned program. The file is built by GitHub Actions from this branch and its SHA-256 is in the release; it is not signed. If the update fails with "os error 225", that is the cause.

### Not checked yet
- This version was not built or run with its window on the author's PC (its memory is being checked): GitHub built it and ran its tests. The Changes tab, going back to the previous build from it, What's new and the trust question were not tried by hand.

## 0.2.0

Six things taken from VILauncher 2.0-2.1 (dazacode/vilauncher, GPL-3.0-or-later), each as its authors' own commit.

### New
- **Save protection** (*Settings -> Storage*, off by default): when on, the launcher makes a checked copy of the active save before it updates a build, and stops before changing the build if the copy fails. From VILauncher (#85, by Matartos).
- **HTTP proxy** (*Settings*): for networks where GitHub is hard to reach, a local HTTP proxy such as `http://127.0.0.1:7890` is used for the build's download, Git downloads, Rust packages and the launcher's own updates, from the next start of the launcher. From VILauncher (#108).
- **A runner under another file name:** a build the player adds whose program is not called `victory` is found and played. From VILauncher (#92).

### Fixed
- **Launcher update:** pressing Update no longer makes the update card disappear with nothing happening. The card stays through the download, and after a failed download Update tries the same release again. From VILauncher (#74).
- **Report a problem:** the issue link is short enough for Windows to open it as a web address (a long one opened the Documents folder), and the full report goes on the clipboard. From VILauncher (#109).
- **Folders kept out of logs:** the game's folder, the cache, saves and install folders, and OneDrive and other home folders are replaced by placeholders in saved job logs and in reports. From VILauncher (#113, #125).

### Not taken from VILauncher 2
- The library drawn over the game's official artwork and screenshots, the community benchmark with its public session reports, the mods catalogue, the community link and the new languages.

### Known problems
- **Windows Defender** removed the downloaded update of 0.1.3 and 0.1.4 on the author's PC as `Trojan:Win32/Bearfoos.A!ml`, a verdict of its machine-learning check on an unsigned program. The file is built by GitHub Actions from this branch and its SHA-256 is in the release; it is not signed. If the update fails with "os error 225", that is the cause.

### Not checked yet
- This version was not built or run with its window on the author's PC (its memory is being checked): GitHub built it and ran its tests, and the program was started there without a window only to read its settings. Save protection, the proxy and the report link were not tried by hand.

## 0.1.4

### Fixed
- **What is changed in the game's F1 menu is kept.** The runner saved every change of its F1 menu to a file, and the launcher never read it, so the next start was as before. Now the launcher gives the runner a file of its own for the menu and reads it at every start:
  - DLSS, frame generation, the frame-rate cap, the numbers panel and the mouse capture become the launcher's own settings (the Mode tab shows them once the game is closed), and the menu in the game shows what is really on;
  - every other line of the menu (the light estimate, the fog cap, the water light and the rest of the runner's switches) is set again at each start, over the build's own settings; the start's log names them, and the menu's RESET line takes them back;
  - frame generation turned off in the menu stays ready, so F6 still turns it on in the game.
- The menu's lines this build has no like of (Series X and its picture sizes, the frame-generation type, the downloaded frame-generation mod) change nothing.

### Not checked yet
- This version was not built or run on the author's PC (its memory is being checked): GitHub built it and ran its tests. The F1 menu itself was not looked at in a game with it.

## 0.1.3

### Fixed
- **"GitHub could not be reached … status code 403":** GitHub answers 60 requests an hour from one network address to anyone not signed in, and the launcher asked twice at every start and again every quarter of an hour, so many starts within an hour, or several PCs behind one address, could use the hour up. Now the build's check and the launcher's own share one request, its answer is kept for five minutes (also between starts), and when GitHub refuses, the last answer is used. With no answer kept at all, the message says that the hourly limit is used up and in how many minutes it is free again, and GitHub is not asked again before then.

## 0.1.2

### New
- **VIctory-NVIDIA in the list:** the base LinkoArts build grew from (trustno1-coder/VIctory-NVIDIA) is listed beside it, for anyone who wants to compare the two on their own PC. Install downloads its source with Git and builds it on the PC with Rust, as VILauncher does; it is played with its own settings and its own F1 menu. Its saves and shader cache are its own; a save of LinkoArts build can be copied to it from the save picker.

### Not checked yet
- VIctory-NVIDIA was not installed, built or played through this version: that path is VILauncher's code, unchanged.

## 0.1.1

### New
- **Other builds:** "Add a build" in the sidebar adds someone else's build beside LinkoArts build, from a Git link (downloaded and built on this PC with Git and Rust) or from a ZIP. This is VILauncher's own import, brought back: an added build has VILauncher's Graphics and Launch options tabs, its launch presets and its known-problem fixes, and the Settings page shows the build tools, default graphics and controller keys once a build is added. LinkoArts build is not changed by any of it.
- **A warning before the first build you add**, and a legal notice that says what adding one means: it is other people's code, built and run on your PC. The notice is asked again once because it changed.

### Changed
- NVIDIA's files fetched by the launcher are used by added builds too, when they read their DLSS switches from the launcher.

### Not checked yet
- An added build was not installed, built or played from this version: the import, the build and the play of such builds are VILauncher's code, unchanged, and were checked here only as far as the window (the browser mock) and the launcher's own tests go.

## 0.1.0

The first version: VILauncher 1.2.2 cut down to one build, LinkoArts build.

### New
- **One build:** the library, its filters and "Import a repo or build" are gone. The window shows LinkoArts build and what a start needs: the build, the game files, NVIDIA's files.
- **Install without building:** the build's ZIP is downloaded from its GitHub releases (about 7 MB) and checked against the size and SHA-256 GitHub gives for it. Git, Rust and the C++ build tools are not needed.
- **Updates with one step back:** a newer release is shown when it is out; updating keeps the replaced build, which can be restored once.
- **Mode tab:** DLSS (off, quality, balanced, performance), frame generation (off, by key, on), fewer shadows, a frame cap, the numbers panel, the mouse as a device, the start-screen key, and the two groups of passes the build leaves out.
- **The build's own settings:** Play gives the runner what the build's `scripts\play.ps1` would, checked by a test over 264 combinations of the script's switches. A later build can bring its own table as `linkoarts.json`.
- **Shared folders:** saves, the shader cache and NVIDIA's files are where the build's own scripts keep them, so a start through `Играть.cmd` and a start through the launcher use the same.
- **Saves tab:** export the current save to a ZIP, import a ZIP, make named checkpoints, and make any of them the save the next Play continues from. A new save profile takes the game's own settings with it.
- **Without a window:** `--print-launch` prints what Play would start, without starting it; `--install-build` installs or updates the build; `--update` updates the launcher itself.
- **The launcher's own updates** come from the releases tagged `launcher-v…` in the build's repository, built by GitHub Actions from the `launcher` branch and checked against GitHub's SHA-256 before they replace the running program.

### Not checked yet
- Play, the shader preparation and Stop have not been run against the real game from this version: the launcher's part was checked up to the command and its variables (`--print-launch`), not beyond.

### Thanks
- **The VIPortLive team** and the author of VILauncher, who allowed this fork, and **Zettrox** and the Mandyhub contributors, whose launcher VILauncher is built on.
