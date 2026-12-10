<#
.SYNOPSIS
    Publishes the version in src/version.h as a GitHub release.

.DESCRIPTION
    1. Checks: default branch, nothing uncommitted, up to date with GitHub,
       tag not used yet, a non-empty "## [X.Y.Z] - Unreleased" section in
       CHANGELOG.md.
    2. Dates the release today (version.ps1 -Release): src/version.h,
       CHANGELOG.md, copyright year.
    3. Builds and tests Windows and Linux (make.ps1). On failure, the dated
       files are restored and nothing is published.
    4. Commits "Release vX.Y.Z", tags vX.Y.Z and pushes both.
    5. Builds macOS on GitHub Actions from the tag, then publishes the GitHub
       release "Mr.Switcher vX.Y.Z" as the latest one, with the Windows, Linux
       and macOS packages and the notes from CHANGELOG.md. If the macOS build
       fails, the release is published without it and the script shows how
       to add it afterwards.

    Start the next version afterwards with: .\scripts\version.ps1 -Bump patch

.PARAMETER DryRun
    Does the checks, dating and builds, shows the release notes, then puts
    the dated files back. Nothing is committed, pushed or published.
.PARAMETER Distro
    WSL distribution used for Linux. Default: Ubuntu.

.EXAMPLE
    .\scripts\deploy.ps1 -DryRun
.EXAMPLE
    .\scripts\deploy.ps1
#>
param(
    [switch]$DryRun,
    [string]$Distro = 'Ubuntu'
)
$ErrorActionPreference = 'Stop'
$root    = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$release = Join-Path $root 'build\release'
$utf8    = New-Object System.Text.UTF8Encoding($false)
Set-Location $root

function Invoke-Tool {
    $exe = $args[0]; $rest = @($args | Select-Object -Skip 1)
    & $exe @rest
    if ($LASTEXITCODE -ne 0) { throw "$exe $($rest -join ' ') failed (exit code $LASTEXITCODE)" }
}

function Test-Tool {
    $exe = $args[0]; $rest = @($args | Select-Object -Skip 1)
    $eap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $exe @rest *> $null } finally { $ErrorActionPreference = $eap }
    $LASTEXITCODE -eq 0
}

function Get-Output {
    $exe = $args[0]; $rest = @($args | Select-Object -Skip 1)
    $out = & $exe @rest
    if ($LASTEXITCODE -ne 0) { throw "$exe $($rest -join ' ') failed (exit code $LASTEXITCODE)" }
    ($out | Out-String).Trim()
}

# ------------------------------------------------------------------ checks
$info    = & (Join-Path $PSScriptRoot 'version.ps1')
$version = ($info -split ' ')[0]
$tag     = "v$version"
Write-Host "== Mr.Switcher $version" -ForegroundColor Cyan

$problems = @()
if (-not (Test-Tool gh auth status)) { $problems += 'GitHub CLI is not signed in (gh auth login).' }
$branch        = Get-Output git rev-parse --abbrev-ref HEAD
$defaultBranch = Get-Output gh repo view --json defaultBranchRef -q .defaultBranchRef.name
if ($branch -ne $defaultBranch) { $problems += "Current branch is '$branch'; releases are made from '$defaultBranch'." }
if (git status --porcelain) {
    if ($DryRun) { Write-Warning 'Uncommitted changes (allowed for a dry run).' }
    else { $problems += 'There are uncommitted changes: commit or stash them first.' }
}
Invoke-Tool git fetch --quiet origin
if (-not (Test-Tool git rev-parse --verify --quiet '@{u}')) {
    $problems += "Branch '$branch' has no upstream on GitHub."
} else {
    $behind = [int](Get-Output git rev-list --count 'HEAD..@{u}')
    if ($behind -gt 0) { $problems += "Branch '$branch' is $behind commit(s) behind GitHub: pull first." }
}
if (Test-Tool git rev-parse --verify --quiet "refs/tags/$tag") { $problems += "Tag $tag already exists locally." }
if (Get-Output git ls-remote --tags origin "refs/tags/$tag") { $problems += "Tag $tag already exists on GitHub." }
if (Test-Tool gh release view $tag) { $problems += "Release $tag already exists on GitHub." }
if ($info -notmatch '\(unreleased\)') { $problems += "src/version.h already has a release date: start a new version with .\scripts\version.ps1 -Bump patch" }

$changelog = [IO.File]::ReadAllText((Join-Path $root 'CHANGELOG.md'), $utf8)
$section = [regex]::Match($changelog, "(?ms)^## \[$([regex]::Escape($version))\] - Unreleased\r?\n(.*?)(?=^## \[|^\[\d)")
if (-not $section.Success) { $problems += "CHANGELOG.md has no ""## [$version] - Unreleased"" section." }
elseif (-not $section.Groups[1].Value.Trim()) { $problems += "The ""## [$version] - Unreleased"" section of CHANGELOG.md is empty." }

