@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
title LinkoArts build - куча шейдеров NVIDIA
net session >nul 2>&1
if errorlevel 1 (
    echo Щёлкните по этому файлу правой кнопкой и выберите «Запуск от имени администратора».
    pause
    exit /b 1
)
echo Куча шейдеров драйвера NVIDIA для раннера (против вылетов 0x887A0005):
echo   [1] 1024 МБ - видеокарты с 8-10 ГБ
echo   [2] 2048 МБ - видеокарты с 12 ГБ и больше
choice /c 12 /n /m "Нажмите 1 или 2: "
if errorlevel 2 (set "MB=2048") else (set "MB=1024")
"%ROOT%\runner\LinkoArts-VI.exe" nv-profile --mb %MB%
pause
