@echo off
setlocal

set TARGET=%~1
if "%TARGET%"=="" set TARGET=SceneViewer

set CONFIG=%~2
if "%CONFIG%"=="" set CONFIG=Debug

set SECONDS=%~3
if "%SECONDS%"=="" set SECONDS=5

set APP_ARGS=%~4

set ROOT=%~dp0..
set EXE=%ROOT%\build\bin\%TARGET%\%CONFIG%\%TARGET%.exe

if not exist "%EXE%" (
    echo [BootTest] Missing binary: %EXE%
    exit /b 1
)

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0BootTest.ps1" -Exe "%EXE%" -WorkDir "%ROOT%" -Target "%TARGET%" -Config "%CONFIG%" -Seconds %SECONDS% -AppArgs "%APP_ARGS%"
exit /b %ERRORLEVEL%