if ($problems) {
    throw ("Cannot release $($tag):`n  " + ($problems -join "`n  "))
}

# ------------------------------------------------- date the release, build
# Keep the current content of every file version.ps1 -Release may change.
$candidates = @('src/version.h', 'CHANGELOG.md') + @(git grep -l -E '2021-[0-9]{4} Retronic Design' -- . ':!third_party')
$backup = @{}
foreach ($f in ($candidates | Sort-Object -Unique)) { $backup[$f] = [IO.File]::ReadAllBytes((Join-Path $root $f)) }
function Restore-Files { foreach ($f in $backup.Keys) { [IO.File]::WriteAllBytes((Join-Path $root $f), $backup[$f]) } }

$published = $false
try {
    $dated = & (Join-Path $PSScriptRoot 'version.ps1') -Release
    Write-Host "Dated: $dated"
    Get-ChildItem $release -File -Filter "mrswitcher-$version-*" -ErrorAction SilentlyContinue | Remove-Item
    & (Join-Path $PSScriptRoot 'make.ps1') -Windows -Linux -Distro $Distro

    # Release notes: the CHANGELOG section, then the downloads
    $changelog = [IO.File]::ReadAllText((Join-Path $root 'CHANGELOG.md'), $utf8)
    $notes = [regex]::Match($changelog, "(?ms)^## \[$([regex]::Escape($version))\] - [0-9-]+\r?\n(.*?)(?=^## \[|^\[\d)").Groups[1].Value.Trim()
    $notes = $notes -replace "`r`n", "`n"
    $notes += @"


### Downloads

| System | File | Contents |
|---|---|---|
| Windows 10/11 (64-bit) | ``mrswitcher-$version-windows-x64.zip`` | ``MrSwitcher.exe`` (graphical), ``mrswitcher-cli.exe`` (command line) |
| Linux x86_64 | ``mrswitcher-$version-linux-x86_64.tar.gz`` | ``mrswitcher`` (graphical), ``mrswitcher-cli``, udev rule ``60-mrswitcher.rules`` |
| macOS 11+ (Apple silicon and Intel) | ``mrswitcher-$version-macos-universal.zip`` | ``MrSwitcher.app``, ``mrswitcher-cli`` |

**Linux:** copy ``60-mrswitcher.rules`` to ``/etc/udev/rules.d/`` so the adapters can be used without root, then reconnect them.

**macOS:** the app is not notarized by Apple: the first time, right-click ``MrSwitcher.app`` and choose **Open**.
"@
    $notesFile = Join-Path ([IO.Path]::GetTempPath()) "mrswitcher-$version-notes.md"
    [IO.File]::WriteAllText($notesFile, $notes, $utf8)

    if ($DryRun) {
        Write-Host ''
        Write-Host "== Release notes ($notesFile)" -ForegroundColor Cyan
        Write-Host $notes
        Write-Host ''
        Write-Host '== Changes that would be committed' -ForegroundColor Cyan
        git --no-pager diff --stat
        Write-Host ''
        Write-Host "Dry run: macOS is built only during a real release (from tag $tag)." -ForegroundColor Yellow
        return
    }

    # ---------------------------------------------------- commit, tag, push
    Invoke-Tool git add -u
    Invoke-Tool git commit -m "Release $tag"
    Invoke-Tool git tag -a $tag -m "Mr.Switcher $version"
    $published = $true      # from here on, the files stay dated
    Invoke-Tool git push origin $branch
    Invoke-Tool git push origin $tag
} finally {
    if (-not $published) { Restore-Files }
}

# ---------------------------------------------------------- GitHub release
$macError = $null
try {
    & (Join-Path $PSScriptRoot 'make.ps1') -MacOS -MacRef $tag
    if (-not (Test-Path (Join-Path $release "mrswitcher-$version-macos-universal.zip"))) {
        throw "mrswitcher-$version-macos-universal.zip was not produced."
    }
} catch {
    $macError = $_.Exception.Message
}
$assets = @(Get-ChildItem $release -File -Filter "mrswitcher-$version-*" | ForEach-Object FullName)
Invoke-Tool gh release create $tag @assets --verify-tag --latest --title "Mr.Switcher $tag" --notes-file $notesFile
$url = Get-Output gh release view $tag --json url -q .url
Write-Host ''
Write-Host "Published Mr.Switcher $tag`: $url" -ForegroundColor Green
if ($macError) {
    Write-Warning "Published without the macOS package: $macError"
    Write-Warning 'Fix the macOS build, then add it with:'
    Write-Warning "  .\scripts\make.ps1 -MacOS -MacRef $tag"
    Write-Warning "  gh release upload $tag build\release\mrswitcher-$version-macos-universal.zip"
}
Write-Host 'Start the next version with: .\scripts\version.ps1 -Bump patch'
if ($macError) { exit 1 }
