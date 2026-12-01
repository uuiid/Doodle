param (
    [Parameter(Mandatory)][string]$DatabasePath,
    [Parameter(Mandatory)][string]$SqliteExe,
    [string]$UpgradeRoot = "$PSScriptRoot\..\script\sql_upgrade",
    [string]$BackupDir = '',
    [switch]$SkipBackup,
    [switch]$WhatIf
)

$OutputEncoding = [System.Text.Encoding]::UTF8

Import-Module -Name $PSScriptRoot\DbUpgrade.psm1 -Force

$Arguments = @{
    UpgradeRoot  = (Convert-Path $UpgradeRoot)
    DatabasePath = (Convert-Path $DatabasePath)
    SqliteExe    = (Convert-Path $SqliteExe)
    WhatIf       = $WhatIf
}
if ($BackupDir) { $Arguments.BackupDir = $BackupDir }
if ($SkipBackup) { $Arguments.SkipBackup = $SkipBackup }

$Result = Invoke-DatabaseUpgrade @Arguments
Write-Host "版本 $($Result.From) -> $($Result.To)"
