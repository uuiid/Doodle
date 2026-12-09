# 弱网下把已存在的 UnrealEngine 工作仓库从浅克隆/部分克隆补成完整历史。
# 用法：
#   pwsh -File script\clone_ue.ps1                 # 从断点续跑，直到完成或重试耗尽
#   pwsh -File script\clone_ue.ps1 -Status         # 只看当前进度
#   pwsh -File script\clone_ue.ps1 -Reset          # 清空进度记录后重来
#   pwsh -File script\clone_ue.ps1 -Checkout       # 历史补完后顺带检出工作区（默认不检出，见下）
# 默认只补提交历史、不检出工作区：部分克隆下 checkout 要为每个缺失 blob 单独向远端要，
# UE 是十几万个对象且没有进度输出，看着就像卡死。需要工作区时，历史到手后单独执行
# `git checkout -f <分支>`，或配合 sparse-checkout 只取所需目录。
# 先确认 UnrealEngine 目录可写：脚本会更新 .git 内的 FETCH_HEAD / refs / objects，
# 权限不足时 git 会报 `cannot open .git/FETCH_HEAD: Permission denied`。
# 需要的实际提交由「已完成窗口」状态文件驱动，中途失败直接用同一条命令重跑即可。
# 状态文件（done.txt / clone_ue.log）写在 build\clone_ue_state，不进 git 仓库。
# 超时处理：先请求优雅退出，未退出再杀整棵进程树，然后清理 .git 下的残留 *.lock（proto.lock 除外）。

[CmdletBinding()]
param(
    # 每次请求多少个提交；UE 单分支约 35 万提交，2000 一份大约 175 次
    # 必须足够小：--depth 是绝对值，且每个窗口的 pack 只能整包收下（断了就得从头再来），
    # 1 万的窗口在弱网下单包上百 MB，往往撑不到传完；2000 个提交的 pack 只有十几 MB
    [int]$WindowSize = 2000,
    # 按住 Ctrl+C 也不会杀掉 git：让当前窗口把 pack 收完，否则这个窗口又白跑一次
    [switch]$KeepGoingOnCtrlC,
    # 单次 git 命令的网络上限（秒）；超时即按失败处理、写断点退出
    [int]$FetchTimeoutSec = 7200,
    # 超时后先请求优雅退出，等这么久仍未退出才强杀
    [int]$GracefulKillSec = 15,
    # 单个窗口失败后的重试次数
    [int]$MaxRetry = 10,
    # 首次重试等待秒数，之后指数退避，上限 RetryWaitMax
    [int]$RetryWaitSec = 10,
    # 重试前等待残留锁释放的上限（秒），超时后按进程情况决定是否清理
    [int]$LockWaitSec = 120,
    [int]$RetryWaitMaxSec = 100,
    # 只补提交历史，不下载文件内容（blob）；真正需要 blob 时再跑 git backfill
    [switch]$SkipBackfill,
    # 兼容旧用法：等效于不加 -Checkout
    [switch]$SkipCheckout,
    # 历史补完后检出工作区。部分克隆下 checkout 要为每个缺失 blob 逐个向远端要，
    # UE 是十几万个小请求、且没有任何进度输出，看着就像卡死，所以默认不检出
    [switch]$Checkout,
    # 只打印计划，不执行任何 fetch
    [switch]$DryRun,
    # 打印进度与仓库状态后退出
    [switch]$Status,
    # 清空状态目录（对象库不会回退，已下载的内容保留）
    [switch]$Reset,
    # 新克隆时使用的上游地址
    [string]$RemoteUrl = "git@github.com:EpicGames/UnrealEngine.git",
    # 目标分支
    [string]$Branch = "5.7"
)

$ErrorActionPreference = "Stop"
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..\UnrealEngine")).Path
$StateDir = Join-Path $PSScriptRoot "..\build\clone_ue_state"
$DoneFile = Join-Path $StateDir "done.txt"
$LogFile = Join-Path $StateDir "clone_ue.log"

