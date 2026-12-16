@echo off
REM Opt-in clang-format helper. Examples:
REM   Tools\Format.cmd                     report on lines changed vs HEAD (no edits)
REM   Tools\Format.cmd -Fix                format only the lines changed vs HEAD
REM   Tools\Format.cmd -Scope Files        report on whole changed files
REM   Tools\Format.cmd -Scope All          report on every tracked source file
REM   Tools\Format.cmd -Paths Source\Editor\EditorHost.cpp -Fix
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Format.ps1" %*
exit /b %ERRORLEVEL%
