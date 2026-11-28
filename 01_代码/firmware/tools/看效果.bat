@echo off
pushd "%~dp0"
chcp 65001 >nul
set PYTHONUTF8=1
set PY=C:\Users\lzq19\AppData\Local\Programs\Python\Python312\python.exe
if exist "%PY%" ( "%PY%" pill_sim.py ) else ( python pill_sim.py )
echo.
pause
