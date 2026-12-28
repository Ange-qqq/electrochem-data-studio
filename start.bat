@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"

set "EDS=%~dp0eds.exe"
if not exist "%EDS%" set "EDS=%~dp0build\eds.exe"
if not exist "%EDS%" (
  echo [EDS] 未找到 eds.exe：请把 start.bat 放在含 eds.exe 的发布目录，或先在源码目录运行 scripts\build.bat。
  echo [EDS] eds.exe not found: run scripts\build.bat first, or run start.bat from the release folder.
  pause
  exit /b 1
)

set "PORT=8765"
if not "%~1"=="" set "PORT=%~1"

if not defined EDS_NO_BROWSER start "" powershell -NoProfile -WindowStyle Hidden -Command "Start-Sleep -Milliseconds 800; Start-Process 'http://127.0.0.1:%PORT%/'" >nul 2>nul

"%EDS%" serve --port %PORT% --web "%~dp0web"
if errorlevel 1 pause
endlocal
