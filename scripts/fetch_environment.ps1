# Downloads the sources of the geographic environment (data/geo/environment_sources.json,
# docs/environment.md) into data/geo/raw/environment/ (not in the repository).
#
#   1. ETOPO 2022 30", Koppen-Geiger 2018, GRWL: each file checked by SHA-256,
#      the needed members of the archives unpacked.
#   2. The tiles of the plan written by `aeternum_import environment`
#      (data/geo/build/environment_tiles.txt): Copernicus GLO-90 tiles of the
#      mountain borders, and the WorldCover tiles of the provinces, of which only
#      the first bytes are fetched, up to the overview the import reads (about
#      1/250 of each file). Tiles the providers do not have (sea) are listed in
#      absent.txt; every tile fetched is pinned in data/geo/environment_tiles.lock
#      (name, bytes, SHA-256), checked again on later runs.
#
# The plan exists only after a first import, so the full sequence is:
#   powershell -ExecutionPolicy Bypass -File scripts\fetch_environment.ps1
#   aeternum_import environment
#   powershell -ExecutionPolicy Bypass -File scripts\fetch_environment.ps1
#   aeternum_import environment
# Requires curl.exe (Windows 10 1803 or later) for ranged and parallel downloads.
param(
    [string]$Importer = "",       # aeternum_import.exe (found in build\release or build\ci when empty)
    [int]$Parallel = 8,           # simultaneous downloads
    [switch]$SkipTiles            # only the fixed files
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$root = Split-Path -Parent $PSScriptRoot
$manifest = Get-Content (Join-Path $root "data\geo\environment_sources.json") -Raw | ConvertFrom-Json
$raw = Join-Path $root "data\geo\raw\environment"
New-Item -ItemType Directory -Force $raw | Out-Null
$curl = (Get-Command curl.exe -ErrorAction SilentlyContinue).Source
if (-not $curl) { throw "curl.exe not found (Windows 10 1803 or later ships it)" }

function Get-Sha256([string]$path) { return (Get-FileHash $path -Algorithm SHA256).Hash.ToLower() }

function Assert-Space([double]$bytes, [string]$what) {
    $drive = Get-PSDrive -Name ((Resolve-Path $raw).Path.Substring(0, 1))
    if ($drive.Free -lt 2 * $bytes) {
        throw ("not enough disk space for {0}: {1:N1} GB needed (twice the download), {2:N1} GB free" -f $what, (2 * $bytes / 1GB), ($drive.Free / 1GB))
    }
}

# ------------------------------------------------------------------ fixed files
foreach ($d in $manifest.datasets) {
    if (-not $d.file) { continue }
    $target = Join-Path $raw $d.file
    New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
    $pending = $d.sha256 -eq "PENDING"
    if ((Test-Path $target) -and ($pending -or (Get-Sha256 $target) -eq $d.sha256)) {
        Write-Output ("ok       {0}" -f $d.file)
    } else {
        Assert-Space $d.bytes $d.file
        & $curl -fsSL --retry 3 -o "$target.part" $d.url
        if ($LASTEXITCODE -ne 0) { throw ("download failed: {0}" -f $d.url) }
        Move-Item -Force "$target.part" $target
        $actual = Get-Sha256 $target
        if (-not $pending -and $actual -ne $d.sha256) {
            Remove-Item $target
            throw ("MISMATCH {0}: expected {1}, got {2}" -f $d.file, $d.sha256, $actual)
        }
        Write-Output ("fetched  {0} ({1:N1} MB, SHA-256 {2})" -f $d.file, ((Get-Item $target).Length / 1MB), $actual)
    }
    if ($pending) { Write-Output ("WARNING  {0}: no SHA-256 pinned in the manifest yet; computed {1}" -f $d.file, (Get-Sha256 $target)) }
    if ($d.extract) {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $dir = Split-Path -Parent $target
        $zip = [System.IO.Compression.ZipFile]::OpenRead($target)
        try {
            foreach ($member in $d.extract) {
                $out = Join-Path $dir $member
                if (Test-Path $out) { continue }
                $entry = $zip.Entries | Where-Object { $_.Name -eq $member } | Select-Object -First 1
                if (-not $entry) { throw ("{0} has no member {1}" -f $d.file, $member) }
                [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $out)
                Write-Output ("unpacked {0}" -f $member)
            }
        } finally { $zip.Dispose() }
    }
}
if ($SkipTiles) { exit 0 }

# ------------------------------------------------------------------ tiles of the plan
$plan = Join-Path $root "data\geo\build\environment_tiles.txt"
if (-not (Test-Path $plan)) {
    Write-Output "no tile plan yet: run aeternum_import environment, then this script again"
    exit 0
}
if (-not $Importer) {
    foreach ($c in @("build\release\bin\aeternum_import.exe", "build\ci\bin\aeternum_import.exe")) {
        if (Test-Path (Join-Path $root $c)) { $Importer = Join-Path $root $c; break }
    }
}
if (-not $Importer -or -not (Test-Path $Importer)) { throw "aeternum_import.exe not found: build it or pass -Importer" }

$lockPath = Join-Path $root "data\geo\environment_tiles.lock"
$lock = @{}
if (Test-Path $lockPath) {
    foreach ($line in Get-Content $lockPath) {
        if ($line -match '^(\S+) (\S+) (\d+) ([0-9a-f]{64})$') { $lock["$($Matches[1]) $($Matches[2])"] = @{ bytes = [int64]$Matches[3]; sha = $Matches[4] } }
    }
}
$glo = $manifest.datasets | Where-Object { $_.id -eq "copernicus_glo90" }
$wc = $manifest.datasets | Where-Object { $_.id -eq "esa_worldcover_2021" }

function Get-Absent([string]$dir) {
    $p = Join-Path $dir "absent.txt"
    if (Test-Path $p) { return @(Get-Content $p | Where-Object { $_ -and -not $_.StartsWith("#") }) } else { return @() }
}

# Runs curl on many (url, file, range) items at once; returns the HTTP code of each.
function Invoke-Batch($items) {
    $config = Join-Path $raw ".curl_batch.txt"
    $lines = @()
    foreach ($i in $items) {
        if ($lines.Count -gt 0) { $lines += 'next' }  # between transfers only: a final "next" without a URL is an error
        $lines += ('url = "{0}"' -f $i.url)
        $lines += ('output = "{0}"' -f ($i.file -replace '\\', '/'))
        if ($i.range) { $lines += ('range = "{0}"' -f $i.range) }
        $lines += 'write-out = "%{http_code} %{url}\n"'
    }
    Set-Content -Path $config -Value $lines -Encoding ASCII
    $result = & $curl -sL --retry 3 --parallel --parallel-max $Parallel -K $config
    Remove-Item $config
    $codes = @{}
    foreach ($r in $result) { if ($r -match '^(\d{3}) (.+)$') { $codes[$Matches[2]] = $Matches[1] } }
    return $codes
}

$tiles = @{ glo90 = @(); worldcover = @() }
foreach ($line in Get-Content $plan) {
    if ($line -match '^(glo90|worldcover) (\S+)$') { $tiles[$Matches[1]] += $Matches[2] }
}
# A tile is complete when it holds every block of the level the import reads
# (an interrupted transfer can still end with HTTP 200).
function Test-Complete([string]$file, [int]$level) {
    $end = & $Importer cog-prefix $file $level 2>$null
    return ($LASTEXITCODE -eq 0) -and ([int64]$end -le (Get-Item $file).Length)
}
foreach ($kind in @("glo90", "worldcover")) {
    $dir = Join-Path $raw $kind
    New-Item -ItemType Directory -Force $dir | Out-Null
    $level = if ($kind -eq "glo90") { 0 } else { [int]$wc.overview_level }
    foreach ($name in $tiles[$kind]) {
        $file = Join-Path $dir $name
        if ((Test-Path $file) -and -not (Test-Complete $file $level)) {
            Remove-Item $file
            $lock.Remove("$kind $name")
            Write-Output ("incomplete {0}: removed, fetched again" -f $name)
        }
    }
    $absent = Get-Absent $dir
    $todo = @($tiles[$kind] | Where-Object { -not (Test-Path (Join-Path $dir $_)) -and ($absent -notcontains $_) })
    Write-Output ("{0}: {1} tiles in the plan, {2} to fetch, {3} known absent" -f $kind, $tiles[$kind].Count, $todo.Count, $absent.Count)
    if ($todo.Count -gt 0) {
        $estimate = if ($kind -eq "glo90") { 5MB } else { 1MB }
        Assert-Space ($todo.Count * $estimate) "$($todo.Count) $kind tiles"
    }
    $newAbsent = @()
    for ($start = 0; $start -lt $todo.Count; $start += 200) {
        $chunk = $todo[$start..([Math]::Min($start + 199, $todo.Count - 1))]
        if ($kind -eq "glo90") {
            $items = foreach ($name in $chunk) {
                $stem = $name -replace '\.tif$', ''
                @{ url = ($glo.url_template -replace '\{stem\}', $stem -replace '\{name\}', $name); file = (Join-Path $dir "$name.part"); name = $name }
            }
            $codes = Invoke-Batch $items
            foreach ($i in $items) {
                $code = $codes[$i.url]
                if ($code -eq "200" -and (Test-Path $i.file) -and (Test-Complete $i.file $level)) { Move-Item -Force $i.file (Join-Path $dir $i.name) }
                else { Remove-Item -ErrorAction SilentlyContinue $i.file; if ($code -eq "404" -or $code -eq "403") { $newAbsent += $i.name } else { Write-Output ("failed   {0} (HTTP {1})" -f $i.name, $code) } }
            }
        } else {
            # First the header (all image directories are at the start of a COG)...
            $items = foreach ($name in $chunk) {
                @{ url = ($wc.url_template -replace '\{name\}', $name); file = (Join-Path $dir "$name.head"); name = $name; range = "0-65535" }
            }
            $codes = Invoke-Batch $items
            $second = @()
            foreach ($i in $items) {
                $code = $codes[$i.url]
                if (($code -eq "206" -or $code -eq "200") -and (Test-Path $i.file)) {
                    $end = & $Importer cog-prefix $i.file $wc.overview_level
                    if ($LASTEXITCODE -ne 0) { Write-Output ("failed   {0}: unreadable header" -f $i.name); continue }
                    $second += @{ url = $i.url; file = (Join-Path $dir "$($i.name).part"); name = $i.name; range = ("0-{0}" -f ([int64]$end - 1)) }
                } elseif ($code -eq "404" -or $code -eq "403") { $newAbsent += $i.name }
                else { Write-Output ("failed   {0} (HTTP {1})" -f $i.name, $code) }
                Remove-Item -ErrorAction SilentlyContinue $i.file
            }
            # ...then the bytes up to the end of the overview.
            if ($second.Count -gt 0) {
                $codes = Invoke-Batch $second
                foreach ($i in $second) {
                    if (($codes[$i.url] -eq "206" -or $codes[$i.url] -eq "200") -and (Test-Path $i.file) -and (Test-Complete $i.file $level)) { Move-Item -Force $i.file (Join-Path $dir $i.name) }
                    else { Remove-Item -ErrorAction SilentlyContinue $i.file; Write-Output ("failed   {0} (HTTP {1})" -f $i.name, $codes[$i.url]) }
                }
            }
        }
        Write-Output ("  {0}: {1} of {2} done" -f $kind, [Math]::Min($start + 200, $todo.Count), $todo.Count)
    }
    if ($newAbsent.Count -gt 0) {
        $p = Join-Path $dir "absent.txt"
        if (-not (Test-Path $p)) { Set-Content -Path $p -Value "# tiles the provider does not have (HTTP 403/404): sea or outside the product" -Encoding ASCII }
        Add-Content -Path $p -Value ($newAbsent | Sort-Object) -Encoding ASCII
    }
    # Pin every tile present; check those already pinned.
    foreach ($name in ($tiles[$kind] | Sort-Object)) {
        $file = Join-Path $dir $name
        if (-not (Test-Path $file)) { continue }
        $key = "$kind $name"
        $sha = Get-Sha256 $file
        $bytes = (Get-Item $file).Length
        if ($lock.ContainsKey($key)) {
            if ($lock[$key].sha -ne $sha -or $lock[$key].bytes -ne $bytes) {
                Remove-Item $file
                throw ("MISMATCH {0}: the lock says {1} bytes, SHA-256 {2}; removed, fetch again" -f $key, $lock[$key].bytes, $lock[$key].sha)
            }
        } else {
            $lock[$key] = @{ bytes = $bytes; sha = $sha }
        }
    }
}
$out = @("# Tiles fetched by scripts/fetch_environment: kind, name, bytes, SHA-256 (sorted). Checked on every run.")
foreach ($k in ($lock.Keys | Sort-Object)) { $out += ("{0} {1} {2}" -f $k, $lock[$k].bytes, $lock[$k].sha) }
Set-Content -Path $lockPath -Value $out -Encoding ASCII
Write-Output ("tiles pinned in {0}: {1}" -f $lockPath, $lock.Count)
