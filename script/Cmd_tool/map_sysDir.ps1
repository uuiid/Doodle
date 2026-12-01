Write-Host " 准备测试服务器 .... 请点击确认按钮并等待完成..."
class map_dir {
    [string]$link;
    [string]$source;
    [string]$name;
}

$map_item = @(
    [map_dir]@{ link = "C:\sy\ChengXv_8"; source = "\\192.168.10.250\public\Prism_projects"; name = "程序开发_250" },
    [map_dir]@{ link = "C:\sy\ChengXv"; source = "\\192.168.10.250\public\Prism_projects"; name = "程序开发_250" },
    [map_dir]@{ link = "C:\sy\donghuagongxiang_8"; source = "\\192.168.10.250\public\动画共享"; name = "动画共享_250" },
    [map_dir]@{ link = "C:\sy\donghuagongxiang"; source = "\\192.168.10.250\public\动画共享"; name = "动画共享_250" },
    [map_dir]@{ link = "C:\sy\HouQi_8"; source = "\\192.168.10.250\public\HouQi"; name = "后期_250" },
    [map_dir]@{ link = "C:\sy\HouQi"; source = "\\192.168.10.250\public\HouQi"; name = "后期_250" },
    [map_dir]@{ link = "C:\sy\jianji_250"; source = "\\192.168.10.250\public\11-剪辑"; name = "剪辑_250" },
    [map_dir]@{ link = "C:\sy\JianJi_9"; source = "\\192.168.10.218\jianji"; name = "剪辑_218" },
    [map_dir]@{ link = "C:\sy\HouQi_9"; source = "\\192.168.10.218\houqi"; name = "后期_218" },
    [map_dir]@{ link = "C:\sy\JianJi_8"; source = "\\192.168.10.240\public\剪辑_240"; name = "剪辑_240" },
    [map_dir]@{ link = "C:\sy\JianJi"; source = "\\192.168.10.240\public\剪辑_240"; name = "剪辑_240" },
    [map_dir]@{ link = "C:\sy\doodle"; source = "\\192.168.10.242\public\doodle"; name = "软件" },

    [map_dir]@{ link = "C:\sy\WuDiJianHun_8"; source = "\\192.168.10.240\public\WuDiJianHun"; name = "无敌剑魂_240" },
    [map_dir]@{ link = "C:\sy\WuDiJianHun"; source = "\\192.168.10.240\public\WuDiJianHun"; name = "无敌剑魂_240" },
    [map_dir]@{ link = "C:\sy\LianQiShiWanNian_8"; source = "\\192.168.10.253\public\LianQiShiWanNian"; name = "炼气十万年_240" },
    [map_dir]@{ link = "C:\sy\LianQiShiWanNian"; source = "\\192.168.10.253\public\LianQiShiWanNian"; name = "炼气十万年_240" },
    [map_dir]@{ link = "C:\sy\WGXD"; source = "\\192.168.10.242\public\WGXD"; name = "万古邪帝_240" },
    [map_dir]@{ link = "C:\sy\LongMaiWuShen"; source = "\\192.168.10.240\public\LongMaiWuShen"; name = "龙脉武神_240" },

    [map_dir]@{ link = "C:\sy\SSWH"; source = "\\192.168.10.240\public\SSWH"; name = "双生武魂_240" },
    [map_dir]@{ link = "C:\sy\WDSXTQL"; source = "\\192.168.10.242\public\WDSXTQL"; name = "我的师兄太强了_240" },
    [map_dir]@{ link = "C:\sy\ZMLCLWDSWD"; source = "\\192.168.10.240\public\ZMLCLWDSWD"; name = "宗门里除了我都是卧底_240" },
    [map_dir]@{ link = "C:\sy\WSMSHWDL"; source = "\\192.168.10.242\public\WSMSHWDL"; name = "我什么时候无敌了_242" },
    [map_dir]@{ link = "C:\sy\DJ_PV"; source = "\\192.168.10.242\public\DJ_PV"; name = "DJ_PV" },
    [map_dir]@{ link = "C:\sy\JJ_DJ"; source = "\\192.168.10.242\public\JJ_DJ"; name = "JJ_DJ" },
    [map_dir]@{ link = "C:\sy\AssetLibrary"; source = "\\192.168.10.242\public\AssetLibrary"; name = "AssetLibrary" },
    [map_dir]@{ link = "C:\sy\ZM_DJ"; source = "\\192.168.10.253\public\ZM_DJ"; name = "我带着世界玩穿越" },
    [map_dir]@{ link = "C:\sy\ShouQianZX"; source = "\\192.168.10.250\public\ShouQianZX"; name = "ShouQianZX" },
    [map_dir]@{ link = "C:\sy\LQSWN_JCB"; source = "\\192.168.10.253\public\LQSWN_JCB"; name = "LQSWN_JCB" },
    [map_dir]@{ link = "C:\sy\DYX"; source = "\\192.168.10.253\public\DYX"; name = "DYX" },
    [map_dir]@{ link = "C:\sy\GHZ"; source = "\\192.168.10.253\public\GHZ"; name = "GHZ" },
    [map_dir]@{ link = "C:\sy\DXSMR"; source = "\\192.168.10.253\public\DXSMR"; name = "DXSMR" }
)

$HostProbeTimeoutMs = 2000
$script:host_reachable = @{}

function Get-UncHost {
    param([string]$in_path)
    $i_host = $null
    if ([System.Uri]::TryCreate($in_path, [System.UriKind]::Absolute, [ref]$i_host) -and $i_host.IsUnc) {
        return $i_host.Host
    }
    if ($in_path -match '^\\\\\?\\UNC\\([^\\]+)') {
        return $Matches[1]
    }
    return $null
}

