# --- Custard Engine header v1 ---
# File: Tools/Install-BuildTab.ps1
# Author: Nigel
# Created: 2026-12-31
# Modified: 2027-01-01
# Copyright: © 2026 Coding Custard Studios
# SHA-256: d4501d3a403835615b00ff5ecd677aefd4a61fb33ad230ece0545f97703234df
# --- End Custard Engine header ---

# Run this script once to add the build menu to Windows Terminal. The new
# profile starts PowerShell 7 in this checkout and calls Tools/Build.ps1.
# It leaves the shell open for reading build output and running the menu
# again. It never edits the Codex profile or Terminal's settings.json.
#
# Preview: .\Tools\Install-BuildTab.ps1
# Install: .\Tools\Install-BuildTab.ps1 -Install
# Remove the shortcut by deleting only the Build.json file printed below.

#Requires -Version 7.2
[CmdletBinding()]
param([switch] $Install)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$menu = Join-Path $PSScriptRoot 'Build.ps1'
# Use the installed PowerShell 7, not Windows PowerShell 5.1 or a host's
# private copy. A full path also works when pwsh isn't on Terminal's PATH.
$shell = Join-Path $env:ProgramFiles 'PowerShell\7\pwsh.exe'
foreach ($file in $menu, $shell) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Required file missing: $file" }
}
if (!$env:LOCALAPPDATA) { throw 'Windows did not provide a user AppData directory.' }

# Terminal reads each fragment separately. The menu still waits for a
# selection: opening this tab does not automatically start a build.
$folder = Join-Path $env:LOCALAPPDATA 'Microsoft\Windows Terminal\Fragments\CustardEngine'
$target = Join-Path $folder 'Build.json'
$profile = [ordered]@{
    name = 'Custard Engine - Build'
    startingDirectory = $root
    commandline = '"{0}" -NoLogo -NoProfile -NoExit -File "{1}"' -f $shell, $menu
    tabTitle = 'Custard Build'
    suppressApplicationTitle = $true
    tabColor = '#FFCD45'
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

# Refuse to overwrite a profile created between the check and the write.
[IO.Directory]::CreateDirectory($folder) | Out-Null
$stream = [IO.File]::Open($target, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try {
    $bytes = [Text.Encoding]::UTF8.GetBytes($json)
    $stream.Write($bytes, 0, $bytes.Length)
} finally {
    $stream.Dispose()
}
Write-Host 'Installed. Reopen Windows Terminal and select Custard Engine - Build.'
