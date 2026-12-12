@echo off
rem Rebuild Veranda 1.0.8 (tag v1.0.8, build id b65716c) in WSL and compare it with the release zip
rem in D:\Vintage\tools\veranda\1.0.8: every file must be identical but the .cvt pack time stamp and
rem the lists (UPDATE.LST, SHOP.LST: the optional programs from sibling repositories are not built here).
setlocal
set "REPO=%~dp0..\.."
set "ZIP=%~1"
if "%ZIP%"=="" set "ZIP=D:\Vintage\tools\veranda\1.0.8\veranda-1.0.8-sdcard.zip"
wsl -d Ubuntu --cd "%REPO%" env VERANDA_BUILD=b65716c VERANDA_DATE=2026-12-09 OUTNAME=repro-1.0.8 bash tools/wifi/build.sh v1.0.8
if errorlevel 1 exit /b 1
python "%REPO%\tools\wifi\compare.py" "%REPO%\build\repro-1.0.8" "%ZIP%" --ignore-cvt-stamp
exit /b %ERRORLEVEL%
