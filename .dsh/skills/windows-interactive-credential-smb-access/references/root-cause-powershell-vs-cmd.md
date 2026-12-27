# 根因定位：为什么 cmd 能访问共享而 PowerShell/.NET 被拒绝

日期：2026-12-27（16:21 管理员加白名单后复测，结果见文末“白名单验证”）  
主机：`192.168.40.188`（Windows Server 2019，`10.0.17763.0`，64 位）  
账号：`WIN-89GH2SS8CM0\Administrator`

## 结论（高置信）

这是 `192.168.40.188` 上安装的**第三方终端文档安全/DLP 代理**对特定进程做的进程级文件访问拦截，不是共享权限不足、不是保存凭据失效、不是 WinRM 会话问题、不是 RunLevel 问题，也不是 Windows PowerShell 5.1 独有的语法/功能问题。

拦截由已签名的厂商模块在 PowerShell/.NET 进程内实现：同一个管理员身份和登录会话、同一 Session 2、同一 UNC 路径，PowerShell 进程内直接调用 `kernel32!FindFirstFileW` 也得到 `Win32 error 5 (ERROR_ACCESS_DENIED)`；而 `cmd.exe` 的 `dir` 正常。具体是哪个 DLL 的哪条钩子/策略未进一步隔离，但进程模块集合与失败面高度吻合，足以给出工程结论和规避方式。

**已通过白名单反向验证**：管理员添加白名单后，2026-12-27 16:21 复测，交互任务中的 `Get-ChildItem`、`.NET Directory.GetFileSystemEntries` 和 `.NET File.Open` 读取全部恢复成功（详见文末）。

## 1. 排除令牌、提权与线程模拟

同一临时交互任务（`-LogonType Interactive`、`-RunLevel Limited`，但内置 Administrator 下 Mandatory Label 仍是 `High Mandatory Level`）：

| 检查项 | PowerShell Worker 结果 |
|---|---|
| 用户 / Session | `win-89gh2ss8cm0\administrator`，`SessionId=2`，`whoami /logonid` 为 `S-1-5-5-0-926305` |
| 进程架构 / OS | `Is64BitProcess=true`，`AMD64`，`PSVersion=5.1.17763.8146`，CLR `4.0.30319.42000` |
| `cmd.exe` 子进程身份 | 同一 logonid `S-1-5-5-0-926305`、同样 `High Mandatory Level`、同样当前目录 `C:\Windows\system32` |
| `WindowsIdentity.GetCurrent()` | `WIN-89GH2SS8CM0\Administrator`，`ImpersonationLevel=None`，`IsSystem=false` |
| 线程模拟 | `OpenThreadToken` 返回 `1008 (ERROR_NO_TOKEN)`；`RevertToSelf()` 后 `FindFirstFileW` 仍返回 5，`Get-ChildItem` 仍拒绝 |
| SMB 连接 | `Get-SmbConnection` 显示 `ServerName=192.168.10.253`、`ShareName=public`、`UserName=WIN-89GH2SS8CM0\Administrator`（这是本机发起连接的用户，不代表远端认证身份）、`Dialect=3.1.1` |

父子进程显示相同用户、logonid 和完整性级别，因此不是 cmd 以另一用户或更低完整性级别运行、也不是线程模拟残留。

## 2. 进程内 Win32 API 与高层 API 对照

