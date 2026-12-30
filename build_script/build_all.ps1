
$OutputEncoding = [System.Text.Encoding]::UTF8

Import-Module -Name $PSScriptRoot\DoodlePackageFun.psm1 -Force
Import-Module -Name $PSScriptRoot\DbUpgrade.psm1 -Force



Add-GitVersionLabel -WorkingDirectory (Join-Path $PSScriptRoot "..")
& "$PSScriptRoot\build\set_env.ps1" C:/PROGRA~1/CMake/bin/cmake.exe --workflow --preset build_release
if ($LASTEXITCODE -ne 0) { throw "release 构建失败，退出码 $LASTEXITCODE" }
# $Arguments = @{
#     UpgradeRoot  = (Convert-Path "$PSScriptRoot\..\script\sql_upgrade")
#     DatabasePath = (Convert-Path "E:\build\kitsu_new.db")
#     SqliteExe    = (Convert-Path "E:\build\sqlite3.exe")
#     WhatIf       = $WhatIf
# }
# $Result = Invoke-DatabaseUpgrade @Arguments
# Write-Host "版本 $($Result.From) -> $($Result.To)"

. "$PSScriptRoot\copy_to_share.ps1"