---
name: windows-interactive-credential-smb-access
description: 当 DSH 通过 WinRM/PowerShell Remoting 连接远程 Windows 主机时，若 Session 0 的访问被拒、映射盘不可用，但已登录桌面会话的用户知道 `dir \\...` 可以访问，则用授权范围内的临时交互式计划任务（默认 Limited）复用该用户已保存的 Windows 凭据访问 SMB/UNC/符号链接路径；含只读探测脚本、通用 cmd 执行脚本、清理与踩坑。
whenToUse: 触发词包括“DSH 通过远程访问主机里的网络路径/共享”“远程 C:\sy\DXSMR 是指向 \\192.168.10.253\public\DXSMR 的符号链接”“New-ServerPSSession / get-pssession / WinRM 访问 UNC 被拒绝”“远程 cmdkey /list 返回 NONE 但 RDP 桌面里 dir 正常”“管理员不知道保存的密码，想复用已保存凭据”“映射盘 Z: 在远程会话里是 Unavailable”“cmd 能访问共享但 PowerShell Get-ChildItem/.NET Directory 被拒”“排查终端安全/DLP 模块导致 PowerShell 访问 SMB 失败”。也用于在 192.168.40.188 上用 build_script\doodlepackagefun.psm1 的 New-ServerPSSession 复查共享访问。
version: 1.0.0
user-invocable: true
---

# 远程 Windows 交互会话凭据访问 SMB 路径

## 核心结论

1. **不要尝试从截图或凭据管理器 GUI 读出密码。** Windows 凭据管理器只显示掩码；凭据属于保存它的 Windows 用户和交互登录上下文，不能跨用户或跨机器读取。不要用脚本导出密码、DPAPI 密文或写入日志。
2. `New-ServerPSSession`（WinRM）里 `cmdkey /list` 返回 `* NONE *` **不代表**交互桌面里没有保存凭据。实测 WinRM 命令运行在 Session 0，而 40.188 的管理员 RDP 交互会话是 Session 2；桌面里 `dir \\192.168.10.253\public\DXSMR` 可以正常列出，但同一账号的 WinRM 命令得到 `Access denied`。
3. 在用户明确授权后，可在远程主机注册一个**临时的交互式计划任务**（`-LogonType Interactive`），以已登录的同一用户运行工作进程；默认用 `-RunLevel Limited` 作为最小权限实践。**RunLevel 不是本问题的决定因素**：白名单前 Limited 和 Highest 的 `cmd dir` 都能通过系统已保存凭据访问 `C:\sy\DXSMR`、`Z:\` 和 UNC，两者里的 PowerShell/.NET 文件 API 都被拒绝；2026-12-27 16:21 管理员添加白名单后，Limited 和 Highest 的 `cmd`、`Get-ChildItem`、.NET `Directory.GetFileSystemEntries`、`File.Open/Read` 全部成功（见验证基线）。
4. **白名单前 `cmd.exe` 可以、PowerShell/.NET 不行；白名单后两者都正常**：白名单前同一交互任务里，Windows PowerShell 5.1 的 `Get-ChildItem`、PowerShell 7 的 `Get-ChildItem`/`[IO.Directory]`、独立 .NET Framework C# 程序、以及 `[IO.File]::Open` 都报 Access denied（Win32 error 5），`cmd.exe /d /c dir /b` 成功。根因定位到 `192.168.40.188` 上的第三方终端文档安全/DLP 代理（Quan'an Software / TEC Solutions 的 OCular Agent / TEC Safe Document 注入模块）做进程级拦截；管理员为相关路径/进程加白名单后，交互任务中的 PowerShell/.NET 立即恢复，反向验证了定位。证据见 [references/root-cause-powershell-vs-cmd.md](references/root-cause-powershell-vs-cmd.md)。在没有确认已加白名单的其他主机或账号上，用 skill 的探测脚本重测，`cmd.exe` 仍作为可靠回退。
5. 该通道只证明并用于当前授权共享的读取/列目录；不要未经确认做写入、删除、重命名。临时任务和远程 %TEMP% 下的结果文件必须在 `finally` 中清理，并复查无残留。

已验证的完整案例、预期现象与证据见 [references/verified-case-40-188.md](references/verified-case-40-188.md)。

## 前置条件与安全边界

- 只用于用户已获授权的 Windows 主机、账号和共享。需要用户确认“可以在主机上创建临时任务做探测”后再执行；没确认时只读检查或给方案。
- 使用仓库现有连接入口 [doodlepackagefun.psm1](../../../build_script/doodlepackagefun.psm1) 的 `New-ServerPSSession`（约 330-338 行，含连接凭据）。**不要在 skill、脚本、输出或对话里复述模块里的密码**，也不要复制该密码到新文件。
- 本地 PowerShell 脚本放在工作区 `build/` 或本 skill 的 `scripts/`；不要写到工作区外。远程结果临时文件只在 `$env:TEMP\dsh-interact-*.json`，用完删除。
- 当前 DSH 的本地文件工具不会因为验证成功就自动访问远程共享；它们仍在本地运行。要复用访问，请走本 skill 的脚本或基于相同模式构建的授权助手。

## 标准流程

### 1. 先做普通 WinRM 只读诊断

用已有模块函数建立会话，记录但不打印任何密码：

```powershell
Import-Module E:\Doodle\build_script\doodlepackagefun.psm1 -Force
$session = New-ServerPSSession
Invoke-Command -Session $session -ScriptBlock {
    whoami
    [int](Get-Process -Id $PID).SessionId
    cmdkey.exe /list
    net use
    Get-Item -LiteralPath 'C:\sy\DXSMR' -Force | Format-List FullName,Attributes,LinkType,Target
    Get-ChildItem -LiteralPath 'C:\sy\DXSMR' -Force
    Get-ChildItem -LiteralPath '\\192.168.10.253\public\DXSMR' -Force
}
```

同时看交互会话：`qwinsta` / `quser`；在目标主机上，`Get-LocalUser` 只能看本地用户，截图中的网络凭据用户名不等于 Windows 本地账号。典型失败画像：WinRM `SessionId=0`、`cmdkey` 为 `* NONE *`、`net use` 里 `Z:` 为 `Unavailable`、目录枚举 Access denied。

### 2. 用 skill 自带脚本做交互式探测（临时任务，只读）

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File E:\Doodle\.dsh\skills\windows-interactive-credential-smb-access\scripts\probe-remote-interactive-smb.ps1 -Paths 'C:\sy\DXSMR,\\192.168.10.253\public\DXSMR' -CredentialTarget '192.168.10.253'
```

