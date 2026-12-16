@echo off
rem JabulaniNX: runs the ReXGlue code generator on config/codegen/jabulani_manifest.toml.
rem   tools\codegen.bat [<rexglue.exe>] [<log file>]
rem The default rexglue.exe is the one the reNut base's SDK builds (third_party/renut_nx_ultimate_base/sdk/out/win-amd64).
rem REXGLUE_DUMP_IMAGE makes it write the unpacked images to out/ (game data: never committed).
setlocal
set "ROOT=%~dp0.."
set "REX=%~1"
if "%REX%"=="" set "REX=%ROOT%\third_party\renut_nx_ultimate_base\sdk\out\win-amd64\rexglue.exe"
set "LOG=%~2"
if "%LOG%"=="" set "LOG=%ROOT%\out\codegen.log"
if not exist "%ROOT%\out" mkdir "%ROOT%\out"
set "REXGLUE_DUMP_IMAGE=%ROOT%\out\jabulani_image.bin"
cd /d "%ROOT%\config\codegen" || exit /b 1
"%REX%" codegen --ignore-stamp jabulani_manifest.toml > "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
findstr /i /c:"unresolved" /c:"error" /c:"Codegen summary" "%LOG%"
exit /b %CODE%
