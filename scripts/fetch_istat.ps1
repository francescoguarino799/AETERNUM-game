# Downloads the ISTAT reference boundaries listed in data/reference/sources.json,
# verifies the archive (SHA-256), extracts it into data/reference/raw/<id>/ and
# writes derived WGS84 GeoJSON copies to data/reference/build/<id>/ for the
# province editor. The original files are never modified.
#   powershell -ExecutionPolicy Bypass -File scripts\fetch_istat.ps1 [-Preset release]
param([string]$Preset = "release")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$root = Split-Path -Parent $PSScriptRoot
$manifest = Get-Content (Join-Path $root "data\reference\sources.json") -Raw -Encoding UTF8 | ConvertFrom-Json
$tool = Join-Path $root "build\$Preset\bin\aeternum_provinces.exe"
if (-not (Test-Path $tool)) { throw "build the tools first (scripts\build.ps1): $tool not found" }

foreach ($dataset in $manifest.datasets) {
    $raw = Join-Path $root "data\reference\raw\$($dataset.id)"
    $out = Join-Path $root "data\reference\build\$($dataset.id)"
    New-Item -ItemType Directory -Force $raw, $out | Out-Null
    $zip = Join-Path $raw ([System.IO.Path]::GetFileName($dataset.url))
    $valid = (Test-Path $zip) -and ((Get-FileHash $zip -Algorithm SHA256).Hash.ToLower() -eq $dataset.sha256)
    if (-not $valid) {
        Invoke-WebRequest $dataset.url -OutFile $zip
        $actual = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
        if ($actual -ne $dataset.sha256) {
            Remove-Item $zip
            throw "MISMATCH $($dataset.id): expected $($dataset.sha256), got $actual"
        }
        Write-Output "fetched  $($dataset.id) ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB, sha256 ok)"
    } else {
        Write-Output "ok       $($dataset.id) (sha256 ok)"
    }
    Expand-Archive -Path $zip -DestinationPath $raw -Force
    foreach ($layer in $dataset.layers) {
        & $tool import-reference --root $root --shp (Join-Path $raw $layer.shp) --out (Join-Path $out "$($layer.id).geojson") `
            --source $dataset.source --id-field $layer.id_field --name-field $layer.name_field
        if ($LASTEXITCODE -ne 0) { throw "import-reference failed for $($dataset.id)/$($layer.id)" }
    }
}
