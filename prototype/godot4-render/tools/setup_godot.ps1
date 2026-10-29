# Downloads the pinned Godot 4 build (Windows x86_64) into .godot-bin\ and checks
# it against the SHA-512 sums of the official release.
#   powershell -ExecutionPolicy Bypass -File tools\setup_godot.ps1
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content (Join-Path $root "tools\godot_version.txt") -Raw).Trim()
$asset = "Godot_v${version}_win64.exe.zip"
$base = "https://github.com/godotengine/godot/releases/download/$version"
$dest = Join-Path $root ".godot-bin"
$exe = Join-Path $dest "Godot_v${version}_win64_console.exe"
if (Test-Path $exe) { Write-Output "Godot $version already present: $exe"; exit 0 }
New-Item -ItemType Directory -Force $dest | Out-Null
$zip = Join-Path $dest $asset
Invoke-WebRequest "$base/$asset" -OutFile $zip
Invoke-WebRequest "$base/SHA512-SUMS.txt" -OutFile (Join-Path $dest "SHA512-SUMS.txt")
$expected = (Select-String -Path (Join-Path $dest "SHA512-SUMS.txt") -Pattern ([regex]::Escape($asset) + '$')).Line.Split(" ")[0]
$actual = (Get-FileHash $zip -Algorithm SHA512).Hash.ToLower()
if ($actual -ne $expected) { Remove-Item $zip; throw "Checksum mismatch for $asset" }
Expand-Archive $zip -DestinationPath $dest -Force
Remove-Item $zip
Write-Output "Installed $exe (SHA-512 $actual)"
