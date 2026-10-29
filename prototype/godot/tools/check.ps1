# Full local verification on Windows: import, compile check, unit tests, smoke test.
#   powershell -ExecutionPolicy Bypass -File tools\check.ps1
# Set $env:GODOT to use a different Godot executable.
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content (Join-Path $root "tools\godot_version.txt") -Raw).Trim()
$godot = $env:GODOT
if (-not $godot) { $godot = Join-Path $root ".godot-bin\Godot_v${version}_win64_console.exe" }
if (-not (Test-Path $godot)) { throw "Godot not found at $godot. Run tools\setup_godot.ps1 first." }

function Invoke-Step([string]$name, [string[]]$arguments) {
    Write-Output "== $name"
    & $godot @arguments
    if ($LASTEXITCODE -ne 0) { throw "$name failed (exit $LASTEXITCODE)" }
}

Invoke-Step "import" @("--headless", "--path", $root, "--import")
Invoke-Step "compile check" @("--headless", "--path", $root, "-s", "res://tools/check_scripts.gd")
Invoke-Step "unit tests" @("--headless", "--path", $root, "-s", "res://tests/run_tests.gd")
Invoke-Step "smoke test" @("--headless", "--fixed-fps", "60", "--path", $root, "-s", "res://tools/smoke_test.gd")
Write-Output "All checks passed."
