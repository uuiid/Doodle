# dsh-vscode-sel

DeepSeek Harness 插件：把 VS Code 里选中的代码位置，送进**浏览器中运行的 DSH 页面**输入框的光标处。

它与 `dsh-drop-caret` 完全独立——不复用代码、不共享路由、不改动对方。

## 它解决什么

VS Code 扩展和浏览器里的 DSH 是两个进程，扩展无法直接向浏览器页面发消息。本插件在 DSH 的本地 web 服务上开一个**内存信箱**：

```
VS Code 扩展 ──POST /api/dsh-vscode-sel/push──▶ DSH host 信箱（内存，TTL 60 秒）
                                                        │
                                        GET /api/dsh-vscode-sel/pending
                                                        ▼
                                              浏览器 DSH 页面（窗口聚焦时拉取）
```

浏览器侧在**窗口重新获得焦点**时拉取一次，把内容以纯文本插入输入框的**当前光标处**。

## 插入内容

```
@src/doodle_lib/http_method/kitsu/ai_light.cpp:779-795
```

- 路径由 VS Code 扩展推送，**为绝对路径**
- 浏览器端插入前会把落在**当前对话工作区**内的绝对路径改写为工作区相对路径（如 `src/doodle_lib/...`）：先读当前 Session 的 `cwd`，缺省时回退到包含该 Session 的 Workspace `path`；改写只做前缀裁剪，不做大小写规范化（仅比较时忽略大小写），分隔符沿用工作区路径的风格
- 路径不在当前工作区内、或拿不到工作区根时，原样保留绝对路径
- 单行选区：`@路径:行号`
- 多行选区：`@路径:起始行-结束行`
- 多条同时到达时用空格连接，整体末尾补一个空格

## HTTP 接口

前缀 `/api/dsh-vscode-sel`，均为普通 HTTP。路由以 `auth: 'anonymous'` 注册，不经 DSH 的浏览器会话鉴权。

| 方法 | 路径 | 说明 |
| --- | --- | --- |
| POST | `/push` | body `{ filePath, startLine?, endLine? }`，入队，返回 `{ ok: true, seq }` |
| GET | `/pending` | **取出并清空**未消费条目，返回 `{ items: [...] }` |

约束：单条 body ≤ 64 KB，队列上限 32 条，条目存活 60 秒。

> **`auth: 'anonymous'` 是必需的，不是可选项。** 从 0.3.0-rc.1 起 `webServer.register()` 的路由**必须显式声明 `auth`**，缺省按 `"required"` 处理：请求会进入 `webserver/authorize`，无浏览器会话 cookie 时由 `dsh-client-connection` 返回 403 或由 webserver 直接回 **401 `unauthorized`**（`text/plain`、无 `content-type`），**根本到不了本插件的 handler**。
>
> 症状是 VS Code 扩展报 `HTTP 401: unauthorized`——注意这时候插件其实是装好的：路由已注册（否则是 404），只是被默认鉴权挡在更前面。扩展那句「请确认…dsh-vscode-sel 插件已安装」在这种场景下会误导。
>
> 旧版 DSH 忽略未知的路由字段，因此这一行对 0.2.x 无影响。
>
> 代价要清楚：`anonymous` 意味着**同机任何进程都能读写这个信箱**。这就是本插件在 0.2.x 时的原始设计（本地一次性选区中转，内容 60 秒过期），但既然 0.3.0 显式要求表态，这里记下来。

## 安装

> ⚠️ **不要**把这个目录交给 VS Code 的 `Developer: Install Extension from Location...`。
> 本目录是 **DSH 插件**（`dsh-vscode-sel`），不是 VS Code 扩展，安装进 VS Code 会被报
> `属性"engines"是必要属性，其类型必须是 object`。配套的 VS Code 扩展在 `E:\Doodle\vscode-extension-sel`。

```powershell
cd C:\Users\TD\.dsh\profiles\web
pnpm remove dsh-vscode-sel
pnpm add "E:\Doodle\dsh-vscode-sel"
```

装完确认是软链而不是副本：

```powershell
(Get-Item 'C:\Users\TD\.dsh\profiles\web\node_modules\dsh-vscode-sel').LinkType
# 期望输出 SymbolicLink
```

若是软链，之后修改 `E:\Doodle\dsh-vscode-sel` 下的文件只需刷新 DSH 页面即可生效。

> `pnpm-workspace.yaml` 里 `nodeLinker: hoisted`。**同版本的 `pnpm install` 会被静默跳过**，必须让本地版本号与 registry 不同（本包 `0.1.0`），或用 `pnpm add <绝对路径>`。

