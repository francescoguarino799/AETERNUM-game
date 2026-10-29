# Downloads a portable, pinned C++ toolchain into .toolchain\ (no admin rights,
# no system changes): CMake, Ninja and llvm-mingw (Clang + libc++ for Windows).
# Every archive is checked against the SHA-256 digest GitHub publishes for it.
#   powershell -ExecutionPolicy Bypass -File scripts\setup_toolchain.ps1
# Skip this if you already have CMake >= 3.25, Ninja and a C++20 compiler
# (Visual Studio 2022, recent Clang or GCC).
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$root = Split-Path -Parent $PSScriptRoot
$dest = Join-Path $root ".toolchain"
New-Item -ItemType Directory -Force $dest | Out-Null

$items = @(
    @{ repo = "Kitware/CMake"; tag = "v4.4.4"; name = "cmake-4.4.4-windows-x86_64.zip"; check = "cmake-4.4.4-windows-x86_64" },
    @{ repo = "ninja-build/ninja"; tag = "v1.13.2"; name = "ninja-win.zip"; check = "ninja.exe" },
    @{ repo = "mstorsjo/llvm-mingw"; tag = "20261006"; name = "llvm-mingw-20261006-ucrt-x86_64.zip"; check = "llvm-mingw-20261006-ucrt-x86_64" }
)
foreach ($item in $items) {
    if (Test-Path (Join-Path $dest $item.check)) {
        Write-Output ("ok       {0}" -f $item.name)
        continue
    }
    # In GitHub Actions the job's own read-only GITHUB_TOKEN (provided by GitHub,
    # nothing to configure) avoids the anonymous API limit of shared runners.
    $headers = @{}
    if ($env:GITHUB_TOKEN) { $headers["Authorization"] = "Bearer $($env:GITHUB_TOKEN)" }
    $release = Invoke-RestMethod "https://api.github.com/repos/$($item.repo)/releases/tags/$($item.tag)" -Headers $headers
    $asset = $release.assets | Where-Object { $_.name -eq $item.name }
    if (-not $asset) { throw "asset $($item.name) not found in $($item.repo) $($item.tag)" }
    $zip = Join-Path $dest $item.name
    Invoke-WebRequest $asset.browser_download_url -OutFile $zip
    $digest = "sha256:" + (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
    if ($digest -ne $asset.digest) {
        Remove-Item $zip
        throw "checksum mismatch for $($item.name): expected $($asset.digest), got $digest"
    }
    tar -xf $zip -C $dest
    Remove-Item $zip
    Write-Output ("fetched  {0}" -f $item.name)
}
Write-Output "Toolchain ready in $dest (scripts\build.ps1 puts it on PATH)"
