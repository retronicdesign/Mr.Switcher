# Usage: .\bin\make.ps1
# Builds bin\MrSwitcher.exe and bin\mrswitcher-cli.exe with MinGW-w64 (mingw32-make).
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    mingw32-make clean
    if ($LASTEXITCODE -ne 0) { throw "mingw32-make clean failed ($LASTEXITCODE)" }
    mingw32-make
    if ($LASTEXITCODE -ne 0) { throw "mingw32-make failed ($LASTEXITCODE)" }
    Write-Host "Built $(Resolve-Path bin\MrSwitcher.exe)"
}
finally {
    Pop-Location
}