`-Paths` 用逗号分隔（`pwsh -File` 下避免拆成多个参数）；`-CredentialTarget` 可选，只输出该目标是否存在，不输出凭据清单。脚本行为：

- 通过 `$ModuleFunction`（默认 `New-ServerPSSession`）连接，自动按交互/有限权限创建 `DSH-Interact-Probe-*` 任务并等待 `Ready`。
- Worker（Session 2）检查 `whoami`、`SessionId`、`cmdkey` 目标计数、`net use`，对每个路径同时记录：`Get-Item` 属性/链接目标、`Test-Path`、PowerShell 枚举结果（`PsListOk`/`PsListError`）、.NET `Directory.GetFileSystemEntries` 结果（`DotNetListOk`/`DotNetError`，成功时有 `DotNetCount`）、.NET 只读打开 `desktop.ini` 的结果（`ProbeFileExists`/`FileReadOk`/`FileLength`/`FileReadError`）、`cmd.exe /d /c dir /b <path>` 的行数和前 10 行（`CmdDirExitCode`、`CmdDirLineCount`、`CmdDirFirst`）。
- 最终打印 JSON；`Ok=true` 仅表示每个传入路径的 `CmdDirExitCode` 都是 0 且任务已删除。`TaskCreated`、`TaskRemoved`、`LastTaskResult` 可用于检查清理。

可复用的底层脚本在本 skill 下，复制到其他工作区时只需保证 4 层上能找到 `build_script\doodlepackagefun.psm1` 或显式传 `-ModulePath`。

### 3. 用通用执行脚本在交互会话中运行 cmd 命令

