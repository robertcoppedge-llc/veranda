@echo off
rem x16push: push a build to Veranda Dev on the X16 (tools/wifi/x16push.py; -h for help).
rem   x16push 192.168.4.77 build\SNAKE.PRG --run --fetch-result
"C:\Python314\python.exe" "%~dp0x16push.py" %*
exit /b %ERRORLEVEL%