# 结束 git 进程及其整棵子进程树；-GracefulSec 先发关闭请求，超时返回 $false 由调用方决定是否强杀
function Stop-ProcessTree {
    param(
        [System.Diagnostics.Process]$Process,
        [int]$GracefulSec = 0,
        [switch]$Force
    )
    try {
        if ($Process.HasExited) { return $true }
        if (-not $Force -and $GracefulSec -gt 0) {
            try { $null = $Process.CloseMainWindow() } catch { }
            if ($Process.WaitForExit($GracefulSec * 1000)) { return $true }
        }
        $Process.Refresh()
        if (-not $Process.HasExited) { $Process.Kill($true) }
        $null = $Process.WaitForExit(15000)
    }
    catch {
        Write-Log "终止进程树失败: $($_.Exception.Message)" "WARN"
    }
    # Kill(true) 只结束了 Windows 上已知的子进程，git-remote-*/ssh/index-pack 可能仍残留
    foreach ($name in @("git", "git-remote-https", "git-remote-ssh", "git-index-pack", "git-pack-objects", "git-fetch-pack", "ssh")) {
        Get-Process -Name $name -ErrorAction SilentlyContinue | ForEach-Object {
            try { $_.Kill($true) } catch { }
        }
    }
    $Process.Refresh()
    return $Process.HasExited
}

# 列出仓库内所有 *.lock；git 正常结束会自行删除，留下的即为崩溃/强杀残留
function Get-RepoLocks {
    $gitDir = Join-Path $Repo ".git"
    if (-not (Test-Path $gitDir)) { return @() }
    return @(Get-ChildItem -Path $gitDir -Filter "*.lock" -Recurse -File -ErrorAction SilentlyContinue)
}

# 确认无 git 进程后删除残留锁；
# 注意 proto.lock 是 .git 的普通文件（记录协议版本），不是锁，必须排除
function Clear-StaleLocks {
    $gitAlive = @(Get-Process -Name "git", "git-remote-https", "git-remote-ssh", "git-index-pack", "git-pack-objects" -ErrorAction SilentlyContinue)
    if ($gitAlive.Count -gt 0) {
        Write-Log "仍有 $($gitAlive.Count) 个 git 进程在运行，跳过残留锁清理" "WARN"
        return $false
    }
    $locks = Get-RepoLocks | Where-Object { $_.Name -ne "proto.lock" }
    if ($locks.Count -eq 0) { return $true }
    foreach ($lock in $locks) {
        Write-Log "删除残留锁 $($lock.FullName)" "WARN"
        Remove-Item -Path $lock.FullName -Force -ErrorAction SilentlyContinue
    }
    return $true
}

# 等待指定锁文件消失，最多等 TimeoutSec 秒
function Wait-LockCleared {
    param([string[]]$LockPaths, [int]$TimeoutSec = 60)
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $deadline) {
        $alive = @($LockPaths | Where-Object { Test-Path $_ })
        if ($alive.Count -eq 0) { return $true }
        Start-Sleep -Seconds 2
    }
    return $false
}

function Write-Log {
    param([string]$Message, [string]$Level = "INFO")
    $line = "{0} [{1}] {2}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $Level, $Message
    Write-Host $line
    if (Test-Path $StateDir) {
        Add-Content -Path $LogFile -Value $line -Encoding utf8
    }
}

