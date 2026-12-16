# JabulaniNX: extracts your own 2010 FIFA World Cup South Africa (Xbox 360) ISO into game/
# and checks that both XEXs are the ones the manifest expects.
#
#   powershell -File tools/extract_iso.ps1 -Iso "<path to your .iso>" [-ExtractXiso <extract-xiso.exe>]
#
# extract-xiso: https://github.com/XboxDev/extract-xiso (or alex-free's fork). Under MSYS2 MINGW64 build it with
#   gcc -std=gnu99 -O2 -DVERSION=\"v1.0\" -o extract-xiso.exe extract-xiso.c -static
param(
    [Parameter(Mandatory = $true)][string]$Iso,
    [string]$ExtractXiso = "extract-xiso.exe"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$dest = Join-Path $root "game"

if (-not (Test-Path $Iso)) { throw "ISO not found: $Iso" }
New-Item -ItemType Directory -Force $dest | Out-Null
& $ExtractXiso -x -d $dest $Iso
if ($LASTEXITCODE -ne 0) { throw "extract-xiso failed ($LASTEXITCODE)" }

python -I (Join-Path $PSScriptRoot "xex_check.py") $dest
exit $LASTEXITCODE
