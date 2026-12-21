@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-reaper-extension.ps1"
echo.
pause