@echo off
rem JabulaniNX 0.9.99: gets the installer's program from github.com/MisterARP/JabulaniNX and starts it.
rem It uses the folder JabulaniNX of the drive with the most free space, needs no administrator rights and installs nothing in
rem Windows. Python and the Switch compiler go in that folder too: delete it and nothing is left.
chcp 65001 >nul
title JabulaniNX
set "VERSION=0.9.99"
set "D="
for /f "delims=" %%d in ('powershell -NoProfile -ExecutionPolicy Bypass -Command "$r = Get-CimInstance Win32_LogicalDisk -Filter 'DriveType=3'; $o = $r | Where-Object { Test-Path ($_.DeviceID + '\JabulaniNX\installer\install.py') } | Select-Object -First 1; if (-not $o) { $o = $r | Sort-Object FreeSpace -Descending | Select-Object -First 1 }; $o.DeviceID"') do set "D=%%d"
if not defined D set "D=%SystemDrive%"
set "DIR=%D%\JabulaniNX"
echo Folder: %DIR%
if not exist "%DIR%\out\downloads" mkdir "%DIR%\out\downloads" || goto failed
cd /d "%DIR%" || goto failed
if exist "out\version.txt" findstr /x /c:"%VERSION%" out\version.txt >nul && goto run
echo Getting the installer...
curl.exe -fL --retry 3 -# -o out\downloads\source.zip https://github.com/MisterARP/JabulaniNX/archive/refs/heads/main.zip || goto failed
rem Only this project's own source folders: the compiled files, the tools and the result stay for the next build.
for %%f in (cmake config installer patches src tools web) do if exist "%%f" rmdir /s /q "%%f"
"%SystemRoot%\System32\tar.exe" -xf out\downloads\source.zip --strip-components=1 || goto failed
>out\version.txt echo %VERSION%
:run
call "Install JabulaniNX.bat"
exit /b
:failed
echo.
echo The download failed. Check your connection and open this file again.
pause
exit /b 1
