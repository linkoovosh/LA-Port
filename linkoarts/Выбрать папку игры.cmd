@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
title LinkoArts build - папка игры
echo Выберите папку, в которой лежит game_scarlett_master.exe из вашей собственной копии игры.
for /f "usebackq delims=" %%D in (`powershell -NoProfile -Command "Add-Type -AssemblyName System.Windows.Forms; $d = New-Object System.Windows.Forms.FolderBrowserDialog; $d.Description = 'Папка с game_scarlett_master.exe'; if ($d.ShowDialog() -eq 'OK') { $d.SelectedPath }"`) do set "GAME=%%D"
if not defined GAME (
    echo Папка не выбрана.
    pause
    exit /b 1
)
if not exist "%GAME%\game_scarlett_master.exe" (
    echo В этой папке нет game_scarlett_master.exe:
    echo   %GAME%
    pause
    exit /b 1
)
> "%ROOT%\game-path.txt" echo %GAME%
echo Сохранено: %GAME%
pause
