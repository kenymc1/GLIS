@echo off
rem Builds GLIS on this PC and installs it. Asks for administrator access because
rem plugins go in C:\Program Files\Common Files\VST3, the folder Ableton Live scans.
net session >nul 2>&1
if %errorlevel% equ 0 goto run
powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
exit /b
:run
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0installer\windows\install_glis.ps1"
