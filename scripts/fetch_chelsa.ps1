# Same as fetch_chelsa.sh: CHELSA V2.1 monthly, 1991-2020, into
# data/geo/raw/environment/chelsa_monthly/ (docs/environment.md). tas, tasmin,
# tasmax, pr: 1440 Cloud Optimized GeoTIFFs, 236 GB whole, of which only the start
# is taken: the header and the overviews up to the 2' one the import reads (about
# 26 GB), by HTTP Range. Public files: no account, no token. One file at a time;
# interrupted, it resumes where it stopped.
#   powershell -ExecutionPolicy Bypass -File scripts\fetch_chelsa.ps1
# Requires: curl.exe, an aeternum_import built (for its cog-prefix command).
param(
    [string[]]$Var = @("tas", "tasmin", "tasmax", "pr"),
    [int]$FirstYear = 1991,
    [int]$LastYear = 2020,
    [string]$Dir = "",
    [string]$Import = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Dir) { $Dir = Join-Path $root "data\geo\raw\environment\chelsa_monthly" }
# Absolute: [System.IO.File] below does not follow the location of the session.
$Dir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Dir)
$base = "https://os.unil.cloud.switch.ch/chelsa02/chelsa/global/monthly"
$level = 2  # the 2' overview, EnvironmentOptions::climate_grid in the importer
if (-not $Import) {
    foreach ($candidate in @("build\release\bin\aeternum_import.exe", "build\ci\bin\aeternum_import.exe")) {
        if (Test-Path (Join-Path $root $candidate)) { $Import = Join-Path $root $candidate; break }
    }
}
if (-not $Import) { throw "aeternum_import not found: build it first, or pass -Import" }

function Invoke-Curl([string[]]$Arguments) {
    & curl.exe -fsS --retry 5 --retry-delay 5 --connect-timeout 30 @Arguments
    if ($LASTEXITCODE -ne 0) { throw "curl failed ($LASTEXITCODE), run the script again to resume: $($Arguments[-1])" }
}

$done = 0
foreach ($v in $Var) {
    foreach ($y in $FirstYear..$LastYear) {
        foreach ($m in 1..12) {
            $name = "CHELSA_{0}_{1:d2}_{2}_V.2.1.tif" -f $v, $m, $y
            $folder = Join-Path $Dir "$v\$y"
            $target = Join-Path $folder $name
            $done++
            if (Test-Path $target) { continue }
            New-Item -ItemType Directory -Force $folder | Out-Null
            $url = "$base/$v/$y/$name"
            $head = "$target.head"
            $part = "$target.part"
            Invoke-Curl @("-r", "0-131071", "-o", $head, $url)
            $end = [int64](& $Import cog-prefix $head $level)
            if ($LASTEXITCODE -ne 0) { throw "$name has no overview $level" }
            Remove-Item $head
            $have = [int64]0
            if (Test-Path $part) { $have = (Get-Item $part).Length }
            if ($have -gt $end) { Remove-Item $part; $have = 0 }
            if ($have -lt $end) {
                $piece = "$target.piece"
                Invoke-Curl @("-r", "$have-$($end - 1)", "-o", $piece, $url)
                $out = [System.IO.File]::Open($part, [System.IO.FileMode]::Append)
                $in = [System.IO.File]::OpenRead($piece)
                $in.CopyTo($out)
                $in.Close()
                $out.Close()
                Remove-Item $piece
            }
            if ((Get-Item $part).Length -ne $end) { throw "$name has the wrong size" }
            Move-Item -Force $part $target
            Write-Host "fetched $done $name"
        }
    }
}
$count = (Get-ChildItem -Recurse -Filter *.tif $Dir).Count
Write-Host "CHELSA monthly: $count files in $Dir; now run aeternum_import verify-chelsa, then aeternum_import environment"