# Windows 作业对象：脚本进程一退出（含窗口被关、Ctrl+C 打到 pwsh 本身）由内核连带杀掉 git，
# 不用依赖父进程执行清理代码；做不出来（老系统 / 非 Windows）时返回 $null，退化成原来的行为
function Register-KillOnClose {
    param([System.Diagnostics.Process]$Process)
    if ($env:OS -ne "Windows_NT") { return $null }
    try {
        if (-not ("CloneUeJob" -as [type])) {
            Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class CloneUeJob {
    [StructLayout(LayoutKind.Sequential)]
    struct JOBOBJECT_BASIC_LIMIT_INFORMATION {
        public long PerProcessUserTimeLimit;
        public long PerJobUserTimeLimit;
        public uint LimitFlags;
        public UIntPtr MinimumWorkingSetSize;
        public UIntPtr MaximumWorkingSetSize;
        public uint ActiveProcessLimit;
        public UIntPtr Affinity;
        public uint PriorityClass;
        public uint SchedulingClass;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct IO_COUNTERS {
        public ulong ReadOperationCount;
        public ulong WriteOperationCount;
        public ulong OtherOperationCount;
        public ulong ReadTransferCount;
        public ulong WriteTransferCount;
        public ulong OtherTransferCount;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct JOBOBJECT_EXTENDED_LIMIT_INFORMATION {
        public JOBOBJECT_BASIC_LIMIT_INFORMATION BasicLimitInformation;
        public IO_COUNTERS IoInfo;
        public UIntPtr ProcessMemoryLimit;
        public UIntPtr JobMemoryLimit;
        public UIntPtr PeakProcessMemoryUsed;
        public UIntPtr PeakJobMemoryUsed;
    }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr CreateJobObject(IntPtr attributes, string name);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool SetInformationJobObject(IntPtr job, int infoClass, ref JOBOBJECT_EXTENDED_LIMIT_INFORMATION info, uint length);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll")]
    static extern bool CloseHandle(IntPtr handle);
    public static IntPtr Create() {
        IntPtr job = CreateJobObject(IntPtr.Zero, null);
        if (job == IntPtr.Zero) { return IntPtr.Zero; }
        var info = new JOBBASIC();
        info.BasicLimitInformation.LimitFlags = 0x2000;
        if (!SetInformationJobObject(job, 9, ref info, (uint)Marshal.SizeOf(info))) {
            CloseHandle(job);
            return IntPtr.Zero;
        }
        return job;
    }
    public static bool Assign(IntPtr job, IntPtr process) {
        return AssignProcessToJobObject(job, process);
    }
    public static void Close(IntPtr job) {
        if (job != IntPtr.Zero) { CloseHandle(job); }
    }
}
"@
        }
        $job = [CloneUeJob]::Create()
        if ($job -eq [IntPtr]::Zero) { return $null }
        if (-not [CloneUeJob]::Assign($job, $Process.Handle)) {
            [CloneUeJob]::Close($job)
            return $null
        }
        return $job
    }
    catch {
        return $null
    }
}

function Remove-KillOnClose {
    param($Job)
    if ($Job -and $Job -ne [IntPtr]::Zero) {
        try { [CloneUeJob]::Close($Job) } catch { }
    }
}

# 所有 git 都经这里走：固定 UTF-8、禁用交互提示、可超时，返回输出与退出码
function Invoke-Git {
    param(
        [string[]]$Arguments,
        [int]$TimeoutSec = 0,
        [switch]$AllowFail
    )
    $psi = [System.Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = "git"
    foreach ($a in $Arguments) { $psi.ArgumentList.Add($a) }
    $psi.WorkingDirectory = $Repo
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.UseShellExecute = $false
    $psi.StandardOutputEncoding = [System.Text.UTF8Encoding]::new($false)
    $psi.Environment["GIT_TERMINAL_PROMPT"] = "0"
    # 沿用环境里已设置的 GIT_SSH_COMMAND（例如指定 OpenSSH 绝对路径），只在末尾追加保活参数
    $sshBase = if ($env:GIT_SSH_COMMAND) { $env:GIT_SSH_COMMAND } else { "ssh" }
    $psi.Environment["GIT_SSH_COMMAND"] = "$sshBase -o ServerAliveInterval=30 -o ServerAliveCountMax=6"
    $psi.Environment["LC_ALL"] = "C"
    $p = [System.Diagnostics.Process]::Start($psi)
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $errTask = $p.StandardError.ReadToEndAsync()
    # 父进程一死（关终端、Ctrl+C 打到 pwsh）git 就成孤儿继续跑，下一次运行会因「有 git 在跑」直接退出
    $job = Register-KillOnClose -Process $p
    $limitMs = if ($TimeoutSec -gt 0) { [int][Math]::Min([int64]$TimeoutSec * 1000, [int64][int]::MaxValue) } else { [int]::MaxValue }
    if (-not $p.WaitForExit($limitMs)) {
        Write-Log "git $($Arguments -join ' ') 超过 ${TimeoutSec}s，先尝试优雅终止" "WARN"
        if (-not (Stop-ProcessTree -Process $p -GracefulSec $GracefulKillSec)) {
            Write-Log "进程未在 ${GracefulKillSec}s 内自行退出，强制杀进程树" "WARN"
            Stop-ProcessTree -Process $p -Force
        }
        Clear-StaleLocks
        if (-not $AllowFail) { throw "git 超时: $($Arguments -join ' ')" }
        return @{ Code = -1; Out = ""; Err = "timeout" }
    }
    $p.WaitForExit()
    $out = $outTask.Result
    $err = $errTask.Result
    if ($p.ExitCode -ne 0 -and -not $AllowFail) {
        throw ("git 失败 (exit {0}): git {1}`n{2}{3}" -f $p.ExitCode, ($Arguments -join " "), $out, $err)
    }
    Remove-KillOnClose -Job $job
    return @{ Code = $p.ExitCode; Out = $out; Err = $err }
}

function Get-GitText {
    param([string[]]$Arguments, [switch]$AllowFail)
    $r = Invoke-Git -Arguments $Arguments -AllowFail:$AllowFail
    return $r.Out.Trim()
}

# 池化版：越界读会抛，部分克隆下 .git/objects 里随时可能有别的进程写进新包，
# 偶尔撞上一次不值得让整个窗口重来
function Get-GitTextSoft {
    param([string[]]$Arguments)
    for ($i = 1; $i -le 3; $i++) {
        $r = Invoke-Git -Arguments $Arguments -AllowFail
        if ($r.Code -eq 0) { return $r.Out.Trim() }
        if ($i -lt 3) { Start-Sleep -Seconds 1 }
    }
    return ""
}

function Test-Git {
    param([string[]]$Arguments)
    return (Invoke-Git -Arguments $Arguments -AllowFail).Code -eq 0
}

function Get-ShallowCount {
    $p = Join-Path $Repo ".git\shallow"
    if (-not (Test-Path $p)) { return 0 }
    return (Get-Content -Path $p).Count
}

function Get-CommitCount {
    param([string]$Rev)
    $n = Get-GitTextSoft @("rev-list", "--count", $Rev)
    if (-not $n) { return 0 }
    return [int]$n
}

function Show-Status {
    if (-not (Test-Path (Join-Path $Repo ".git"))) {
        Write-Host "仓库不存在: $Repo"
        return
    }
    $depth = Get-CommitCount $Branch
    Write-Host "仓库      : $Repo"
    Write-Host "分支      : $Branch"
    Write-Host "提交深度  : $depth"
    Write-Host "shallow   : $(Get-GitText -Arguments @('rev-parse', '--is-shallow-repository'))"
    Write-Host "边界数    : $(Get-ShallowCount)"
    Write-Host "部分克隆  : $(Get-GitText -Arguments @('config', '--get', 'remote.origin.partialclonefilter') -AllowFail)"
    if (Test-Path $DoneFile) {
        $done = @(Get-Content -Path $DoneFile | Where-Object { $_ -and -not $_.StartsWith("#") })
        Write-Host "已完成窗口: $($done.Count)"
        if ($done.Count -gt 0) { Write-Host "最近窗口  : $($done[-1])" }
    }
    else {
        Write-Host "已完成窗口: 0（尚无状态文件）"
    }
}

function Initialize-State {
    if ($Reset -and (Test-Path $StateDir)) {
        Remove-Item -Path $DoneFile -ErrorAction SilentlyContinue
        Write-Log "已清空进度记录（对象库与 refs 不受影响）" "WARN"
    }
    if (-not (Test-Path $StateDir)) {
        New-Item -ItemType Directory -Path $StateDir | Out-Null
    }
    if (-not (Test-Path $DoneFile)) {
        Set-Content -Path $DoneFile -Value "# clone_ue 进度记录：每行一个已完成的 deepen 窗口深度（git rev-list --count 目标分支）" -Encoding utf8
    }
}

function Get-CompletedDepths {
    if (-not (Test-Path $DoneFile)) { return @() }
    return @(Get-Content -Path $DoneFile | Where-Object { $_ -and -not $_.StartsWith("#") } | ForEach-Object { [int]$_ })
}

function Add-CompletedDepth {
    param([int]$Depth)
    Add-Content -Path $DoneFile -Value $Depth -Encoding utf8
}

# 检出工作区：部分克隆下这一步要为每个缺失 blob 单独向远端要（UE 十几万个对象、无进度输出），
# 只在显式给 -Checkout 时才做；失败只是脏工作区，历史不受影响，所以不当作错误
function Invoke-Checkout {
    $sparse = Get-GitText -Arguments @("config", "--get", "core.sparseCheckout") -AllowFail
    if ($sparse -eq "true") {
        $patterns = @(Get-Content -Path (Join-Path $Repo ".git\info\sparse-checkout") -ErrorAction SilentlyContinue | Where-Object { $_ -and -not $_.StartsWith("#") })
        Write-Log "检出 $Branch 到工作区，但仓库开了 sparse-checkout（规则：$($patterns -join ' ')），只会检出规则内的路径；要给整棵树先执行 git sparse-checkout disable" "WARN"
    }
    Write-Log "检出 $Branch 到工作区：部分克隆会按需逐个拉 blob，没有进度输出，可能需要很久"
    $r = Invoke-Git -Arguments @("checkout", "-f", $Branch) -TimeoutSec $FetchTimeoutSec -AllowFail
    if ($r.Code -ne 0) {
        $tail = ($r.Err -split "`r?`n" | Select-Object -Last 5) -join " | "
        Write-Log "检出失败 (exit $($r.Code))：$tail；历史已完整，单独重跑: git checkout -f $Branch" "WARN"
        return $false
    }
    Write-Log "检出完成"
    return $true
}

# 幂等地确保仓库与上游配置存在（全新目录时等价于一次单分支浅克隆）
function Initialize-Repo {
    if (-not (Test-Path (Join-Path $Repo ".git"))) {
        Write-Log "仓库不存在，执行单分支浅克隆到 $Repo"
        New-Item -ItemType Directory -Path $Repo -Force | Out-Null
        $null = Invoke-Git -Arguments @("init") -AllowFail
    }
    $cur = Get-GitText -Arguments @("remote", "get-url", "origin") -AllowFail
    if (-not $cur) {
        Write-Log "配置 origin = $RemoteUrl"
        $null = Invoke-Git -Arguments @("remote", "add", "origin", $RemoteUrl)
    }
    elseif ($cur -ne $RemoteUrl) {
        Write-Log "origin 当前为 $cur，脚本期望 $RemoteUrl；沿用现有 origin，不覆盖" "WARN"
    }

    $hasRef = Test-Git -Arguments @("rev-parse", "--verify", "--quiet", "refs/heads/$Branch")
    $hasRemoteRef = Test-Git -Arguments @("rev-parse", "--verify", "--quiet", "refs/remotes/origin/$Branch")
    if (-not $hasRef) {
        # 首次拉取也走「小窗口重复 fetch」：--depth 是绝对值，先拿 1 个提交再逐窗加厚，
        # 每次请求的 pack 很小、断了只丢一个窗口；原来一次性 --depth=$WindowSize 是一个巨型 pack，断了就从头再来
        Write-Log "首次拉取 $Branch：先取 tip，再按 $WindowSize 逐窗加深"
        $null = Invoke-Git -Arguments @(
            "config", "remote.origin.promisor", "true"
        ) -AllowFail
        $null = Invoke-Git -Arguments @(
            "config", "remote.origin.partialclonefilter", "blob:none"
        ) -AllowFail
        $r = Invoke-Git -Arguments @(
            "fetch", "--progress", "--no-tags", "--depth=1", "--filter=blob:none",
            "origin", "+refs/heads/${Branch}:refs/remotes/origin/$Branch",
            "+refs/heads/${Branch}:refs/heads/$Branch"
        ) -TimeoutSec $FetchTimeoutSec -AllowFail
        if ($r.Code -ne 0) {
            $tail = ($r.Err -split "`r?`n" | Select-Object -Last 5) -join " | "
            Write-Log "首次拉取 tip 失败 (exit $($r.Code))：$tail。稍后用同一条命令重跑即可，已收下的对象不会丢" "ERROR"
            exit 1
        }
        $null = Invoke-Git -Arguments @("config", "branch.$Branch.remote", "origin")
        $null = Invoke-Git -Arguments @("config", "branch.$Branch.merge", "refs/heads/$Branch")
        if ($DoCheckout) { $null = Invoke-Checkout }
        else { Write-Log "未指定 -Checkout，跳过检出（工作区保持空目录）；历史补完后再单独检出" }
        # 只记已经真正到手的深度，后面 while 循环按 done.txt 续跑
        Add-CompletedDepth (Get-CommitCount $Branch)
        return
    }
    $filter = Get-GitText -Arguments @("config", "--get", "remote.origin.partialclonefilter") -AllowFail
    if ($filter -ne "blob:none") {
        Write-Log "origin 的 partialclonefilter 为 '$filter'（期望 blob:none）；加深窗口不带 --filter，会连 blob 一起拉，建议用 -RemoteUrl 指向新目录重跑" "WARN"
    }
    if (-not $hasRemoteRef) {
        $null = Invoke-Git -Arguments @("update-ref", "refs/remotes/origin/$Branch", "refs/heads/$Branch")
    }
}

# 一次窗口：在当前深度上加 WindowSize。--depth 是绝对值，所以要用 rev-list 算出的目标深度
function Invoke-Window {
    param([int]$Target)
    $r = Invoke-Git -Arguments @(
        "fetch", "--progress", "--no-tags", "--filter=blob:none", "--depth=$Target",
        "origin", "+refs/heads/${Branch}:refs/remotes/origin/$Branch"
    ) -TimeoutSec $FetchTimeoutSec -AllowFail
    if ($r.Code -ne 0) {
        $tail = ($r.Err -split "`r?`n" | Select-Object -Last 5) -join " | "
        Write-Log "窗口 depth=$Target 失败 (exit $($r.Code)): $tail" "WARN"
        return $false
    }
    Add-CompletedDepth $Target
    Write-Log "窗口完成：深度 $(Get-CommitCount $Branch)（记录 $Target）"
    return $true
}

# ---------- main ----------
if ($Status) { Show-Status; exit 0 }

Initialize-State
Write-Log "===== clone_ue 开始 ====="
Initialize-Repo

# 首拉分支也会用到；-SkipCheckout 是旧开关，保留别名，等价于不检出
$DoCheckout = $Checkout -and -not $SkipCheckout

if ($DryRun) {
    $cur = Get-CommitCount $Branch
    Write-Log "[DryRun] 当前深度 $cur，shallow=$(Get-GitText -Arguments @('rev-parse', '--is-shallow-repository'))，下一次窗口 depth=$($cur + $WindowSize)，检出=$(if ($DoCheckout) { '开' } else { '关' })"
    Show-Status
    exit 0
}

# 启动前：有 git 进程在跑就不动仓库；没有则清理上次强杀留下的残留锁
$gitRunning = @(Get-Process -Name "git", "git-remote-https", "git-remote-ssh", "git-index-pack", "git-pack-objects" -ErrorAction SilentlyContinue)
if ($gitRunning.Count -gt 0) {
    Write-Log "有 $($gitRunning.Count) 个 git 进程在运行（PID $($gitRunning.Id -join ',')），退出以免破坏仓库" "ERROR"
    exit 2
}
$null = Clear-StaleLocks

$round = 0
while ($true) {
    $shallow = Get-GitText -Arguments @("rev-parse", "--is-shallow-repository") -AllowFail
    $cur = Get-CommitCount $Branch
    if ($cur -eq 0) {
        Write-Log "无法计算 $Branch 深度，仓库状态异常" "ERROR"
        exit 3
    }
    # 深度没有按窗口增长（tip 已经被强制更新过，或上次 fetch 只留下一个断点）就把边界推平后重来，
    # 否则下面「深度没增长」的判定会一醒来就触发，白等一轮
    $done = @(Get-CompletedDepths)
    if ($done.Count -gt 0 -and $cur -lt $done[-1] -and $shallow -eq "true") {
        Write-Log "当前深度 $cur 小于最后完成的窗口 $($done[-1])（tip 被强制更新或上次窗口只落了一半），重置浅边界后重来" "WARN"
        $null = Invoke-Git -Arguments @("fetch", "--depth=1", "--filter=blob:none", "origin", "+refs/heads/${Branch}:refs/remotes/origin/$Branch") -TimeoutSec $FetchTimeoutSec -AllowFail
        $cur = Get-CommitCount $Branch
    }
    if ($shallow -ne "true") {
        Write-Log "仓库已完整（非浅克隆）"
        break
    }
    $target = $cur + $WindowSize
    $round++
    Write-Log "===== 第 $round 轮：depth $cur -> $target ====="

    $ok = $false
    for ($try = 1; $try -le $MaxRetry; $try++) {
        if (Invoke-Window -Target $target) { $ok = $true; break }
        if ($try -lt $MaxRetry) {
            # 重试前必须先等上一轮的锁消失，否则必然重复撞同一个锁，白白耗掉重试次数
            $locks = @(Get-RepoLocks | Where-Object { $_.Name -ne "proto.lock" } | ForEach-Object { $_.FullName })
            if ($locks.Count -gt 0) {
                Write-Log "发现残留锁 $(($locks | ForEach-Object { Split-Path $_ -Leaf }) -join ',')，等待其释放" "WARN"
                if (-not (Wait-LockCleared -LockPaths $locks -TimeoutSec $LockWaitSec)) {
                    $null = Clear-StaleLocks
                }
            }
            $wait = [Math]::Min($RetryWaitSec * [Math]::Pow(2, $try - 1), $RetryWaitMaxSec)
            Write-Log "第 $try 次失败，${wait}s 后重试" "WARN"
            # 按住 Ctrl+C 也不中断当前窗口，让 git 把已经收下的 pack 写完；要停还是关窗口或杀进程
            try { Start-Sleep -Seconds $wait } catch { Write-Log "收到 Ctrl+C，继续重试（-KeepGoingOnCtrlC 生效）" "WARN"; Start-Sleep -Seconds $wait }
        }
    }
    if (-not $ok) {
        Write-Log "连续 $MaxRetry 次失败。断点：深度 $cur，目标 $target。稍后用同一条命令重跑即可继续。" "ERROR"
        Show-Status
        exit 1
    }

    if ((Get-CommitCount $Branch) -le $cur) {
        Write-Log "depth=$target 已成功但深度没有增长，可能是上游历史已到底或 fetch 未生效，退出以免空转" "ERROR"
        Show-Status
        exit 4
    }
}

# 历史完整后：拉 tag，并把 partial clone 的 blob 补齐（可选，耗时最长）
if (-not $SkipBackfill) {
    Write-Log "补齐 tag"
    $null = Invoke-Git -Arguments @("fetch", "--progress", "--tags", "origin") -TimeoutSec $FetchTimeoutSec -AllowFail
    Write-Log "backfill blob（--no-sparse，补全部缺失 blob）"
    $r = Invoke-Git -Arguments @("backfill", "--no-sparse", "--min-batch-size=100") -TimeoutSec $FetchTimeoutSec -AllowFail
    if ($r.Code -ne 0) {
        Write-Log "backfill 未完成 (exit $($r.Code))，可重跑本脚本或单独执行: git backfill --no-sparse；shallow 已消除，不影响历史完整性" "WARN"
    }
}

# 历史补完（以及需要时补齐 blob）之后再检出工作区，只有 -Checkout 才做
if ($DoCheckout) {
    $null = Invoke-Checkout
}

Write-Log "===== clone_ue 结束 ====="
Show-Status
