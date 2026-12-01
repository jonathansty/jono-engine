@echo off
setlocal

set TARGET=%~1
if "%TARGET%"=="" set TARGET=SceneViewer

set CONFIG=%~2
if "%CONFIG%"=="" set CONFIG=Debug

set PLATFORM=%~3
if "%PLATFORM%"=="" set PLATFORM=x64
if /I "%PLATFORM%"=="Win64" set PLATFORM=x64

set CLP=ErrorsOnly;Summary
if /I "%~4"=="warnings" set CLP=ErrorsOnly;WarningsOnly;Summary

call "%~dp0Build.cmd" "%~dp0..\build\projects\%TARGET%.vcxproj" -p:"Configuration=%CONFIG% Win64" -p:Platform=x64 -p:"SolutionDir=%~dp0..\build\\" -m -v:q "-clp:%CLP%"
exit /b %ERRORLEVEL%
