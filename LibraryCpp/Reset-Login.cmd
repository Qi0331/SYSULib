@echo off
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0Reset-Login.ps1"
pause
