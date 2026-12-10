<#
.SYNOPSIS
    Builds Mr.Switcher for Windows, Linux and macOS, with release packages
    in build\release.

.DESCRIPTION
    Windows  MinGW-w64 (mingw32-make): build\windows\MrSwitcher.exe, build\windows\mrswitcher-cli.exe,
             unit tests, then mrswitcher-VERSION-windows-x64.zip.
    Linux    In WSL (scripts/make.sh --release): mrswitcher-VERSION-linux-x86_64.tar.gz.
    macOS    On GitHub Actions (.github/workflows/macos.yml), from the branch or
             tag on GitHub, not from local changes:
             mrswitcher-VERSION-macos-universal.zip.

    Each package is also extracted next to it, so every program of every
    system is available as is:
      build\release\mrswitcher-VERSION-windows-x64\      MrSwitcher.exe, mrswitcher-cli.exe
      build\release\mrswitcher-VERSION-linux-x86_64\     mrswitcher, mrswitcher-cli
      build\release\mrswitcher-VERSION-macos-universal\  MrSwitcher.app, mrswitcher-cli

    With no platform switch, all three are built; a platform that cannot be
    built is reported at the end and skipped. With platform switches, only
    those are built, and any failure stops the script.

.PARAMETER Windows
    Build the Windows programs and package.
.PARAMETER Linux
    Build the Linux package in WSL.
.PARAMETER MacOS
    Build the macOS package on GitHub Actions.
.PARAMETER MacRef
    Branch or tag GitHub Actions builds. Default: the current branch.
.PARAMETER Distro
    WSL distribution used for Linux. Default: Ubuntu.

.EXAMPLE
    .\scripts\make.ps1                 # everything
.EXAMPLE
    .\scripts\make.ps1 -Windows        # Windows only (quick)
#>
param(
    [switch]$Windows,
    [switch]$Linux,
    [switch]$MacOS,
    [string]$MacRef,
    [string]$Distro = 'Ubuntu'
)
$ErrorActionPreference = 'Stop'
$root    = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$release = Join-Path $root 'build\release'
$strict  = $Windows -or $Linux -or $MacOS
if (-not $strict) { $Windows = $Linux = $MacOS = $true }

$version = & (Join-Path $PSScriptRoot 'version.ps1')
$version = ($version -split ' ')[0]
New-Item -ItemType Directory -Force $release | Out-Null

function Invoke-Tool {
    $exe = $args[0]; $rest = @($args | Select-Object -Skip 1)
    & $exe @rest
    if ($LASTEXITCODE -ne 0) { throw "$exe $($rest -join ' ') failed (exit code $LASTEXITCODE)" }
}

# Runs a program quietly and tells whether it succeeded (Windows PowerShell 5.1
# turns redirected error output into errors, hence ErrorActionPreference).
function Test-Tool {
    $exe = $args[0]; $rest = @($args | Select-Object -Skip 1)
    $eap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $exe @rest *> $null } finally { $ErrorActionPreference = $eap }
    $LASTEXITCODE -eq 0
}

function Test-Command([string]$Name) { [bool](Get-Command $Name -ErrorAction SilentlyContinue) }

function Build-Windows {
    foreach ($t in 'mingw32-make', 'gcc', 'windres') {
        if (-not (Test-Command $t)) { throw "$t not found: install MinGW-w64 (winget install BrechtSanders.WinLibs.POSIX.UCRT) and open a new terminal." }
    }
    Push-Location $root
    try {
        [void](Test-Tool mingw32-make clean)    # its "(ignored)" messages are not errors
        Invoke-Tool mingw32-make all
        Invoke-Tool mingw32-make test
        Invoke-Tool mingw32-make strip
    } finally { Pop-Location }

    $name  = "mrswitcher-$version-windows-x64"
    $zip   = Join-Path $release "$name.zip"
    $files = 'build\windows\MrSwitcher.exe', 'build\windows\mrswitcher-cli.exe', 'LICENSE.txt', 'README.md' |
             ForEach-Object { Join-Path $root $_ }
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    if (Test-Path $zip) { Remove-Item $zip }
    $archive = [IO.Compression.ZipFile]::Open($zip, 'Create')
    try {
        foreach ($f in $files) {
            # Forward slashes, so the zip also extracts correctly on Linux and macOS
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $f, "$name/" + (Split-Path $f -Leaf), 'Optimal')
        }
    } finally { $archive.Dispose() }
    Write-Host "Built $zip"
}

function Build-Linux {
    if (-not (Test-Command 'wsl.exe')) { throw 'WSL is not installed (wsl --install -d Ubuntu).' }
    $distros = (& wsl.exe -l -q | Out-String) -replace "`0", ''
    if (($distros -split '\r?\n' | ForEach-Object { $_.Trim() }) -notcontains $Distro) {
        throw "WSL distribution '$Distro' not found (wsl --install -d $Distro)."
    }
    Invoke-Tool wsl.exe -d $Distro --cd $root '--' ./scripts/make.sh --release
}

