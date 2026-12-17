@echo off
setlocal

set TARGET=%~1
if "%TARGET%"=="" set TARGET=SceneViewer

set CONFIG=%~2
if "%CONFIG%"=="" set CONFIG=Debug

set SECONDS=%~3
if "%SECONDS%"=="" set SECONDS=5

set APP_ARGS=%~4

rem Only Editor.exe is an executable; game modules (SceneViewer, PathFindingTest)
rem are static libs that Editor loads via --game. PathFindingTest's registered
rem game type is /Types/Games/PathFindingGame, hence the mapping below.
set ROOT=%~dp0..
set EXE=%ROOT%\build\bin\Editor\%CONFIG%\Editor.exe

if not exist "%EXE%" (
    echo [BootTest] Missing binary: %EXE%
    echo [BootTest] Build the Editor project first, e.g. Tools\BuildTarget.cmd Editor
    exit /b 1
)

set GAME=%TARGET%
if /I "%TARGET%"=="PathFindingTest" set GAME=PathFindingGame

set BOOT_ARGS=
if /I not "%TARGET%"=="Editor" set BOOT_ARGS=--game %GAME%
if not "%APP_ARGS%"=="" set BOOT_ARGS=%BOOT_ARGS% %APP_ARGS%

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0BootTest.ps1" -Exe "%EXE%" -WorkDir "%ROOT%" -Target "%TARGET%" -Config "%CONFIG%" -Seconds %SECONDS% -AppArgs "%BOOT_ARGS%"
exit /b %ERRORLEVEL%
