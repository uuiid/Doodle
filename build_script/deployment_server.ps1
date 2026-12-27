param (
    [switch]$CopyServer,
    [switch]$BuildSd2 
)

$OutputEncoding = [System.Text.Encoding]::UTF8
$ErrorActionPreference = 'Stop'

Import-Module -Name $PSScriptRoot\DoodlePackageFun.psm1 -Force
if ($BuildSd2) {
    $Sd_path = Initialize-Sd2
    $Sd_wsl_path = ($Sd_path -replace '\\', '/') -replace '^([A-Z]):', '/mnt/$1' -replace '^/mnt/([A-Z])', { "/mnt/" + $_.Groups[1].Value.ToLower() }
    wsl rsync -avz --delete -e "ssh -i ~/.ssh/id_ed25519_deploy" "$Sd_wsl_path/" zyb@192.168.20.188:/home/zyb/nginx/html/sd2
    return;
}

if (-not (Test-Path "$PSScriptRoot/../../build/pack")) {
    New-Item -ItemType Directory -Path "$PSScriptRoot/../../build/pack" | Out-Null
}

$DoodleOut = Convert-Path "$PSScriptRoot/../../build/pack"
Initialize-Doodle -OutPath $DoodleOut -BackupPdb:$CopyServer

&Robocopy "$DoodleOut" "\\192.168.40.188\Dev\tmp" /MIR /xf "*.zip" /w:1 /NDL /NFL
&Robocopy "$DoodleOut" "\\192.168.40.188\Dev\tmp" /s  /w:1 /NDL /NFL
&Robocopy "$PSScriptRoot\..\script\sql_upgrade" "\\192.168.40.188\Dev\tmp\sql_upgrade" /MIR /w:1 /NDL /NFL
Copy-Item -Path "$PSScriptRoot\DbUpgrade.psm1" -Destination "\\192.168.40.188\Dev\tmp\DbUpgrade.psm1" -Force
Unblock-File -Path "\\192.168.40.188\Dev\tmp\DbUpgrade.psm1"

$NewSession = New-ServerPSSession
$KitsuCookies = (Get-ItemProperty -Path HKLM:\SOFTWARE\Doodle -Name kitsu_cookies).kitsu_cookies;

Invoke-Command -Session $NewSession -ArgumentList $KitsuCookies, $CopyServer -ScriptBlock {
    param ($KitsuCookies, $CopyServer)
    # Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
    Import-Module -Name "D:\tmp\DbUpgrade.psm1" -Force
    $Target = "D:\kitsu"
    $TargetData = "D:\kitsu_data"
    $Tmp = "D:\tmp"
    $timestamp = Get-Date -Format o | ForEach-Object { $_ -replace ":", "." }
    $LogPath = "$env:TEMP\build_$timestamp.log"
    &robocopy "$Tmp\dist" "$Target\dist" /XF web.config "索以魔盒.exe" "SyAIStudio.exe" /MIR /w:1 /NDL /NFL
    &Robocopy "$Tmp\time" "$TargetData\time" /MIR /w:1 /NDL /NFL
    &Robocopy "$Tmp\seedance2" "$TargetData\seedance2" /MIR /w:1 /NDL /NFL
    Copy-Item -Path "$Tmp\version.txt" -Destination "$TargetData\version.txt" -Recurse -Force
    if (!$CopyServer) { return; }

    $Kitsu_Ip = "127.0.0.1"
    #    Compare-Object -ReferenceObject (Get-Content -Path "D:\tmp\bin\file_association_http.exe") -DifferenceObject (Get-Content -Path "D:\kitsu\bin\file_association_http.exe") $Using:CopyServer
    
    $headers = @{
        "Authorization" = "Bearer $KitsuCookies"
    }
    $Target = "D:"
    # 进行数据库升级
    $database_path = "C:\kitsu_new.database"
    
    $CurrentServers = $null;
    $StoppedServers = $null;
    foreach ($server in (Get-Service "doodle_kitsu_*" | Sort-Object Status)) {
        if ($server.Status -eq "Stopped") {
            $StoppedServers = $server;
        }
        else {
            $CurrentServers = $server;
        }
    }
    if ($CurrentServers -ne $null -and $StoppedServers -ne $null) {
        if ((Get-FileHash "$Target\$($StoppedServers.Name)\bin\doodle_kitsu_supplement.exe").Hash -ne (Get-FileHash "$Tmp\bin\doodle_kitsu_supplement.exe").Hash) {
            # 1. 更新服务
            Write-Host "更新服务 $($StoppedServers.Name)"
            &robocopy "$Tmp\bin" "$Target\$($StoppedServers.Name)\bin" /MIR /unilog+:$LogPath /w:1 /NDL /NFL | Out-Null
            # 2. 停止旧的服务
            Write-Host "使用 Kitsu http://$Kitsu_Ip/api/doodle/stop-server 进行更新"
            # 兼容5.1版本 需要加 -UseBasicParsing
            if ($PSVersionTable.PSVersion.Major -lt 6) {
                Invoke-WebRequest -Uri "http://$Kitsu_Ip/api/doodle/stop-server" -Method Post -Headers $headers -UseBasicParsing
            }
            else {
                Invoke-WebRequest -Uri "http://$Kitsu_Ip/api/doodle/stop-server" -Method Post -Headers $headers
            }
            # 3. 升级数据库
            $Arguments = @{
                UpgradeRoot  = (Convert-Path "D:\tmp\sql_upgrade")
                DatabasePath = (Convert-Path $database_path)
                SqliteExe    = (Convert-Path "D:\sqlite3.exe")
                SkipBackup   = $true
            }
            $Result = Invoke-DatabaseUpgrade @Arguments
            Write-Host "版本 $($Result.From) -> $($Result.To)"
            # 4. 启动新的服务
            Start-Service -InputObject $StoppedServers
            # 5. 设置旧的服务为手动启动 新的服务为自动启动
            Set-Service -Name $StoppedServers.Name -StartupType Automatic
            Set-Service -Name $CurrentServers.Name -StartupType Manual 
            Write-Host "服务 $($CurrentServers.Name) 未停止 将在 $((Get-Date).AddMinutes(20)) 停止，设置为手动启动"
        }
    }
    else {
        Write-Host "未找到服务 $($CurrentServers.Name) 或 $($StoppedServers.Name) 请检查服务状态"
    }

}

# 清除 zip文件
Remove-Item -Path "$DoodleOut" -Include "*.zip" -Recurse -Force
