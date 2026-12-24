@echo off
setlocal
rem SPDX-License-Identifier: GPL-3.0-or-later
if "%~1"=="" exit /b 2
set "stage=%~f1"
set "cs=%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%stage%\payload\files.sha256" exit /b 3
if exist "%stage%\Install Modmee.exe" exit /b 4
"%cs%" /nologo /warnaserror+ /platform:x64 /target:winexe /optimize+ /out:"%stage%\Install Modmee.exe" /win32icon:"%~dp0..\source\res\modmee.ico" /resource:"%stage%\payload\files.sha256",files /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:System.Web.Extensions.dll /reference:System.IO.Compression.FileSystem.dll /resource:"%stage%\previews.sha256",previews "%~dp0Pictures.cs" "%~dp0Shapes.cs" "%~dp0Installation.cs" "%~dp0LmbConfig.cs" "%~dp0Transaction.cs" "%~dp0Window.cs"
if errorlevel 1 exit /b 5
start "" /wait "%stage%\Install Modmee.exe" --verify
if errorlevel 1 exit /b 6
if /i not "%~2"=="test" exit /b 0
"%cs%" /nologo /warnaserror+ /platform:x64 /target:exe /optimize+ /out:"%stage%\InstallerTests.exe" /reference:"%stage%\Install Modmee.exe" /reference:System.Drawing.dll /reference:System.Windows.Forms.dll "%~dp0..\tests\installer_windows.cs"
if errorlevel 1 exit /b 7
exit /b 0
