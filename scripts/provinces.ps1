# Runs the province tool from the latest build:
#   powershell -ExecutionPolicy Bypass -File scripts\provinces.ps1 validate [--set ID] [--report FILE]
#   powershell -ExecutionPolicy Bypass -File scripts\provinces.ps1 generate --set ID [--dry-run]
#   ... (see docs/provinces.md for every command)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$exe = $null
foreach ($preset in @("release", "debug", "ci")) {
    $candidate = Join-Path $root "build\$preset\bin\aeternum_provinces.exe"
    if (Test-Path $candidate) { $exe = $candidate; break }
}
if (-not $exe) { Write-Error "aeternum_provinces not built: run scripts\build.ps1 first"; exit 2 }
& $exe @args --root $root
exit $LASTEXITCODE
