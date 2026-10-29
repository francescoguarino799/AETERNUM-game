# One command from a clean checkout to a verified build on Windows:
#   powershell -ExecutionPolicy Bypass -File scripts\build.ps1 [-Preset release] [-SkipData] [-SkipTests] [-SkipSmoke]
#
#   1. uses the portable toolchain in .toolchain\ when present (setup_toolchain.ps1)
#   2. configures and builds with CMake presets
#   3. validates sources, provenance and verified province geometries
#   4. fetches Natural Earth (verified), runs the importer when out of date,
#      validates the provinces against the real land, then checks the data:
#      historical dataset, world_1444 reproducible, heraldry, sea network
#   5. runs the test suite and an offscreen render smoke test
param(
    [string]$Preset = "release",
    [switch]$SkipData,
    [switch]$SkipTests,
    [switch]$SkipSmoke
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$toolchain = Join-Path $root ".toolchain"
if (Test-Path $toolchain) {
    $env:PATH = "$toolchain\cmake-4.4.4-windows-x86_64\bin;$toolchain\llvm-mingw-20261006-ucrt-x86_64\bin;$toolchain;$env:PATH"
    $env:CC = "clang"
    $env:CXX = "clang++"
}

function Step([string]$name, [scriptblock]$body) {
    Write-Output "== $name"
    & $body
    if ($LASTEXITCODE -ne 0) { throw "$name failed (exit $LASTEXITCODE)" }
}

# Province validation: 0 clean, 3 only non-blocking findings (warnings,
# review; docs/topology.md), 1 blocking errors.
function ValidateStep([string]$name, [scriptblock]$body) {
    Write-Output "== $name"
    & $body
    if ($LASTEXITCODE -eq 3) { Write-Output "   non-blocking findings: see build\reports\provinces\validate.md"; $global:LASTEXITCODE = 0 }
    if ($LASTEXITCODE -ne 0) { throw "$name failed (exit $LASTEXITCODE)" }
}

$bin = Join-Path $root "build\$Preset\bin"
$provinceReport = Join-Path $root "build\reports\provinces\validate.txt"
Step "configure" { cmake --preset $Preset }
Step "build" { cmake --build --preset $Preset }
Step "validate sources and provenance" { & (Join-Path $bin "aeternum_validate.exe") --root $root }
Step "verified province geometries unchanged" { & (Join-Path $bin "aeternum_provinces.exe") check-verified --root $root }
if (-not $SkipData) {
    Step "fetch Natural Earth" { powershell -ExecutionPolicy Bypass -File (Join-Path $root "scripts\fetch_natural_earth.ps1") }
    Step "import" { & (Join-Path $bin "aeternum_import.exe") --root $root }
    Step "terrain images" { & (Join-Path $bin "aeternum_import.exe") terrain --root $root }
    ValidateStep "validate provinces" { & (Join-Path $bin "aeternum_provinces.exe") validate --root $root --report $provinceReport }
    # Data consistency (docs/history.md, docs/heraldry.md, docs/seas.md): the
    # historical dataset validates; world_1444 is rebuilt from it and compared
    # with the versioned files, nothing is written (exit 3 on any difference);
    # heraldry files match their registry, sources and licences; the saved sea
    # network matches what the geometries give.
    Step "validate historical dataset" { & (Join-Path $bin "aeternum_history.exe") validate --root $root }
    Step "world_1444 reproducible from the dataset" { & (Join-Path $bin "aeternum_history.exe") build --root $root --check }
    Step "heraldry files, provenance and licences" { & (Join-Path $bin "aeternum_heraldry.exe") check --root $root }
    # The registry is rebuilt from the versioned inputs, without network, and
    # compared with the checked-in files (docs/heraldry.md). Needs Node.js.
    if (Get-Command node -ErrorAction SilentlyContinue) {
        Step "heraldry pipeline reproducible" { node (Join-Path $root "scripts\heraldry\build.js") $root --offline --check }
    } else {
        Write-Output "== heraldry pipeline reproducible: NOT CHECKED (node not found)"
    }
    ValidateStep "sea network matches the geometries" { & (Join-Path $bin "aeternum_provinces.exe") navigation --verify --root $root }
}
if (-not $SkipTests) {
    Step "unit and integration tests" { ctest --preset $Preset }
    if (-not $SkipData -and -not $SkipSmoke) {
        # Needs OpenGL 3.3: skip on machines without a GPU (e.g. Windows CI runners).
        New-Item -ItemType Directory -Force (Join-Path $root "build\shots") | Out-Null
        Step "render smoke test" { & (Join-Path $bin "aeternum.exe") --root $root --screenshot (Join-Path $root "build\shots\smoke.bmp") }
    }
}
Write-Output "Done. Run the game with: $bin\aeternum.exe"
