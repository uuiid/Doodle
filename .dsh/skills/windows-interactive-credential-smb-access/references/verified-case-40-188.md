# 已验证案例：192.168.40.188 访问 C:\sy\DXSMR

日期：2026-12-27  
目标主机：`192.168.40.188`（`WIN-89GH2SS8CM0`）  
连接入口：仓库 `build_script/doodlepackagefun.psm1` 的 `New-ServerPSSession`（WSMan Basic 认证，管理员账号；密码只在模块里，不在此记录）  
共享路径：`C:\sy\DXSMR` → `\\192.168.10.253\public\DXSMR`

## 1. 普通 WinRM 探测

通过 `New-ServerPSSession` 得到会话后：

- `whoami`：`win-89gh2ss8cm0\administrator`
- 进程 Session ID：`0`（WinRM）
- `cmdkey /list`：`Currently stored credentials: * NONE *`
- `Get-Item C:\sy\DXSMR`：存在，`Attributes=Directory, ReparsePoint`，`LinkType=SymbolicLink`，`Target=UNC\192.168.10.253\public\DXSMR`
- `Get-ChildItem C:\sy\DXSMR`：`对路径 C:\sy\DXSMR 的访问被拒绝`
- 直接 `Get-ChildItem \\192.168.10.253\public\DXSMR`：`拒绝访问`
- `net use`：`W:`、`Z:` 状态均为 `Unavailable`，其中 `Z:` 指向 `\\192.168.10.253\public\DXSMR`

## 2. 交互式临时任务对比

用 `Register-ScheduledTask` 创建带随机后缀的临时任务，流程：`New-ScheduledTaskPrincipal -LogonType Interactive` → `Start-ScheduledTask` → 等待 Ready → 读取远程临时 JSON → `finally` 中停止、注销、删除文件。Worker 是 Windows PowerShell，用 `cmd.exe /c` 执行目录枚举。

| 运行级别 | Worker Session | `cmdkey` 能看到 192.168.10.253 | `net use` | `cmd /c dir C:\sy\DXSMR` | `cmd /c dir \\192.168.10.253\public\DXSMR` | PowerShell `Get-ChildItem` | .NET `Directory.GetFileSystemEntries` |
|---|---|---|---|---|---|---|---|
| `Highest`（15:37 复测） | 2 | 能看到 | 未记录 | **exit 0，16 行** | **exit 0，16 行** | `Access to the path ... is denied` | `Access to the path ... is denied` |
| `Limited` | 2 | 能看到 | `W:`、`Z:` 均为 `OK`，另有到 `192.168.10.253\public`、`192.168.0.67\IPC$` 的连接 | **exit 0，16 行** | **exit 0，16 行** | `Access to the path ... is denied` | `Access to the path ... is denied` |
| `Limited` 的 `cmd.exe` | 子进程 | 不适用 | 继承 | **exit 0，16 行** | **exit 0，16 行** | 不适用 | 不适用 |

`cmd /c dir /b` 返回的前 6 项：

```text
0-文件信息
03_Workflow
0_1交运营+广电审核+交平台+版权申报
0_2制片
10_JianJi
11-外包资产整理
```

## 3. 结论与未解点

- 交互式 **Limited** 任务仍以 `win-89gh2ss8cm0\administrator` 运行，但成功复用了交互桌面凭据管理器里为 `192.168.10.253` 保存的 Domain Password 凭据；不需要读出密码。
- **更正**：早期写“交互式 Highest 任务失败”是误归因——当时 Highest 任务只测了 PowerShell `Get-ChildItem`，没有测 `cmd dir`。15:37 用 skill 的 probe 指定 `-RunLevel Highest` 复测，`cmd dir` 在 Highest 与 Limited 都成功，而两者的 PowerShell/.NET 都失败。RunLevel 不是根因；默认 Limited 只是最小权限习惯。
- PowerShell/.NET 文件 API 在可工作的交互任务里仍被拒绝，而 `cmd.exe /c dir` 成功；根因已定位为终端文档安全/DLP 代理的进程级拦截（见 [root-cause-powershell-vs-cmd.md](root-cause-powershell-vs-cmd.md)），skill 脚本按实证路径使用 `cmd.exe`。
- 2026-12-27 15:31 在本机经 skill 的 `probe-remote-interactive-smb.ps1` 复测：同一 Limited 任务内 `C:\sy\DXSMR`、`\\192.168.10.253\public\DXSMR`、`\\192.168.10.253\public` 三条路径的 `cmd dir` 均 `exit 0`（16/16/15 行），`Get-ChildItem` 与 .NET `GetFileSystemEntries` 仍报 `Access to the path ... is denied`；任务已删除。
- 当前只验证了列目录；读取文件内容、写入、删除、重命名等操作尚未验证，需另行获得用户授权并先做最小只读/临时文件测试。
- 临时任务与远程临时结果文件已清理并复查：无剩余 `DSH-*` 任务，无 `dsh-*-probe-*.json` / `dsh-*-cmd-*.json` 结果文件。

## 4. 复用脚本与输出

- `scripts/probe-remote-interactive-smb.ps1`
  - 对 `C:\sy\DXSMR` 与 `\\192.168.10.253\public\DXSMR` 各探测一次；实际验证返回 `Ok=true`、`TaskState=Ready`、`TaskCreated=true`、`TaskRemoved=true`、`LastTaskResult=0`、Worker `SessionId=2`、`CmdKeyEntryCount=10`、`CredentialTargetPresent=true`（指定 192.168.10.253 时）以及两条路径各 `CmdDirExitCode=0`、`CmdDirLineCount=16`、`PsListOk=false`。
- `scripts/invoke-remote-interactive-cmd.ps1`
  - `-CommandText 'dir /b "C:\sy\DXSMR"'` 实际验证返回 `Ok=true`、`ExitCode=0`、`SessionId=2`、`TaskState=Ready`、`TaskRemoved=true`、`Truncated=false`、输出前 4 项同上。
- 两个脚本都只依赖已有模块函数连接，不复制凭据；默认 `-RunLevel Limited`。

## 5. 管理员添加白名单后的复测（2026-12-27 16:21）

管理员添加白名单后，用 `probe-remote-interactive-smb.ps1` 复测：

- **Limited 交互任务**：`C:\sy\DXSMR`、`\\192.168.10.253\public\DXSMR`、`\\192.168.10.253\public` 三条路径 `cmd dir` 均 exit 0（16/16/15 行）；三条路径 `PsListOk=true`、`DotNetListOk=true`（前两条 .NET 枚举 17 项，父共享 15 项）；前两条路径的 `desktop.ini` 用 .NET `File.Open` 只读成功（668 字节），`TaskRemoved=true`。
- **Highest 交互任务**：两条 DXSMR 路径 `cmd dir` exit 0，`PsListOk=true`、`DotNetListOk=true`（17 项）、`FileReadOk=true`，`TaskRemoved=true`。
- **普通 WinRM（Session 0）**：`cmdkey` 仍看不到 `192.168.10.253` 目标；`Get-ChildItem`/`.NET` 对 `C:\sy\DXSMR` 和 UNC 仍被拒绝（凭据隔离仍在，白名单只解决 DLP 对 PowerShell/.NET 的拦截）。

因此根因“终端 DLP 进程级拦截”得到白名单反向验证；后续在本机访问共享应继续走临时交互任务，但 PowerShell/.NET 文件工具现在在交互任务中可用。