在同一个 Worker 进程里对 `C:\sy\DXSMR`、`\\192.168.10.253\public\DXSMR`、`\\192.168.10.253\public`、`Z:\` 测试（结果一致）：

| 操作（PowerShell 进程内） | 结果 |
|---|---|
| `cmd.exe /d /c dir /b <path>`（子进程） | **成功**，exit 0，分别 16/16/15/16 行 |
| `Test-Path` / `Get-Item` / `[IO.File]::Exists` / `GetAttributes` | 成功（元数据可读） |
| `Get-ChildItem -Force` | `Access to the path ... is denied.` |
| `[IO.Directory]::GetFileSystemEntries($p)` | `UnauthorizedAccessException`，HResult `0x80070005` |
| `[IO.DirectoryInfo]::new($p).GetFileSystemInfos()` | `Access denied` |
| `[IO.File]::Open("<path>\desktop.ini", Open, Read, ReadWrite)` | `Access denied` |
| P/Invoke `kernel32!FindFirstFileW("<path>\*")` | 返回 `INVALID_HANDLE_VALUE`，`GetLastWin32Error()=5` |
| P/Invoke `FindFirstFileExW`：Standard/Basic、带或不带 `FIND_FIRST_EX_LARGE_FETCH`、`*` 或 `*.*` | 全部返回 5 |

关键点：`FindFirstFileW` 是 PowerShell 进程内直接 P/Invoke，不经过 PowerShell provider 或 .NET `Directory`；它同样失败，说明拒绝发生在该进程的 Win32 文件 API 层。`cmd.exe` 子进程用同一路径和同一令牌成功，说明不是路径形式、通配符 `*` 与 `*.*` 或服务端共享 ACL 的差异。

## 3. 换运行时/换启动方式仍失败

在同一个 Worker 里继续测试：

- 从 Worker 再启动一个 `powershell.exe -NoProfile -NonInteractive` 子进程：`Directory.GetFileSystemEntries('Z:\')` 和 `Get-ChildItem Z:\` 同样 `Access denied`。
- 从 Worker 启动 **PowerShell 7.5.4**（`C:\Program Files\PowerShell\7\pwsh.exe`）：`Directory.GetFileSystemEntries('Z:\')`、`[IO.File]::ReadAllBytes('Z:\desktop.ini')` 同样 `Access denied`。
- 用远程服务器上的 `csc.exe` 编译独立 .NET Framework 4.x 控制台程序；无论直接启动还是由 `cmd.exe` 启动，对 `Z:\`、`\\192.168.10.253\public\DXSMR` 和文件读取都抛 `UnauthorizedAccessException`；而 `cmd.exe` 本身仍能 `dir`。

因此失败跟随 PowerShell/.NET 托管运行时进程，不是 Windows PowerShell 5.1 单独的问题，也不是 PowerShell cmdlet 实现问题。

## 4. 注入模块对照

检查进程模块元数据（只读）发现多份由以下两家公司签名的非 Microsoft DLL 被注入：

- `Quan'an Software Ltd`（签名主体 `Guangzhou Quan'an Software Co., Ltd.`），产品名 `Ocular Agent` / `TEC Safe Document` / `OCular DtFrame64` 等；
- `TEC Solutions Limited`（签名主体 `Guangzhou TEC Solutions Co., Ltd.`），产品名 `Ocular Agent` / `OCular Agent`。

| 模块 | 厂商 | 版本/描述 | PowerShell 5.1 | pwsh 7 | cmd.exe | explorer |
|---|---|---|---|---|---|---|
| `tsafedoc64.dll` | Quan'an | 4.83.922.0 / TEC Safe Document | 有 | 有 | 有 | 有 |
| `winhafnt64.dll` | TEC | 4.83.915.0 / winhafnt (X64) | 有 | 有 | 有 | 有 |
| `DtFrame64.dll` | Quan'an | 1.13.1108.0 | 有 | 有 | 有 | 有 |
| `TMailHook64.dll` | TEC | 4.83.906.0 / TEC Safe Mail Hook | 有 | 有 | 有 | 有 |
| `DtsFrame64.dll` | Quan'an | 1.14.409.0 / winsockh | 有 | 有 | 有 | 有 |
| `TIjtDrvd64.dll` | Quan'an | 1.13.1025.0 | 有 | 有 | 有 | 有 |
| `winhadnt64.dll` | TEC | 4.83.915.0 / winhadnt (X64) | **有** | **有** | 无 | 有 |
| `winncap364.dll` | Quan'an | 4.83.902.0 / OCular winncap3 DLL | **有** | **有** | 无 | 有 |

- 失败的 Windows PowerShell 5.1 与独立启动的 pwsh 7 都加载了这 8 个厂商模块；独立 .NET 程序也失败但未逐一检查其模块表；成功的 `cmd.exe` 只加载其中前 6 个，没有 `winhadnt64.dll`、`winncap364.dll`。
- `explorer.exe` 加载了更多 Quan'an/TEC 模块（含加密/文档/菜单相关 DLL）以及火绒的 `dtrampo.dll` 等；说明这套终端安全软件通过全局注入覆盖多数进程，而不是 PowerShell 单独异常。
- 注册表 `AppInit_DLLs` 为空且 `LoadAppInit_DLLs=0`（含 WOW6432Node），因此不是经典 AppInit 注入；具体注入通道（服务/驱动/钩子管理器）未继续追。

**局限**：没有逐个卸载/禁用模块验证（也不应在生产主机上擅自关闭安全软件），也没有厂商策略日志；所以能确定的是“第三方文档安全代理的进程级拦截”，不能把责任精确归到 `winhadnt64.dll` 或 `winncap364.dll` 中的某一个。若需要官方定责，可让信息部门查看 OCular Agent 的策略/拦截日志，或申请为特定脚本/路径加白名单。

## 5. 对操作结论的修正

1. **RunLevel 不是决定因素**：15:37 用 `probe-remote-interactive-smb.ps1 -RunLevel Highest` 复测，`cmd dir` 对 `C:\sy\DXSMR` 和 UNC 都 exit 0（各 16 行）；`PsListOk=false`、`DotNetListOk=false`。此前“Highest 失败、必须 Limited”的结论错误，因为最初 Highest 只跑了 PowerShell/.NET 探测，没有跑 `cmd dir`。默认 Limited 只是最小权限习惯；实际两级别在本机都得到 High Mandatory Level。
2. **白名单与回退**：管理员已加白名单，交互任务里 PowerShell/.NET 的枚举和读取已恢复；在未加白名单的主机/策略下仍应使用 `cmd.exe` 或 native 通道，并让信息部门评估加白名单，而不是尝试绕过或卸载 DLP。
3. **换主机要重测**：该拦截与主机安装的终端安全软件有关；没有同类注入的机器上 PowerShell/.NET 可能正常。用 skill 的探测脚本确认实际行为，不要把这个主机结论无条件推广到所有 Windows 主机。

## 6. 本次诊断的临时产物与清理

所有诊断都通过临时交互任务运行，任务名含随机后缀，输出/worker 脚本放在远程 `%TEMP%\dsh-interact-*`，在 `finally` 中删除。诊断期间未读取或导出密码，最终的 skill 探测脚本只输出 `cmdkey` 的目标计数和目标是否存在。复查后远程无残留 `DSH-Interact-*` 任务和 `dsh-interact-*`/`dsh-diag-*` 文件；本地临时诊断脚本在 `build/ssh_probe`，诊断完删除。

## 7. 白名单验证（16:20 管理员添加，16:21 复测）

管理员添加白名单后，用更新后的 `probe-remote-interactive-smb.ps1` 复测：

| 运行级别 | 路径 | `cmd dir` | `Get-ChildItem` (`PsListOk`) | .NET `GetFileSystemEntries` | .NET `File.Open` 只读 | 任务清理 |
|---|---|---|---|---|---|---|
| Limited | `C:\sy\DXSMR` | exit 0，16 行 | **true** | **true**（17 项） | **成功**（`desktop.ini`，668 字节） | `TaskRemoved=true` |
| Limited | `\\192.168.10.253\public\DXSMR` | exit 0，16 行 | **true** | **true**（17 项） | **成功**（`desktop.ini`，668 字节） | 同上 |
| Limited | `\\192.168.10.253\public` | exit 0，15 行 | **true** | **true**（15 项） | 该目录无 `desktop.ini`，跳过 | 同上 |
| Highest | `C:\sy\DXSMR`、`\\192.168.10.253\public\DXSMR` | exit 0 | **true** | **true**（17 项） | **成功** | `TaskRemoved=true` |

同一时刻普通 WinRM（`New-ServerPSSession`）仍运行在 Session 0，`cmdkey` 看不到 `192.168.10.253` 目标，直接访问仍拒绝。这说明：

- 白名单解决了 DLP 对 PowerShell/.NET 进程的拦截，**反向证明了此前根因判断**；
- 白名单不解决 WinRM Session 0 与交互会话之间的凭据隔离，复用共享访问仍需通过交互式计划任务（或等价的已登录交互会话进程）。
