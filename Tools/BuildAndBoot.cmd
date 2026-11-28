@echo off
setlocal

set TARGET=%~1
if "%TARGET%"=="" set TARGET=SceneViewer

set CONFIG=%~2
if "%CONFIG%"=="" set CONFIG=Debug

set SECONDS=%~3
if "%SECONDS%"=="" set SECONDS=5

call "%~dp0BuildTarget.cmd" %TARGET% %CONFIG%
if errorlevel 1 exit /b %ERRORLEVEL%

call "%~dp0BootTest.cmd" %TARGET% %CONFIG% %SECONDS%
exit /b %ERRORLEVEL%
