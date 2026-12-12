@echo off
rem Build the Veranda package for the robert/wifi branch: a Linux build in WSL (cc65 547d923),
rem the SD-card package into build\wsl-dist. Arguments go to tools/wifi/build.sh (a REF to build).
rem First time: see tools\wifi\README.md.
setlocal
set "REPO=%~dp0..\.."
wsl -d Ubuntu --cd "%REPO%" bash tools/wifi/build.sh %*
exit /b %ERRORLEVEL%
