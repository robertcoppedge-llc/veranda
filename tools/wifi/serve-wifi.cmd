@echo off
rem Build the Veranda package for the X16 (the 1.0.8 release plus Veranda Wi-Fi from this branch) and serve it
rem to Veranda Update on port 8644 until you close this terminal or press Ctrl+C. On the X16: Veranda Update,
rem Settings > Source..., "a PC on my network", this laptop's address and :8644 (printed below). See
rem docs/wifi-phase3-notes.md. Windows Python serves it (a server inside WSL would not be on the LAN).
rem   serve-wifi.cmd [--no-build]      --no-build: use the last build's program
setlocal
set "REPO=%~dp0..\.."
wsl -d Ubuntu --cd "%REPO%" bash tools/wifi/serve-package.sh %*
if errorlevel 1 exit /b 1
echo.
echo Address candidates for this laptop:
ipconfig | findstr /C:"IPv4"
echo.
"C:\Python314\python.exe" "%REPO%\build\wifi-serve\PC\update_server.py" "%REPO%\build\wifi-serve" --port 8644
