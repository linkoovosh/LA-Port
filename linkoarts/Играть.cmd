@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
title LinkoArts build - игра
if not exist "%ROOT%\game-path.txt" (
    echo Сначала запустите «Выбрать папку игры.cmd».
    pause
    exit /b 1
)
set /p "GAME="<"%ROOT%\game-path.txt"
set "GAME=%GAME:"=%"
if "%GAME:~-1%"=="\" set "GAME=%GAME:~0,-1%"
if not exist "%GAME%\game_scarlett_master.exe" (
    echo Не найден game_scarlett_master.exe в папке:
    echo   %GAME%
    echo Запустите «Выбрать папку игры.cmd» ещё раз.
    pause
    exit /b 1
)
for %%F in (cache data logs) do if not exist "%ROOT%\%%F" mkdir "%ROOT%\%%F"
set "LARP_CACHE_DIR=%ROOT%\cache"
set "LARP_DATA_DIR=%ROOT%\data"
if exist "%ROOT%\dlss" set "LARP_DLSS_PATH=%ROOT%\dlss"
set "LARP_CONTROLS=mnk"
set "LARP_PROMPTS=keys"
set "LARP_MOUSE_CAMERA=direct"
set "LARP_KEYBOARD_DRIVING=1"
set "LARP_VEHICLE_AUTO_CENTER=0"
set "LARP_FLIGHT_MOUSE=1"
set "LARP_DISPLAY_MODE=borderless"
set "LARP_PRELOAD_THREADS=high"
echo LinkoArts build: F10 - настройки, F9 - панель, F7 - вид от первого лица, Alt+Enter - окно.
echo При первом запуске игра ждёт, пока соберутся шейдеры (полоса вверху экрана).
pushd "%ROOT%"
"%ROOT%\runner\LinkoArts-VI.exe" run "%GAME%\game_scarlett_master.exe" --console series-s --execute
set "RC=%ERRORLEVEL%"
popd
if not "%RC%"=="0" pause
exit /b %RC%
