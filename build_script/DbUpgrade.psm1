Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-SqlUpgradeVersion {
    param(
        [Parameter(Mandatory)][string]$SqliteExe,
        [Parameter(Mandatory)][string]$DatabasePath
    )
    $Output = & $SqliteExe -batch -noheader -list $DatabasePath 'PRAGMA user_version;' 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "读取 user_version 失败（退出码 $LASTEXITCODE）：$($Output -join "`n")"
    }
    $Text = ($Output | Where-Object { "$_".Trim() -ne '' } | Select-Object -First 1)
    if ($null -eq $Text) {
        throw "读取 user_version 失败：sqlite.exe 没有输出"
    }
    return [int]"$Text".Trim()
}

function Set-SqlUpgradeVersion {
    param(
        [Parameter(Mandatory)][string]$SqliteExe,
        [Parameter(Mandatory)][string]$DatabasePath,
        [Parameter(Mandatory)][int]$Version
    )
    $Output = & $SqliteExe -batch -bail $DatabasePath "PRAGMA user_version = $Version;" 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "写入 user_version = $Version 失败（退出码 $LASTEXITCODE）：$($Output -join "`n")"
    }
}

function Get-SqlUpgradePlan {
    param([Parameter(Mandatory)][string]$UpgradeRoot)
    $Files = @(Get-ChildItem -Path $UpgradeRoot -Filter 'sql_upgrade_*.sql' -File |
        ForEach-Object {
            $Match = [regex]::Match($_.Name, '^sql_upgrade_(\d+)\.sql$')
            if (-not $Match.Success) { return }
            [PSCustomObject]@{ Version = [int]$Match.Groups[1].Value; Path = $_.FullName }
        } |
        Sort-Object Version)

    if ($Files.Count -eq 0) {
        throw "升级文件根目录里没有任何 sql_upgrade_<N>.sql：$UpgradeRoot"
    }

    for ($i = 0; $i -lt $Files.Count; $i++) {
        $Expected = $i + 1
        if ($Files[$i].Version -ne $Expected) {
            throw "升级文件编号不连续：期望 sql_upgrade_$Expected.sql，实际是 $($Files[$i].Path)。升级文件根目录不完整：$UpgradeRoot"
        }
    }
    return $Files
}

function Assert-SqlUpgradeFileVersion {
    param(
        [Parameter(Mandatory)][string]$Path,
        [Parameter(Mandatory)][int]$ExpectedVersion
    )
    $Line = Get-Content -Path $Path -TotalCount 1 -Encoding utf8
    $Match = [regex]::Match("$Line", '^--\s*user_version:\s*(\d+)\s*$')
    if (-not $Match.Success) {
        throw "升级文件首行缺少版本声明（应为 '-- user_version: $ExpectedVersion'）：$Path"
    }
    $Declared = [int]$Match.Groups[1].Value
    if ($Declared -ne $ExpectedVersion) {
        throw "升级文件版本声明与文件名不一致：$Path 声明 $Declared，按文件名应为 $ExpectedVersion"
    }
}

function Backup-SqlUpgradeDatabase {
    param(
        [Parameter(Mandatory)][string]$DatabasePath,
        [Parameter(Mandatory)][string]$BackupDir,
        [Parameter(Mandatory)][int]$Version
    )
    if (-not (Test-Path $BackupDir)) {
        New-Item -ItemType Directory -Path $BackupDir -Force | Out-Null
    }
    $Name = [System.IO.Path]::GetFileNameWithoutExtension($DatabasePath)
    $Stamp = Get-Date -Format 'yyyy_MM_dd_HH_mm_ss'
    $Target = Join-Path $BackupDir "$($Name)_v$($Version)_$Stamp.db"
    $Sides = @('-wal', '-shm')

    Copy-Item -Path $DatabasePath -Destination $Target -Force
    foreach ($Side in $Sides) {
        if (Test-Path "$DatabasePath$Side") {
            Copy-Item -Path "$DatabasePath$Side" -Destination "$Target$Side" -Force
        }
    }
    return $Target
}

function Invoke-SqlUpgradeStep {
    param(
        [Parameter(Mandatory)][string]$SqliteExe,
        [Parameter(Mandatory)][string]$DatabasePath,
        [Parameter(Mandatory)][string]$SqlPath,
        [Parameter(Mandatory)][int]$FromVersion
    )
    $ToVersion = $FromVersion + 1
    $Arguments = @(
        '-batch'
        '-bail'
        '-cmd', '.timeout 5000'
        '-cmd', 'PRAGMA foreign_keys = OFF;'
        $DatabasePath
        'BEGIN IMMEDIATE;'
        ".read $SqlPath"
        "PRAGMA user_version = $ToVersion;"
        'COMMIT;'
    )
    $Output = & $SqliteExe @Arguments 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "升级 $FromVersion -> $ToVersion 失败（退出码 $LASTEXITCODE，文件 $SqlPath）：`n$($Output -join "`n")"
    }
    if ($Output) {
        Write-Host ($Output -join "`n")
    }
    return $ToVersion
}

