# The Python of the external validation (tools/validation), kept in .toolchain/python, ignored by Git. The game never needs it.
# Downloads about 40 MB and takes about 280 MB on disk. Licences: docs/validation/OPEN_SOURCE_REGISTER.md.
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$target = Join-Path $root ".toolchain\python"
New-Item -ItemType Directory -Force $target | Out-Null
$zip = Join-Path $target "py.zip"
Invoke-WebRequest "https://www.python.org/ftp/python/3.13.3/python-3.13.3-embed-amd64.zip" -OutFile $zip
Expand-Archive -Force $zip $target
Remove-Item $zip
$pth = Join-Path $target "python313._pth"
(Get-Content $pth) -replace '^#import site', 'import site' | Set-Content $pth -Encoding ascii
$getPip = Join-Path $target "get-pip.py"
Invoke-WebRequest "https://bootstrap.pypa.io/get-pip.py" -OutFile $getPip
$python = Join-Path $target "python.exe"
& $python $getPip --no-warn-script-location
Remove-Item $getPip
& $python -m pip install --no-warn-script-location -r (Join-Path $root "tools\validation\requirements.txt")
& $python (Join-Path $root "tools\validation\test_tools.py")
