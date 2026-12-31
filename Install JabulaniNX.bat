@echo off
rem The installer's program, with a Python of its own in out\py: nothing is installed in Windows.
chcp 65001 >nul
title JabulaniNX
cd /d "%~dp0"
set "PY=out\py\tools\python.exe"
if exist "%PY%" goto run
echo Getting Python...
if not exist out\downloads mkdir out\downloads
if exist out\py rmdir /s /q out\py
mkdir out\py
curl.exe -fL --retry 3 -# -o out\downloads\python.zip https://api.nuget.org/v3-flatcontainer/python/3.13.17/python.3.13.17.nupkg || goto failed
certutil -hashfile out\downloads\python.zip SHA256 | findstr /i dce409744b088f94c6e37ba41f8100c384c27e029e843237364c602d30d475e5 >nul || goto failed
"%SystemRoot%\System32\tar.exe" -xf out\downloads\python.zip -C out\py tools || goto failed
:run
"%PY%" installer\install.py %*
if errorlevel 1 pause
exit /b
:failed
if exist out\py rmdir /s /q out\py
echo.
echo The download failed. Check your connection and open this file again.
pause
exit /b 1
