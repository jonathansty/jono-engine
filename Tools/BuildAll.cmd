@echo off
setlocal EnableDelayedExpansion

set VERBOSITY=q
set CLP_PARAMS=ErrorsOnly;Summary
set SLN_PATH=%~dp0\..\build\jono-engine.slnx

for %%c in (Debug Release) do (
	echo ====================================================
	echo Building %%c
	echo ====================================================
	call "%~dp0\Build.cmd" "%SLN_PATH%" /t:Rebuild -m -v:%VERBOSITY% "-clp:%CLP_PARAMS%" -p:Configuration=%%c -p:Platform=Win64
	if errorlevel 1 exit /b !errorlevel!
)