只在第 2 步探测通过且用户授权实际操作后使用：

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File E:\Doodle\.dsh\skills\windows-interactive-credential-smb-access\scripts\invoke-remote-interactive-cmd.ps1 -CommandText 'dir /b "C:\sy\DXSMR"'
```

脚本参数：`-CommandText`（交给 `cmd.exe /d /s /c` 的整条命令）、`-RunLevel Limited|Highest`（默认 Limited）、`-TimeoutSeconds`、`-MaxOutputChars`（默认 180000，避免 WinRM 输出过大）、`-ModulePath`/`-ModuleFunction`/`-RemoteUser`。返回 JSON 字段：`Ok`（任务机制成功）、`ExitCode`（远端命令退出码，需单独检查）、`Output`、`Truncated`、`SessionId`、`TaskCreated`、`TaskRemoved`。它输出纯文本，不适合二进制或大文件；大文件优先用授权后的 `robocopy` 等措施。

### 4. 清理与验证

脚本自身在 `finally` 中停止/注销任务并删除远程输出文件。仍需复查：

```powershell
Invoke-Command -Session $session -ScriptBlock {
    Get-ScheduledTask | Where-Object TaskName -like 'DSH-Interact-*' | Select-Object TaskName,State
    Get-ChildItem -LiteralPath "$env:TEMP" -Filter 'dsh-interact-*' -Force -ErrorAction SilentlyContinue
}
```

两项都应为空；最后 `Remove-PSSession $session`。本地探测产物只留在 `build/`；不要把远程 cmdkey 清单或结果 JSON 提交到 git。

## 坑点清单

- **WinRM Session 0 vs RDP Session 2**：`New-PSSession` 的 `cmdkey /list` 为 `NONE` 时不要下结论“账户没保存凭据”；必须到实际交互会话或临时交互任务验证。
- **RunLevel 不是根因**：白名单前实测 Limited、Highest 的 `cmd dir` 都成功，两者的 PowerShell/.NET 都失败；白名单后两级别的 cmd 与 PowerShell/.NET 都成功。默认 Limited 仅出于最小权限，不要误判 Highest 不能用 `cmd`。早期“Highest 失败”的记录来自当时 Highest 只测了 PowerShell 文件 API，属于误归因。
- **PowerShell/.NET 被拒时先查终端 DLP**：白名单前在 `192.168.40.188` 上 `FindFirstFileW` 在 PowerShell 进程内直接返回 Win32 error 5、`File.Open`/`Get-ChildItem` 拒绝，但 `Test-Path`/`Get-Item`/`File.Exists`/`GetAttributes` 成功；同一任务 `cmd /c dir` 成功。管理员加白名单后 16:21 复测，PowerShell/.NET 的枚举与 `desktop.ini` 读取恢复。若其他主机仍复现，先让管理员查 OCular Agent 等文档安全/DLP 的策略日志或加白名单；未确认前用 `cmd.exe`/native 回退，不要擅自关闭安全软件。
- **驱动映射只在对应登录会话有效**：WinRM 里 `Z:` 为 `Unavailable`；交互任务内 `net use` 才显示 `Z:`、`W:` 为 `OK`。优先用完整 UNC `\\192.168.10.253\public\DXSMR`，但本案例中 `C:\sy\DXSMR` 符号链接在交互任务里也可用。
- **符号链接不是 junction**：`C:\sy\DXSMR` 的 `Attributes=Directory, ReparsePoint`、`LinkType=SymbolicLink`、`Target=UNC\192.168.10.253\public\DXSMR`；不要只凭“连接”一词假设类型。
- **cmd 退出码与截断**：不要把 `cmd` 输出接到 `Select-Object -First N` 后再读 `$LASTEXITCODE`（上游提前停止会得到 -1）；先完整捕获数组再截取。脚本探测已这样处理。
- **Windows PowerShell 会话中的数组参数**：`pwsh -File` 调用多用逗号分隔的单个 `-Paths` 字符串；通过 `& script.ps1 -Paths 'a','b'` 也可。
- **不要泄漏凭据**：`cmdkey /list` 只显示目标/用户名/类型，不显示密码；也不要读取 `%APPDATA%\Microsoft\Credentials` 的 blob。skill 的探测只输出目标存在性和计数。
- **远程计划任务是系统变更**：仅临时创建、任务名带随机后缀、出现异常也要在 `finally` 清理；不要在未授权的主机运行。

## 验证基线（2026-12-27，192.168.40.188）

- **白名单前（15:31 / 15:37）**：WinRM Session 0 的 `cmdkey` 为 `* NONE *`，直接 `Get-ChildItem`/`.NET` Access denied；临时交互 Limited 任务 `SessionId=2`、`High Mandatory Level`、`cmdkey` 有 `192.168.10.253`、`net use` 的 `W:`/`Z:` 为 OK，三条路径 `cmd dir` 均 exit 0（16/16/15 行），三条路径均 `PsListOk=false`、`DotNetListOk=false`。Highest 任务 `cmd dir` 也成功而 PowerShell/.NET 同样失败。
- **管理员加白名单后（16:21）**：Limited 与 Highest 交互任务中，`C:\sy\DXSMR`、`\\192.168.10.253\public\DXSMR`、`\\192.168.10.253\public` 的 `cmd dir` 均 exit 0（16/16/15 行）；三条路径 `PsListOk=true`、`DotNetListOk=true`（前两条 `.NET` 枚举 17 项，父共享 15 项）；对前两条路径的 `desktop.ini` 用 .NET `File.Open` 只读成功，文件长度 668 字节（`FileReadOk=true`）；任务清理 `TaskRemoved=true`。这反向确认之前拒绝访问就是 DLP 白名单所致。
- **白名单后 WinRM 直连仍不可用（16:21）**：普通 `New-ServerPSSession` Session 0 里 `cmdkey` 仍看不到 `192.168.10.253` 目标，`Get-ChildItem`/`.NET` 仍因凭据不可用而拒绝访问；所以仍需通过交互式计划任务复用桌面会话已保存的凭据。白名单解决 PowerShell/.NET 被 DLP 拦截的问题，不解决 WinRM Session 0 与交互会话的凭据隔离。
- 任务清理后 `TaskRemoved=true`；远程查询无 `DSH-Interact-*` 任务与临时结果文件。`probe-remote-interactive-smb.ps1` 已加入 .NET 枚举（`DotNetListOk`/`DotNetCount`）与只读文件探测（`ProbeFileExists`/`FileReadOk`/`FileLength`）字段；`invoke-remote-interactive-cmd.ps1` 也已验证（`ExitCode=0` 输出目录列表）。
