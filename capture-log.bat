@echo off
rem Captures the mod's log to logs\<timestamp>.txt. Close Windhawk's log window first.
rem fltmc needs administrator rights only (net session also needs the Server service).
fltmc >nul 2>&1 && goto elevated
if "%~1"=="--elevated" (
    echo Administrator rights were not granted.
    pause
    exit /b 1
)
powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -ArgumentList '--elevated' -Verb RunAs"
exit /b
:elevated
if "%~1"=="--elevated" shift
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\capture-log.ps1" %1 %2 %3 %4 %5 %6 %7 %8 %9
if errorlevel 1 pause
