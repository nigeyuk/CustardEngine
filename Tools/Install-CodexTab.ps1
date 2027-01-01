# --- Custard Engine header v1 ---
# File: Tools/Install-CodexTab.ps1
# Author: Nigel
# Created: 2026-12-31
# Modified: 2027-01-01
# Copyright: © 2026 Coding Custard Studios
# SHA-256: a9953ea9d08736bcb7c45d6b684aa6dd3c05554d5dd0e27203f7767cc3665444
# --- End Custard Engine header ---

# Run this script once from PowerShell to add a Custard Engine tab to the
# Windows Terminal menu. Terminal reads the profile and starts the local
# Codex CLI in this checkout. Nothing here runs during a build or changes
# the default Terminal profile, Codex configuration or engine runtime.
#
# Preview: .\Tools\Install-CodexTab.ps1
# Install: .\Tools\Install-CodexTab.ps1 -Install
# To remove the shortcut, remove only the printed Codex.json fragment.

#Requires -Version 7.2
[CmdletBinding()]
param([switch] $Install)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!(Test-Path -LiteralPath (Join-Path $root 'AGENTS.md') -PathType Leaf)) {
    throw "Missing project instructions in $root"
}
$codex = (Get-Command codex.exe -CommandType Application).Source
if (!$env:LOCALAPPDATA) { throw 'Windows did not provide a user AppData directory.' }

# A Terminal fragment is a separate file. Avoid rewriting settings.json,
# which may contain personal profiles, comments and custom key bindings.
$folder = Join-Path $env:LOCALAPPDATA 'Microsoft\Windows Terminal\Fragments\CustardEngine'
$target = Join-Path $folder 'Codex.json'
$profile = [ordered]@{
    name = 'Custard Engine - Codex'
    startingDirectory = $root
    commandline = '"{0}" --cd "{1}" --sandbox workspace-write --ask-for-approval on-request' -f $codex, $root
    hidden = $false
}
$json = @{ profiles = @($profile) } | ConvertTo-Json -Depth 4

Write-Host "Profile: $($profile.name)"
Write-Host "Command: $($profile.commandline)"
Write-Host "Destination: $target"
if (Test-Path -LiteralPath $target) {
    if ([IO.File]::ReadAllText($target) -cne $json) {
        throw "A different profile already exists. Review it first: $target"
    }
    Write-Host 'Already installed. No changes needed.'
    return
}
if (!$Install) {
    Write-Host 'Preview only. Use -Install to add the profile.'
    return
}

# CreateNew refuses to overwrite a file that appeared after the check.
[IO.Directory]::CreateDirectory($folder) | Out-Null
$stream = [IO.File]::Open($target, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try {
    $bytes = [Text.Encoding]::UTF8.GetBytes($json)
    $stream.Write($bytes, 0, $bytes.Length)
} finally {
    $stream.Dispose()
}
Write-Host 'Installed. Reopen Windows Terminal and select Custard Engine - Codex.'
