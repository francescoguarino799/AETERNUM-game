# Downloads the Natural Earth datasets listed in data/geo/sources.json into
# data/geo/raw/ and verifies each file against the git blob hash of the pinned
# upstream tag. Files already present and valid are not downloaded again.
#   powershell -ExecutionPolicy Bypass -File scripts\fetch_natural_earth.ps1
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$root = Split-Path -Parent $PSScriptRoot
$manifest = Get-Content (Join-Path $root "data\geo\sources.json") -Raw | ConvertFrom-Json
$raw = Join-Path $root "data\geo\raw"
New-Item -ItemType Directory -Force $raw | Out-Null

function Get-GitBlobSha1([string]$path) {
    $bytes = [System.IO.File]::ReadAllBytes($path)
    $header = [System.Text.Encoding]::ASCII.GetBytes("blob $($bytes.Length)`0")
    $sha = [System.Security.Cryptography.SHA1]::Create()
    $sha.TransformBlock($header, 0, $header.Length, $null, 0) | Out-Null
    $sha.TransformFinalBlock($bytes, 0, $bytes.Length) | Out-Null
    return ([System.BitConverter]::ToString($sha.Hash) -replace "-", "").ToLower()
}

$failed = 0
foreach ($dataset in $manifest.datasets) {
    $target = Join-Path $raw $dataset.file
    if ((Test-Path $target) -and ((Get-GitBlobSha1 $target) -eq $dataset.git_blob_sha1)) {
        Write-Output ("ok       {0}" -f $dataset.file)
        continue
    }
    Invoke-WebRequest ($manifest.base_url + $dataset.file) -OutFile $target
    $actual = Get-GitBlobSha1 $target
    if ($actual -ne $dataset.git_blob_sha1) {
        Write-Output ("MISMATCH {0}: expected {1}, got {2}" -f $dataset.file, $dataset.git_blob_sha1, $actual)
        Remove-Item $target
        $failed++
    } else {
        Write-Output ("fetched  {0} ({1:N1} MB)" -f $dataset.file, ((Get-Item $target).Length / 1MB))
    }
}
if ($failed -gt 0) { throw "$failed dataset(s) failed verification" }
Write-Output "Natural Earth $($manifest.version): all datasets verified in $raw"

# Rasters of the physical map (data/geo/rasters.json, docs/cartography.md): each
# zip checked by SHA-256, then unpacked into its own folder raster/<id>/.
$rasters = Get-Content (Join-Path $root "data\geo\rasters.json") -Raw | ConvertFrom-Json
$rasterDir = Join-Path $raw "raster"
New-Item -ItemType Directory -Force $rasterDir | Out-Null
foreach ($r in $rasters.datasets) {
    $zip = Join-Path $rasterDir $r.file
    $ok = (Test-Path $zip) -and ((Get-FileHash $zip -Algorithm SHA256).Hash.ToLower() -eq $r.sha256)
    if (-not $ok) {
        Invoke-WebRequest ($rasters.base_url + $r.file) -OutFile $zip
        $actual = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
        if ($actual -ne $r.sha256) {
            Remove-Item $zip
            throw ("MISMATCH {0}: expected {1}, got {2}" -f $r.file, $r.sha256, $actual)
        }
        Write-Output ("fetched  {0} ({1:N1} MB)" -f $r.file, ((Get-Item $zip).Length / 1MB))
    } else {
        Write-Output ("ok       {0}" -f $r.file)
    }
    $dest = Join-Path $rasterDir $r.id
    $tif = Get-ChildItem -Path $dest -Recurse -Filter ($r.id + ".tif") -ErrorAction SilentlyContinue
    if (-not $tif) {
        New-Item -ItemType Directory -Force $dest | Out-Null
        Expand-Archive -Path $zip -DestinationPath $dest -Force
        Write-Output ("unpacked {0}" -f $r.id)
    }
}
Write-Output "Natural Earth rasters: all verified in $rasterDir"