function Test-HostReachable {
    param([string]$in_host)
    if ([string]::IsNullOrWhiteSpace($in_host)) { return $true }
    if ($script:host_reachable.ContainsKey($in_host)) { return $script:host_reachable[$in_host] }
    Write-Host "    探测主机 $in_host ... " -NoNewline
    $l_client = [System.Net.Sockets.TcpClient]::new()
    try {
        $l_task = $l_client.ConnectAsync($in_host, 445)
        $l_ok = $l_task.Wait($HostProbeTimeoutMs) -and $l_client.Connected
    }
    catch {
        $l_ok = $false
    }
    finally {
        $l_client.Dispose()
    }
    if ($l_ok) {
        Write-Host "可连接"
    }
    else {
        Write-Host "不可达，跳过"
    }
    $script:host_reachable[$in_host] = $l_ok
    return $l_ok
}

function Test-ItemHostReachable {
    param([map_dir]$in_item)
    return (Test-HostReachable (Get-UncHost $in_item.source)) -and (Test-HostReachable (Get-UncHost $in_item.link))
}

function Write-ProgressStep {
    param([string]$in_text, [int]$in_index, [int]$in_total)
    Write-Host "[$in_index/$in_total] $in_text"
}

function Add-SyDir {
    $main_ini = @"
[.ShellClassInfo]
InfoTip=@Shell32.dll,-12688
IconFile=%SystemRoot%\system32\mydocs.dll
IconIndex=-101
IconResource=C:\WINDOWS\System32\SHELL32.dll,43

[{F29F85E0-4FF9-1068-AB91-08002B27B3D9}]
    Prop2 = 31,索以文化
    Prop3 = 31,secret
    Prop4 = 31,John Doe
    Prop5 = 31,how it works
    Prop6 = 31,this is comment

[ViewState]
Mode = 
Vid = {137E7700-3573-11CF-AE69-08002B2E1262}
FolderType=
Logo =

"@;
    try {
        foreach ($i in Get-Childitem -Path "C:\sy" -Force -ErrorAction Stop) {
            $path = "C:\sy\" + $i.Name
            try {
                (Get-Item -Path $path -Force -ErrorAction Stop).Delete()
                Write-Host "删除 $path"
            }
            catch {
                Write-Warning "删除 $path 失败: $($_.Exception.Message)"
            }
        }
    }
    catch {
        Write-Warning "枚举 C:\sy 失败: $($_.Exception.Message)"
    }
    if (-not (Test-Path -Path "C:\sy")) {
        try {
            New-Item -Path "C:\sy" -ItemType Directory -ErrorAction Stop | Out-Null
        }
        catch {
            Write-Warning "创建 C:\sy 失败: $($_.Exception.Message)"
            return
        }
    }
    Set-Content -Path "C:\sy\desktop.ini" -Value $main_ini -Encoding "unicode" -Force -ErrorAction Stop
    $file = Get-Item -Path "C:\sy\desktop.ini" -Force -ErrorAction Stop
    $file.Attributes = 'Archive, System, Hidden'
}

function Add-SymLink {
    $l_total = $map_item.Count
    $l_index = 0
    foreach ($item in $map_item) {
        $l_index++
        Write-ProgressStep "$($item.source)" $l_index $l_total
        if (-not (Test-ItemHostReachable $item)) {
            Write-Host "    主机不可达，取消映射 $($item.link)"
            continue
        }
        try {
            $null = Get-Childitem -Path $item.source -ErrorAction Stop
            if (Test-Path -Path $item.source) {
                if (Test-Path -Path $item.link) {
                    (Get-Item -Path $item.link -Force -ErrorAction Stop).Delete()
                }
                New-Item -ItemType SymbolicLink -Path $item.link -Target $item.source -ErrorAction Stop | Out-Null
                Write-Host "    已映射 $($item.link)"
            }
            else {
                Write-Host "    源目录不存在，跳过 $($item.source)"
            }
        }
        catch {
            Write-Warning "映射 $($item.link) 失败: $($_.Exception.Message)"
        }
    }
}

function Add-Tile {
    $l_total = $map_item.Count
    $l_index = 0
    foreach ($item in $map_item) {
        $l_index++
        Write-ProgressStep "$($item.source) 的别名" $l_index $l_total
        if (-not (Test-ItemHostReachable $item)) {
            Write-Host "    主机不可达，不写入"
            continue
        }
        $ini = $item.source + "\desktop.ini"
        $con = @"
[.ShellClassInfo]
InfoTip=@Shell32.dll,-12688
IconFile=%SystemRoot%\system32\mydocs.dll
IconIndex=-101
IconResource=C:\WINDOWS\System32\SHELL32.dll,43

[{F29F85E0-4FF9-1068-AB91-08002B27B3D9}]
    Prop2 = 31,$( $item.name )
    Prop3 = 31,secret
    Prop4 = 31,John Doe
    Prop5 = 31,how it works
    Prop6 = 31,this is comment

"@
        try {
            Set-Content -Path $ini -Value $con -Encoding "unicode" -Force -ErrorAction Stop
            $file = Get-Item -Path $ini -Force -ErrorAction Stop
            $file.Attributes = 'Archive, System, Hidden'
            Write-Host "    已写入 $ini"
        }
        catch {
            Write-Warning "写入 $ini 失败: $($_.Exception.Message)"
        }
    }
}
Add-SymLink;
Add-Tile;
Add-SyDir;
# ps2exe E:\Doodle\script\Cmd_tool\map_sysDir.ps1 E:\Doodle\script\Cmd_tool\run5.5.exe -requireAdmin
