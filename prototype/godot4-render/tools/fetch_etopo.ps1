# Downloads the ETOPO 2022 elevation of the prototype's region (Europe and the
# Mediterranean, -10..30 E, 34..56 N) from NOAA's ERDDAP server as ESRI ASCII
# grids, 60 and 30 arc-seconds, west and east of the prime meridian (the
# dataset's longitudes run 0..360). Licence: the dataset's "license" attribute
# (free use and redistribution, no warranty); saved next to the data.
#   powershell -ExecutionPolicy Bypass -File tools\fetch_etopo.ps1 [-Only60]
param([switch]$Only60)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$root = Split-Path -Parent $PSScriptRoot
$raw = Join-Path $root ".data\raw"
New-Item -ItemType Directory -Force $raw | Out-Null
$base = "https://oceanwatch.pifsc.noaa.gov/erddap/griddap"
$sets = @(@{ id = "ETOPO_2022_v1_60s"; prefix = "etopo" })
if (-not $Only60) { $sets += @{ id = "ETOPO_2022_v1_30s"; prefix = "etopo30" } }
foreach ($s in $sets) {
    $parts = @(@{ name = "w"; lon = "(350):1:(359.999)" }, @{ name = "e"; lon = "(0):1:(30)" })
    foreach ($p in $parts) {
        $file = Join-Path $raw ("{0}_{1}.asc" -f $s.prefix, $p.name)
        if (Test-Path $file) { Write-Output "ok       $file"; continue }
        $url = "$base/$($s.id).esriAscii?z%5B(34):1:(56)%5D%5B$($p.lon)%5D"
        Invoke-WebRequest $url -OutFile $file
        Write-Output ("fetched  {0} ({1:N1} MB, SHA-256 {2})" -f $file, ((Get-Item $file).Length / 1MB), (Get-FileHash $file -Algorithm SHA256).Hash.ToLower())
    }
    Invoke-WebRequest "https://oceanwatch.pifsc.noaa.gov/erddap/info/$($s.id)/index.json" -OutFile (Join-Path $raw ("{0}_info.json" -f $s.prefix))
}
Write-Output "ETOPO 2022 extracts in $raw"
