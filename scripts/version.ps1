<#
.SYNOPSIS
    Shows or changes the Mr.Switcher version.

.DESCRIPTION
    The version lives in src/version.h (used by every program and by the
    Windows version information) and in CHANGELOG.md, whose top section for a
    version that is not published yet is "## [X.Y.Z] - Unreleased".

    -Set / -Bump change the version in src/version.h and name the Unreleased
    section of CHANGELOG.md after it (creating that section if needed).
    -Release is used by deploy.ps1: it dates the release (today by default) in
    src/version.h and CHANGELOG.md and brings the copyright year up to date.

.EXAMPLE
    .\scripts\version.ps1                  # shows the current version
.EXAMPLE
    .\scripts\version.ps1 -Bump patch      # 1.1.1 -> 1.1.2 (also: minor, major)
.EXAMPLE
    .\scripts\version.ps1 -Set 1.2.0
#>
[CmdletBinding(DefaultParameterSetName = 'Show')]
param(
    [Parameter(ParameterSetName = 'Set', Mandatory = $true)]
    [ValidatePattern('^\d+\.\d+\.\d+$')]
    [string]$Set,

    [Parameter(ParameterSetName = 'Bump', Mandatory = $true)]
    [ValidateSet('major', 'minor', 'patch')]
    [string]$Bump,

    [Parameter(ParameterSetName = 'Release', Mandatory = $true)]
    [switch]$Release,

    [Parameter(ParameterSetName = 'Release')]
    [ValidatePattern('^\d{4}-\d{2}-\d{2}$')]
    [string]$Date = (Get-Date -Format 'yyyy-MM-dd')
)
$ErrorActionPreference = 'Stop'
$root      = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$header    = Join-Path $root 'src\version.h'
$changelog = Join-Path $root 'CHANGELOG.md'
$utf8      = New-Object System.Text.UTF8Encoding($false)

function Read-Text([string]$Path)  { [IO.File]::ReadAllText($Path, $utf8) }
function Write-Text([string]$Path, [string]$Text) { [IO.File]::WriteAllText($Path, $Text, $utf8) }

function Get-HeaderValue([string]$Text, [string]$Name) {
    $m = [regex]::Match($Text, "(?m)^#define $Name\s+(""?)(.*?)\1\s*$")
    if (-not $m.Success) { throw "$Name not found in src/version.h" }
    $m.Groups[2].Value
}

function Set-HeaderValue([string]$Text, [string]$Name, [string]$Value, [switch]$Quoted) {
    $v = if ($Quoted) { '"' + $Value + '"' } else { $Value }
    [regex]::Replace($Text, "(?m)^(#define $Name\s+).*?(\r?)$", { param($m) $m.Groups[1].Value + $v + $m.Groups[2].Value })
}

$h       = Read-Text $header
$current = Get-HeaderValue $h 'MSW_VERSION'
$released = Get-HeaderValue $h 'MSW_RELEASE_DATE'

if ($PSCmdlet.ParameterSetName -eq 'Show') {
    "$current ($released)"
    return
}

$c      = Read-Text $changelog
$nl     = if ($c.Contains("`r`n")) { "`r`n" } else { "`n" }
$repo   = [regex]::Match($c, 'https://github\.com/[^/\s]+/[^/\s\)]+').Value
$latest = [regex]::Match($c, '(?m)^## \[(\d+\.\d+\.\d+)\] - \d{4}-\d{2}-\d{2}')   # newest published version
$unrel  = [regex]::Match($c, '(?m)^## \[(\d+\.\d+\.\d+)\] - Unreleased\r?$')

if ($PSCmdlet.ParameterSetName -eq 'Release') {
    if (-not $unrel.Success -or $unrel.Groups[1].Value -ne $current) {
        throw "CHANGELOG.md has no ""## [$current] - Unreleased"" section."
    }
    $year = $Date.Substring(0, 4)

    # src/version.h: release date and copyright year
    $h = Set-HeaderValue $h 'MSW_RELEASE_DATE' $Date -Quoted
    $h = [regex]::Replace($h, '2021-\d{4} Retronic Design', "2021-$year Retronic Design")
    Write-Text $header $h

    # CHANGELOG.md: date the section, compare link ends at the new tag
    $c = $c.Remove($unrel.Index, $unrel.Length).Insert($unrel.Index, "## [$current] - $Date")
    $c = [regex]::Replace($c, "(?m)^(\[$([regex]::Escape($current))\]: \S+?)\.\.\.HEAD", "`$1...v$current")
    Write-Text $changelog $c

    # Copyright year in the other files (sources, README, Makefile, ...).
    # CHANGELOG.md is history and keeps its text.
    Push-Location $root
    try {
        $files = git grep -l -E '2021-[0-9]{4} Retronic Design' -- . ':!CHANGELOG.md' ':!third_party'
    } finally { Pop-Location }
    foreach ($f in $files) {
        $p = Join-Path $root $f
        $t = Read-Text $p
        $u = [regex]::Replace($t, '2021-\d{4} Retronic Design', "2021-$year Retronic Design")
        if ($u -ne $t) { Write-Text $p $u }
    }
    "$current ($Date)"
    return
}

# ---- -Set / -Bump
if ($PSCmdlet.ParameterSetName -eq 'Set') {
    $new = $Set
} else {
    $p = $current.Split('.') | ForEach-Object { [int]$_ }
    switch ($Bump) {
        'major' { $new = "$($p[0] + 1).0.0" }
        'minor' { $new = "$($p[0]).$($p[1] + 1).0" }
        'patch' { $new = "$($p[0]).$($p[1]).$($p[2] + 1)" }
    }
}
if ($latest.Success -and ([version]$new -le [version]$latest.Groups[1].Value)) {
    throw "$new is not newer than the last published version, $($latest.Groups[1].Value)."
}
$parts = $new.Split('.')
$h = Set-HeaderValue $h 'MSW_VERSION_MAJOR' $parts[0]
$h = Set-HeaderValue $h 'MSW_VERSION_MINOR' $parts[1]
$h = Set-HeaderValue $h 'MSW_VERSION_PATCH' $parts[2]
$h = Set-HeaderValue $h 'MSW_VERSION' $new -Quoted
$h = Set-HeaderValue $h 'MSW_RELEASE_DATE' 'unreleased' -Quoted
Write-Text $header $h

$since = if ($latest.Success) { "v$($latest.Groups[1].Value)" } else { 'HEAD~1' }
$link  = "[$new]: $repo/compare/$since...HEAD"
if ($unrel.Success) {
    # Rename the existing Unreleased section and its link
    $old = $unrel.Groups[1].Value
    $c = $c.Remove($unrel.Index, $unrel.Length).Insert($unrel.Index, "## [$new] - Unreleased")
    $c = [regex]::Replace($c, "(?m)^\[$([regex]::Escape($old))\]: .*?(\r?)$", { param($m) $link + $m.Groups[1].Value })
} else {
    $first = [regex]::Match($c, '(?m)^## \[')
    $c = $c.Insert($first.Index, "## [$new] - Unreleased$nl$nl")
    $firstLink = [regex]::Match($c, '(?m)^\[\d+[^\]]*\]: ')
    if ($firstLink.Success) { $c = $c.Insert($firstLink.Index, "$link$nl") }
    else { $c = $c.TrimEnd() + "$nl$nl$link$nl" }
}
Write-Text $changelog $c
"$current -> $new (unreleased). Describe the changes under ""## [$new] - Unreleased"" in CHANGELOG.md."
