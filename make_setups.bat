@echo off
rem GMT - uc derleme icin Qt Installer Framework setup'lari (setups\ klasorune)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0installer\make_setups.ps1" || exit /b 1
echo SETUP'LAR HAZIR: %~dp0setups