function Assert-SqlUpgradeDatabase {
    param(
        [Parameter(Mandatory)][string]$SqliteExe,
        [Parameter(Mandatory)][string]$DatabasePath,
        [Parameter(Mandatory)][int]$ExpectedVersion
    )
    $Version = Get-SqlUpgradeVersion -SqliteExe $SqliteExe -DatabasePath $DatabasePath
    if ($Version -ne $ExpectedVersion) {
        throw "升级后 user_version 应为 $ExpectedVersion，实际为 $Version"
    }
    $Output = & $SqliteExe -batch -noheader -list $DatabasePath 'PRAGMA foreign_key_check;' 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "foreign_key_check 执行失败（退出码 $LASTEXITCODE）：$($Output -join "`n")"
    }
    $Violations = @($Output | Where-Object { "$_".Trim() -ne '' })
    if ($Violations.Count -gt 0) {
        throw "升级后存在 $($Violations.Count) 条外键违规：`n$($Violations -join "`n")"
    }
}

function Invoke-DatabaseUpgrade {
    <#
    .SYNOPSIS
      用 sqlite.exe 执行 sql_upgrade_<N>.sql，把数据库升到最新版本。
    .DESCRIPTION
      user_version == 0 时视为「库结构已经是最新」（exe 的 upgrade_init 按当前结构建表），
      不执行任何迁移文件，直接把版本号写成最新文件号。
    #>
    param(
        [Parameter(Mandatory)][string]$UpgradeRoot,
        [Parameter(Mandatory)][string]$DatabasePath,
        [Parameter(Mandatory)][string]$SqliteExe,
        [string]$BackupDir,
        [switch]$SkipBackup,
        [switch]$WhatIf
    )

    $UpgradeRoot = [System.IO.Path]::GetFullPath($UpgradeRoot)
    $DatabasePath = [System.IO.Path]::GetFullPath($DatabasePath)
    $SqliteExe = [System.IO.Path]::GetFullPath($SqliteExe)
    if (-not $BackupDir) {
        $BackupDir = Join-Path (Split-Path -Parent $DatabasePath) 'backup'
    }
    $BackupDir = [System.IO.Path]::GetFullPath($BackupDir)

    if (-not (Test-Path -Path $UpgradeRoot -PathType Container)) {
        throw "升级文件根目录不存在：$UpgradeRoot"
    }
    if (-not (Test-Path -Path $DatabasePath -PathType Leaf)) {
        throw "数据库文件不存在：$DatabasePath"
    }
    if (-not (Test-Path -Path $SqliteExe -PathType Leaf)) {
        throw "sqlite.exe 不存在：$SqliteExe"
    }

    $ExeCheck = & $SqliteExe -batch -version 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "sqlite.exe 无法执行（退出码 $LASTEXITCODE）：$SqliteExe`n$($ExeCheck -join "`n")"
    }
    Write-Host "sqlite: $($ExeCheck -join ' ')"

    $Plan = Get-SqlUpgradePlan -UpgradeRoot $UpgradeRoot
    $Latest = $Plan[-1].Version + 1
    $Current = Get-SqlUpgradeVersion -SqliteExe $SqliteExe -DatabasePath $DatabasePath
    Write-Host "数据库 $DatabasePath 当前版本 $Current，最新版本 $Latest"

    if ($Current -gt $Latest) {
        throw "数据库版本 $Current 高于升级文件的最新版本 $Latest：该库由更新版本的程序创建，不能用当前的升级文件处理"
    }
    if ($Current -eq $Latest) {
        Write-Host "已是最新版本 $Latest，无需升级"
        return [PSCustomObject]@{ From = $Current; To = $Latest; Steps = @(); BackupPaths = @() }
    }

    if ($Current -eq 0) {
        if ($WhatIf) {
            Write-Host "[WhatIf] 版本 0：不执行迁移文件，直接把 user_version 写成 $Latest"
        }
        else {
            Write-Host "版本 0：库结构按当前定义创建，不执行迁移文件，直接写入版本号 $Latest"
            Set-SqlUpgradeVersion -SqliteExe $SqliteExe -DatabasePath $DatabasePath -Version $Latest
            Assert-SqlUpgradeDatabase -SqliteExe $SqliteExe -DatabasePath $DatabasePath -ExpectedVersion $Latest
        }
        return [PSCustomObject]@{ From = 0; To = $Latest; Steps = @(); BackupPaths = @() }
    }

    $BackupPaths = @()
    $Steps = @()
    for ($Version = $Current; $Version -lt $Latest; $Version++) {
        $File = $Plan | Where-Object { $_.Version -eq $Version } | Select-Object -First 1
        Assert-SqlUpgradeFileVersion -Path $File.Path -ExpectedVersion ($Version + 1)

        if ($WhatIf) {
            Write-Host "[WhatIf] $Version -> $($Version + 1)：$($File.Path)"
            $Steps += "$Version->$($Version + 1)"
            continue
        }

        if (-not $SkipBackup) {
            $BackupPath = Backup-SqlUpgradeDatabase -DatabasePath $DatabasePath -BackupDir $BackupDir -Version $Version
            $BackupPaths += $BackupPath
            Write-Host "已备份到 $BackupPath"
        }

        Write-Host "执行 $Version -> $($Version + 1)：$($File.Path)"
        $null = Invoke-SqlUpgradeStep -SqliteExe $SqliteExe -DatabasePath $DatabasePath -SqlPath $File.Path -FromVersion $Version
        $Steps += "$Version->$($Version + 1)"
    }

    if (-not $WhatIf) {
        Assert-SqlUpgradeDatabase -SqliteExe $SqliteExe -DatabasePath $DatabasePath -ExpectedVersion $Latest
        Write-Host "升级完成：$Current -> $Latest"
    }
    return [PSCustomObject]@{ From = $Current; To = $Latest; Steps = $Steps; BackupPaths = $BackupPaths }
}

Export-ModuleMember -Function Invoke-DatabaseUpgrade
