# Superseded: the climatology now comes from CHELSA V2.1 (scripts/fetch_chelsa). The import does not read these files.
# Downloads the ERA5-Land fields of the monthly climatology 1991-2020 from the
# Copernicus Climate Data Store (docs/environment.md) into
# data/geo/raw/environment/era5_land/ (not in the repository):
#   monthly_MM.grib  2m temperature and total precipitation, monthly averaged
#   hours_MM.grib    2m temperature, monthly averaged by hour of day, every 3 hours
# Requires a personal CDS account: accept the dataset's licence on its page, then
# put the token in the file %USERPROFILE%\.cdsapirc ("key: <token>") or in the
# environment variable CDSAPI_KEY. The token is sent only to the CDS and never
# printed. About 18 GB; the CDS queue can take hours. Files already there are kept.
#   powershell -ExecutionPolicy Bypass -File scripts\fetch_era5_land.ps1 [-WhatIf]
param([switch]$WhatIf, [int]$PollSeconds = 60)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root "data\geo\raw\environment\era5_land"
$base = "https://cds.climate.copernicus.eu/api/retrieve/v1"
$dataset = "reanalysis-era5-land-monthly-means"
$years = 1991..2020 | ForEach-Object { "$_" }
$hours = @("00:00", "03:00", "06:00", "09:00", "12:00", "15:00", "18:00", "21:00")
$estimateBytes = 12 * (300MB + 1200MB)

$jobs = @()
foreach ($m in 1..12) {
    $mm = "{0:D2}" -f $m
    $jobs += @{ file = "monthly_$mm.grib"; body = @{ product_type = @("monthly_averaged_reanalysis"); variable = @("2m_temperature", "total_precipitation"); year = $years; month = @($mm); time = @("00:00"); data_format = "grib"; download_format = "unarchived" } }
    $jobs += @{ file = "hours_$mm.grib"; body = @{ product_type = @("monthly_averaged_reanalysis_by_hour_of_day"); variable = @("2m_temperature"); year = $years; month = @($mm); time = $hours; data_format = "grib"; download_format = "unarchived" } }
}
New-Item -ItemType Directory -Force $dir | Out-Null
$todo = @($jobs | Where-Object { -not (Test-Path (Join-Path $dir $_.file)) })
Write-Output ("{0} files of {1} to fetch, about {2:N1} GB in all" -f $todo.Count, $jobs.Count, ($estimateBytes / 1GB))
$free = (Get-PSDrive -Name ((Resolve-Path $dir).Path.Substring(0, 1))).Free
if ($free -lt 2 * $estimateBytes) { throw ("not enough disk space: {0:N1} GB free" -f ($free / 1GB)) }
if ($WhatIf) { exit 0 }

$token = $env:CDSAPI_KEY
$rc = Join-Path $env:USERPROFILE ".cdsapirc"
if (-not $token -and (Test-Path $rc)) {
    foreach ($line in Get-Content $rc) { if ($line -match '^\s*key\s*:\s*(\S+)') { $token = $Matches[1] } }
}
if (-not $token) { throw "no CDS token: create an account on cds.climate.copernicus.eu, accept the licence of $dataset, then write 'key: <token>' in $rc" }
$headers = @{ "PRIVATE-TOKEN" = $token }

foreach ($job in $todo) {
    $target = Join-Path $dir $job.file
    Write-Output ("request  {0}" -f $job.file)
    $submit = Invoke-RestMethod -Method Post -Uri "$base/processes/$dataset/execution" -Headers $headers -ContentType "application/json" -Body (@{ inputs = $job.body } | ConvertTo-Json -Depth 5)
    $id = $submit.jobID
    while ($true) {
        Start-Sleep -Seconds $PollSeconds
        $state = Invoke-RestMethod -Uri "$base/jobs/$id" -Headers $headers
        if ($state.status -eq "successful") { break }
        if ($state.status -in @("failed", "rejected", "dismissed")) { throw ("{0}: the CDS answered {1}" -f $job.file, $state.status) }
    }
    $results = Invoke-RestMethod -Uri "$base/jobs/$id/results" -Headers $headers
    $href = $results.asset.value.href
    & curl.exe -fsSL --retry 3 -o "$target.part" $href
    if ($LASTEXITCODE -ne 0) { throw ("download failed: {0}" -f $job.file) }
    Move-Item -Force "$target.part" $target
    Write-Output ("fetched  {0} ({1:N0} MB, SHA-256 {2})" -f $job.file, ((Get-Item $target).Length / 1MB), (Get-FileHash $target -Algorithm SHA256).Hash.ToLower())
}
Write-Output "ERA5-Land complete in $dir; now run aeternum_import environment"
