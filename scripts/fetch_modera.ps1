# Same as fetch_modera.sh: ModE-RA ensemble mean and spread of 2 m temperature and
# precipitation, and the spread of its prior ModE-Sim, into
# data/geo/raw/environment/modera/ (docs/environment.md). Six NetCDF files, about
# 3.1 GB, from the public NOAA NCEI paleoclimate archive: no
# account, no token. The WDCC holds the same set behind a login. Interrupted, it
# resumes where it stopped.
#   powershell -ExecutionPolicy Bypass -File scripts\fetch_modera.ps1
# Then aeternum_import verify-modera checks them and pins them in data/geo/modera.lock.
param([string]$Dir = "")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Dir) { $Dir = Join-Path $root "data\geo\raw\environment\modera" }
$Dir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Dir)
New-Item -ItemType Directory -Force $Dir | Out-Null
$base = "https://www.ncei.noaa.gov/pub/data/paleo/gcmoutput/ModE"
foreach ($variable in @("temp2", "totprec")) {
    $wanted = @(
        @("ModE-RA/ensstat", "ModE-RA_ensmean_${variable}_anom_wrt_1901-2000_1421-2008_mon.nc"),
        @("ModE-RA/ensstat", "ModE-RA_ensstd_${variable}_anom_wrt_1901-2000_1421-2008_mon.nc"),
        @("ModE-Sim", "ModE-Sim_ensstd_${variable}_anom_wrt_1901-2000_1421-2008_mon.nc")
    )
    foreach ($item in $wanted) {
        $name = $item[1]
        $target = Join-Path $Dir $name
        if (Test-Path $target) { continue }
        & curl.exe -fsS --retry 5 --retry-delay 5 --connect-timeout 30 -C - -o "$target.part" "$base/$($item[0])/$name"
        if ($LASTEXITCODE -ne 0) { throw "curl failed ($LASTEXITCODE), run the script again to resume: $name" }
        Move-Item -Force "$target.part" $target
        Write-Host "fetched $name"
    }
}
