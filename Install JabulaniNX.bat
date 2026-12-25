@echo off
chcp 65001 >nul
cd /d "%~dp0"
where py >nul 2>nul && (py -3 installer\install.py %*) || (python installer\install.py %*)
if errorlevel 1 pause