function Build-MacOS {
    if (-not (Test-Command 'gh')) { throw 'GitHub CLI (gh) not found: winget install GitHub.cli' }
    Push-Location $root
    try {
        if (-not (Test-Tool gh auth status)) { throw 'GitHub CLI is not signed in: gh auth login' }
        if (-not (Test-Tool gh api 'repos/{owner}/{repo}/actions/workflows/macos.yml')) {
            throw '.github/workflows/macos.yml is not on GitHub yet: commit and push it first.'
        }
        $ref = $MacRef
        if (-not $ref) {
            $ref = (git rev-parse --abbrev-ref HEAD).Trim()
            $synced = (Test-Tool git rev-parse --verify --quiet '@{u}') -and
                      ((git rev-parse HEAD).Trim() -eq (git rev-parse '@{u}').Trim())
            if ((git status --porcelain) -or -not $synced) {
                Write-Warning "macOS is built on GitHub from '$ref' as pushed, without your local changes."
            }
        }

        $start = (Get-Date).ToUniversalTime().AddSeconds(-10)
        Invoke-Tool gh workflow run macos.yml --ref $ref
        $run = $null
        for ($i = 0; $i -lt 30 -and -not $run; $i++) {
            Start-Sleep -Seconds 2
            $runs = (& gh run list --workflow macos.yml --event workflow_dispatch --limit 10 --json databaseId,createdAt | Out-String) | ConvertFrom-Json
            $run = $runs | Where-Object {
                $created = if ($_.createdAt -is [datetime]) { $_.createdAt } else { [datetime]::Parse($_.createdAt, $null, 'RoundtripKind') }
                $created.ToUniversalTime() -ge $start
            } | Select-Object -First 1
        }
        if (-not $run) { throw 'The macOS build did not start on GitHub Actions.' }
        Write-Host "macOS build running on GitHub Actions (run $($run.databaseId), ref $ref)..."
        Invoke-Tool gh run watch $run.databaseId --exit-status --interval 15

        $tmp = Join-Path ([IO.Path]::GetTempPath()) "mrswitcher-macos-$($run.databaseId)"
        if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
        Invoke-Tool gh run download $run.databaseId --name macos --dir $tmp
        foreach ($z in Get-ChildItem $tmp -Filter *.zip) {
            Move-Item -Force $z.FullName (Join-Path $release $z.Name)
            Write-Host "Built $(Join-Path $release $z.Name)"
            if ($z.Name -notlike "mrswitcher-$version-*") {
                Write-Warning "$($z.Name) does not match the local version $version ('$ref' on GitHub has another version)."
            }
        }
        Remove-Item -Recurse -Force $tmp
    } finally { Pop-Location }
}

# Extracts a package next to it, in a folder named after it (its top folder).
function Expand-Package([string]$Path) {
    $name = [IO.Path]::GetFileName($Path) -replace '\.(zip|tar\.gz)$', ''
    $dir  = Join-Path $release $name
    if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
    if ($Path -like '*.zip') {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($Path, $release)
    } else {
        Invoke-Tool (Join-Path $env:SystemRoot 'System32\tar.exe') -xzf $Path -C $release
    }
    if (-not (Test-Path $dir)) { throw "$([IO.Path]::GetFileName($Path)) has no $name folder." }
}

$skipped = @()
foreach ($p in @(
        @{ On = $Windows; Name = 'Windows'; Run = ${function:Build-Windows}; Package = 'windows-*.zip' },
        @{ On = $Linux;   Name = 'Linux';   Run = ${function:Build-Linux};   Package = 'linux-*.tar.gz' },
        @{ On = $MacOS;   Name = 'macOS';   Run = ${function:Build-MacOS};   Package = 'macos-*.zip' })) {
    if (-not $p.On) { continue }
    Write-Host "== $($p.Name)" -ForegroundColor Cyan
    try {
        & $p.Run
        Get-ChildItem $release -File -Filter "mrswitcher-$version-$($p.Package)" | ForEach-Object { Expand-Package $_.FullName }
    } catch {
        if ($strict) { throw }
        Write-Warning "$($p.Name) skipped: $($_.Exception.Message)"
        $skipped += "$($p.Name): $($_.Exception.Message)"
    }
}

Write-Host ''
Write-Host "Mr.Switcher $version in $release" -ForegroundColor Cyan
Get-ChildItem $release -File -Filter "mrswitcher-$version-*" | ForEach-Object { '  {0,-45} {1,9:N0} bytes' -f $_.Name, $_.Length }
Get-ChildItem $release -Directory -Filter "mrswitcher-$version-*" | ForEach-Object {
    $programs = Get-ChildItem $_.FullName | Where-Object { $_.Name -notmatch '\.(md|txt|rules)$' } | ForEach-Object Name
    '  {0,-45} {1}' -f ($_.Name + '\'), ($programs -join ', ')
}
if ($skipped) {
    Write-Warning ("Not built:`n  " + ($skipped -join "`n  "))
    exit 1
}
