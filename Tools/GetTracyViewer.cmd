@echo off
setlocal

rem Downloads the prebuilt Tracy viewer (tracy-profiler.exe + command line tools) into build/tools/tracy-<version>.
rem The viewer must match the client version compiled into the engine: keep TRACY_VERSION in sync with the
rem tag that the External/tracy submodule is checked out at.
set TRACY_VERSION=0.15.0

pushd "%~dp0.."
set DEST=build\tools\tracy-%TRACY_VERSION%
set ZIP=build\tools\tracy-windows-%TRACY_VERSION%.zip

if exist "%DEST%\tracy-profiler.exe" goto done

if not exist build\tools mkdir build\tools
echo Downloading Tracy %TRACY_VERSION% viewer...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ProgressPreference='SilentlyContinue'; Invoke-WebRequest -Uri 'https://github.com/wolfpld/tracy/releases/download/v%TRACY_VERSION%/windows-%TRACY_VERSION%.zip' -OutFile '%ZIP%'; Expand-Archive -Force -Path '%ZIP%' -DestinationPath '%DEST%'"
if errorlevel 1 (
    echo Failed to download the Tracy viewer.
    popd
    exit /b 1
)
del "%ZIP%"

:done
echo Tracy viewer: %CD%\%DEST%\tracy-profiler.exe
if /I "%~1"=="run" start "" "%DEST%\tracy-profiler.exe"
popd
exit /b 0
