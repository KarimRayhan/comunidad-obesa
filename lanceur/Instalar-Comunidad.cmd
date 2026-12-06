@echo off
setlocal
powershell.exe -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0Instalar-Amigos.ps1" -Interactivo
if errorlevel 1 pause
