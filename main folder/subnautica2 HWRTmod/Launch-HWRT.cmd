@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Modding\HWRT\Launch-HWRT.ps1" %*
if errorlevel 1 pause
