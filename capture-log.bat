@echo off
rem Captures the mod's log to logs\<timestamp>.txt. Close Windhawk's log window first.
net session >nul 2>&1 || (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\capture-log.ps1" %*
if errorlevel 1 pause
