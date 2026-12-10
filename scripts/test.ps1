<#
.SYNOPSIS
    Runs the unit tests (tests/test_mrswitcher.c) on Windows and Linux.

.DESCRIPTION
    Windows  mingw32-make test (MinGW-w64).
    Linux    make test in WSL.
    The tests use a simulated adapter and HIDBoot bootloader: no adapter is
    needed. With no switch, both are run; a system that is not available is
    reported and skipped. The exit code is 0 only if every test run passed.
    (On macOS, the tests run as part of every macOS package build.)

.PARAMETER Windows
    Run the tests on Windows only (unless -Linux is also given).
.PARAMETER Linux
    Run the tests in WSL only (unless -Windows is also given).
.PARAMETER Distro
    WSL distribution used for Linux. Default: Ubuntu.

.EXAMPLE
    .\scripts\test.ps1
.EXAMPLE
    .\scripts\test.ps1 -Windows
#>
param(
    [switch]$Windows,
    [switch]$Linux,
    [string]$Distro = 'Ubuntu'
)
$ErrorActionPreference = 'Stop'
$root   = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$strict = $Windows -or $Linux
if (-not $strict) { $Windows = $Linux = $true }

function Test-Command([string]$Name) { [bool](Get-Command $Name -ErrorAction SilentlyContinue) }

$results = [ordered]@{}

if ($Windows) {
    Write-Host '== Windows' -ForegroundColor Cyan
    if (Test-Command 'mingw32-make') {
        Push-Location $root
        try { & mingw32-make test } finally { Pop-Location }
        $results['Windows'] = if ($LASTEXITCODE -eq 0) { 'passed' } else { 'FAILED' }
    } else {
        $results['Windows'] = 'skipped: mingw32-make not found (install MinGW-w64 and open a new terminal)'
    }
}

if ($Linux) {
    Write-Host '== Linux (WSL)' -ForegroundColor Cyan
    $distros = if (Test-Command 'wsl.exe') { (& wsl.exe -l -q | Out-String) -replace "`0", '' } else { '' }
    if (($distros -split '\r?\n' | ForEach-Object { $_.Trim() }) -contains $Distro) {
        & wsl.exe -d $Distro --cd $root '--' make test
        $results['Linux'] = if ($LASTEXITCODE -eq 0) { 'passed' } else { 'FAILED' }
    } else {
        $results['Linux'] = "skipped: WSL distribution '$Distro' not found"
    }
}

Write-Host ''
$failed = $false
foreach ($k in $results.Keys) {
    $r = $results[$k]
    $color = if ($r -eq 'passed') { 'Green' } elseif ($r -eq 'FAILED') { 'Red' } else { 'Yellow' }
    Write-Host ('{0,-8} {1}' -f $k, $r) -ForegroundColor $color
    if ($r -eq 'FAILED' -or ($strict -and $r -like 'skipped*')) { $failed = $true }
}
if ($failed -or -not ($results.Values -contains 'passed')) { exit 1 }
