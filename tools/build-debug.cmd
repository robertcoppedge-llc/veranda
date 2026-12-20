@echo off
rem Debug build of Veranda: a Linux build in WSL (cc65 547d923), the SD-card package plus
rem debug-symbols\ and BUILD-INFO.txt into build\debug-dist. Arguments go to tools/build-debug.sh (a REF).
rem The VS Code task "Veranda: debug build (WSL)" runs this.
setlocal
set "REPO=%~dp0.."
wsl -d Ubuntu --cd "%REPO%" bash tools/build-debug.sh %*
exit /b %ERRORLEVEL%