重启 `dsh web` 后生效。

## 验证

1. 浏览器打开 DSH 页面
2. 在 VS Code 里选中代码，执行 VS Code 扩展的命令（见 `vscode-extension-sel`）
3. 焦点切到浏览器后，输入框光标处应出现 `@路径:行号`

只验证服务端是否收到推送（不依赖 VS Code 扩展）：

```powershell
Invoke-RestMethod -Method Post -Uri 'http://127.0.0.1:3080/api/dsh-vscode-sel/push' `
  -ContentType 'application/json' `
  -Body '{"filePath":"src/doodle_lib/http_method/kitsu/ai_light.cpp","startLine":779,"endLine":795}'
```

然后切到浏览器窗口，输入框应出现 `@src/doodle_lib/http_method/kitsu/ai_light.cpp:779-795 `。

## 设计取舍

**为什么不用 DSH 的 `slash/input-insert-reference` 引用通道？**

那条通道要求 `span` 是编辑器 **detect 投影**的坐标，而外部只能读到 `InputState.draft`（**clipboard 投影**，每个引用 chip 展开为完整路径文本）。两套投影在存在 chip 时长度不等，外部无法换算；`selectSpan` 越界后返回 `null`，整条链路静默失败且不抛错。

因此本插件改用浏览器原生编辑原语（`document.execCommand('insertText')`，失败时回退 `Range.insertNode` + `InputEvent`），只插入纯文本，位置取真实光标。

**为什么聚焦驱动而不是常驻轮询？**

页面不可见时不做任何请求；`focus` 与 `visibilitychange` 各触发一次拉取。同时保留 5 秒兜底轮询，覆盖焦点事件被面板内交互吞掉的场景。

## 配置页显示「启动失败」

这一节描述的行为属于 **DSH 0.2.1-rc.2**。在 0.3.0-rc.1 上判定规则已经变了，先按下面第二段核对版本，再决定要不要看第一段。

**0.3.0-rc.1 及以后**：DSH 对插件版本要求的判定是「`engines.dsh` 存在时它单独说了算；不存在时才逐个检查 `peerDependencies` 里的每个 `@deepseek-ai/dsh` 或 `@deepseek-ai/dsh-*` 范围」。本插件现在声明 `"engines.dsh": ">=0.3.0-rc.4 <0.5.0-0"`，覆盖当前运行的 `0.3.0-rc.4` 与目标版本 `dsh-v0.4.0-rc.1`，并继续声明 `"@deepseek-ai/cordis": "*"`。若插件页仍显示失败，用启动日志里 `dsh: disabling profile plugin <row>: <reason>` / `dsh: skipping profile bundle "<name>": <reason>` 两行定位真实原因，不要套用下面对 0.2.x 的解释。

**0.2.1-rc.2**：DSH 的插件弹窗对所有不含 `engines.dsh` 的插件都报「启动失败」：

- `dsh-app-boot` 的 `unmetRequirements()` 只检查 `engines.dsh`；若没有该字段，就逐个检查 `peerDependencies` 中所有 `@deepseek-ai/dsh*` 条目
- 本插件声明了 `"@deepseek-ai/cordis": "*"`，它不是 `@deepseek-ai/dsh*`，因此不计入
- 于是 `requirements` 为空 → 兼容性判定返回 `undefined`（没问题）

弹窗需要的 `compatibility` 结果并没有生成，界面就按「未能证明兼容」显示为失败。这是 0.2.1-rc.2 的普遍行为，当时所有已在用的插件（`dsh-cmake`、`dsh-tool-everything`、`dsh-sampling-params` 等）都一样，与本插件无关，也不影响加载。

**确认插件确实在跑**（浏览器 DevTools Console）：

```js
Object.keys(globalThis.__dshVscodeSel__)   // ["pull", "disable", "enable"]
```

页面里迟于启动的额外脚本可以用 `__dshVscodeSel__.disable()` 关掉本插件的 5 秒兜底轮询，改由脚本自己决定何时 `pull()`；`enable()` 恢复。

## 已知限制

- `/pending` 是**消费式**语义。同时打开多个 DSH 标签页时，先拉取的那个页面拿到内容。
- 聚焦导致插入时，光标位置取决于拉取那一刻编辑器的实际光标；切窗口后光标通常仍在原处。
- 输入框为空且从未聚焦过时，插入位置回退到编辑器末尾。
