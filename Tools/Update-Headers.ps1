# --- Custard Engine header v1 ---
# File: Tools/Update-Headers.ps1
# Author: Nigel
# Created: 2026-12-31
# Modified: 2027-01-01
# Copyright: © 2026 Coding Custard Studios
# SHA-256: 9b11ace6a09499177cad938721d2798282cfc2ebb4bfc15f8554659360da3fbc
# --- End Custard Engine header ---

# Run this script from PowerShell to preview, apply or check Custard's file
# headers. Git supplies the file list. The script handles the metadata only:
# the introduction and all the code below it belong to the file's author.
# It does not run during a build, stage files or touch engine runtime state.
#
# Preview: .\Tools\Update-Headers.ps1
# Apply:   .\Tools\Update-Headers.ps1 -Apply -Author 'Name' -Copyright 'Notice'
# Check:   .\Tools\Update-Headers.ps1 -Check
#
# Author and Copyright are required only when adding a header. Existing
# values are never replaced. Check exits with 1 when work is outstanding.

#Requires -Version 7.2
[CmdletBinding(DefaultParameterSetName = 'Preview')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Apply')]
    [switch] $Apply,
    [Parameter(Mandatory, ParameterSetName = 'Check')]
    [switch] $Check,
    [ValidatePattern('^[^\r\n\x00]+$')]
    [string] $Author,
    [ValidatePattern('^[^\r\n\x00]+$')]
    [string] $Copyright
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# Resolve from the script, not the caller's current working directory.
$root = Split-Path -Parent $PSScriptRoot
$utf8 = [Text.UTF8Encoding]::new($false, $true) # Reject invalid bytes; never guess an encoding.
$start = '--- Custard Engine header v1 ---'
$end = '--- End Custard Engine header ---'

# Return the comment prefix for files we own. A missing result means skip.
# Add new first-party directories here rather than scanning every dependency.
function Get-CommentPrefix([string] $Path) {
    if ($Path -match '/' -and $Path -notmatch '^(Source|Src|Engine|Include|Tools|Tests|CMake|Games?)/') {
        return
    }
    # Engine/Build contains first-party build definitions, unlike generated
    # builds elsewhere. Saved and Binaries never contain source to rewrite.
    $scope = $Path -replace '^Engine/Build/', 'Engine/'
    if ($scope -match '(^|/)(External|Vendor|Third[-_ ]?Party|Dependencies|Deps|Generated|Build|Saved|Binaries|Out|Bin|Obj|Packages|_deps|\.vs)(/|$)') {
        return
    }
    if ($Path -match '(^|/)(CMakeLists\.txt|\.gitignore|\.gitattributes)$|\.(cmake|ps1|psm1)$') {
        return '#'
    }
    if ($Path -match '\.(c|cc|cpp|cxx|h|hh|hpp|hxx|inl|ipp|ixx|hlsl|hlsli)$') {
        return '//'
    }
}

# Read one file and prepare a change in memory. Nothing is written here.
# Invalid or unfamiliar headers stop the run rather than risking lost text.
function Get-HeaderPlan([string] $Path, [string] $Prefix) {
    $file = Get-Item -LiteralPath (Join-Path $root $Path) -Force
    if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Link: $Path" }
    for ($folder = $file.Directory; $folder.FullName -ne $root; $folder = $folder.Parent) {
        if ($folder.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Junction: $Path" }
    }
    $original = [IO.File]::ReadAllBytes($file.FullName)
    $bomSize = 0
    if ($original.Length -ge 3 -and $original[0] -eq 239 -and $original[1] -eq 187 -and $original[2] -eq 191) {
        $bomSize = 3
    }
    $text = $utf8.GetString($original, $bomSize, $original.Length - $bomSize)
    if ($text.Contains([char]0) -or $text.StartsWith('#!')) {
        throw "Binary data or a required first line: $Path"
    }
    $newline = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }
    $first = "$Prefix $start"
    $last = "$Prefix $end"
    $body = $text
    $action = 'Add'
    $owner = $Author.Trim()
    $notice = $Copyright.Trim()
    $created = $file.CreationTimeUtc.ToString('yyyy-MM-dd')
    $modified = $file.LastWriteTimeUtc.ToString('yyyy-MM-dd')

    if ($text.StartsWith($first + $newline, [StringComparison]::Ordinal)) {
        # The blank separator belongs to the header. The following byte is
        # the beginning of the original file, including its introduction.
        $separator = $last + $newline + $newline
        $boundary = $text.IndexOf($separator, [StringComparison]::Ordinal)
        if ($boundary -lt 0) { throw "Incomplete header: $Path" }
        $lines = $text.Substring(0, $boundary).Split($newline)
        if ($lines.Count -ne 8 -or $lines[1] -notmatch "^$Prefix File: .+$" -or
            $lines[2] -notmatch "^$Prefix Author: .+$" -or $lines[3] -notmatch "^$Prefix Created: \d{4}-\d{2}-\d{2}$" -or
            $lines[4] -notmatch "^$Prefix Modified: \d{4}-\d{2}-\d{2}$" -or $lines[5] -notmatch "^$Prefix Copyright: .+$" -or
            $lines[6] -notmatch "^$Prefix SHA-256: [0-9a-f]{64}$" -or $lines[7] -ne '') {
            throw "Unexpected header layout: $Path"
        }
        $owner = $lines[2].Substring("$Prefix Author: ".Length)
        $created = $lines[3].Substring("$Prefix Created: ".Length)
        $notice = $lines[5].Substring("$Prefix Copyright: ".Length)
        $body = $text.Substring($boundary + $separator.Length)
        $action = 'Update'
    }
    if ($body -match '(?m)^\s*(#|//)\s*--- (End )?Custard Engine header') {
        throw "Duplicate, misplaced or unsupported header: $Path"
    }
    # A short check for an actual opening comment, not a judgement about
    # its accuracy. The reviewer still checks purpose, callers and links.
    $intro = $body.TrimStart()
    if ($Prefix -eq '#') {
        $intro = $intro -replace '^(?:#Requires[^\n]*\n\s*)+', ''
        $comment = [regex]::Match($intro, '^(?:#[^\n]*(?:\n|$))+|^<#[\s\S]*?#>')
    } else {
        $comment = [regex]::Match($intro, '^(?://[^\n]*(?:\n|$))+|^/\*[\s\S]*?\*/')
    }
    $words = $comment.Value -replace '^[\s#/*<]+', ''
    if ($words -notmatch '[a-zA-Z]{3,}' -or $words -match '^(TODO|TBD|FIXME)\b') {
        throw "Missing introduction: $Path. Explain the purpose, callers and subsystem links first."
    }

    # Strict UTF-8 round-trips the original bytes, including CRLF and any
    # final newline. The BOM, if present, stays at the start of the file.
    $bytes = $utf8.GetBytes($body)
    $hash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLowerInvariant()
    if ($action -eq 'Update') {
        if ($lines[6] -eq "$Prefix SHA-256: $hash") {
            # A move changes the file label, not the date of the last edit.
            $modified = $lines[4].Substring("$Prefix Modified: ".Length)
            if ($lines[1] -ceq "$Prefix File: $Path") { return }
        }
    }
    if ($Apply -and (!$owner.Trim() -or !$notice.Trim())) {
        throw "New header needs -Author and -Copyright: $Path"
    }
    $header = @(
        $first
        "$Prefix File: $Path"
        "$Prefix Author: $owner"
        "$Prefix Created: $created"
        "$Prefix Modified: $modified"
        "$Prefix Copyright: $notice"
        "$Prefix SHA-256: $hash"
        $last
        ''
        ''
    ) -join $newline
    $output = $utf8.GetBytes($header + $body)
    if ($bomSize) { $output = [byte[]](@(239, 187, 191) + $output) }
    [pscustomobject]@{ Path = $Path; File = $file.FullName; Action = $action; Before = $original; After = $output }
}

# Replace one file only after checking that it still matches the preview.
# A sibling temporary file prevents a failed write from truncating the source.
function Write-Header($Plan) {
    $current = [IO.File]::ReadAllBytes($Plan.File)
    if (![Linq.Enumerable]::SequenceEqual[byte]($Plan.Before, $current)) {
        throw "Edited during the scan; run again: $($Plan.Path)"
    }
    $temporary = "$($Plan.File).$([guid]::NewGuid().ToString('N')).tmp"
    try {
        [IO.File]::WriteAllBytes($temporary, $Plan.After)
        [IO.File]::Move($temporary, $Plan.File, $true)
    } finally {
        [IO.File]::Delete($temporary)
    }
}

# Git includes new, untracked source files but omits ignored build products.
# NUL separators keep paths with spaces or non-ASCII characters intact.
$paths = git -C $root ls-files --cached --others --exclude-standard --deduplicate -z
if ($LASTEXITCODE -ne 0) { throw 'Could not read the Git file list.' }
$plans = @()
$problems = @()
$count = 0
foreach ($path in ($paths -split "`0")) {
    $prefix = Get-CommentPrefix $path
    if (!$prefix -or !(Test-Path -LiteralPath (Join-Path $root $path) -PathType Leaf)) { continue }
    $count++
    try {
        $plan = Get-HeaderPlan $path $prefix
        if ($plan) {
            $plans += $plan
            Write-Host "$($plan.Action): $path"
        }
    } catch {
        $problems += $_.Exception.Message
        Write-Warning $_.Exception.Message
    }
}
Write-Host "Scanned $count files. Changes: $($plans.Count). Problems: $($problems.Count)."
if ($problems.Count) { throw 'Validation failed. No files were written.' }
if ($Check -and $plans.Count) { exit 1 }
if ($Apply) {
    foreach ($plan in $plans) { Write-Header $plan }
    Write-Host "Applied $($plans.Count) headers."
} elseif (!$Check) {
    Write-Host 'Preview only. Use -Apply to write changes.'
}
