---
name: doodle-test-js-contract-tests
description: 为 Doodle 仓库编写、对齐并实跑 test_js 下的 Playwright HTTP/WebSocket 契约测试——把某个 reg.h 路由段变成一组用例、把既有测试文件对齐到当前后端，或用 kitsu_playwright_test 连接本地/用户调试实例跑单个用例文件并排障（探针定位、环境类失败判别、断言按服务端现状对齐）；当用户要求“为这部分路由创建测试”“把某测试文件对齐某 .h”“在 test_js 里加接口测试”“跑一下 test_js 这个文件并告诉我哪些失败”时使用。
whenToUse: 触发词包括 reg.h 路由测试、test_js 契约测试、Playwright 接口测试、baseUrl 调试实例、statusLine 为空、ECONNREFUSED、列表只剩 session_id、transcode 提交卡住、写入被拒 ReplaceFileW。反向情形：纯 C++ 单测（src/test）不要用本 skill。
---

# 为 Doodle 路由写 / 对齐 / 实跑 test_js 契约测试

`test_js/` 是基于 Playwright Test 的 HTTP/WebSocket 契约测试，用 `request` fixture 直打接口、不启动浏览器。本 skill 要么把「某个 `reg.h` 路由段」变成一组可注册、可运行的用例，要么把既有测试文件整体对齐到当前后端（路由增删、排除某些 URI、结构体改形），要么按用户明确要求连实例实跑并排障。

## Steps

### A. 读框架与路由

1. **先读框架约定，再写任何用例。** 依次读
   - `test_js/README.md`（文件表、环境变量表与约定）
   - `test_js/playwright.config.js`（`testDir: './test'`；`testMatch` 明确排除 `config.js` / `helpers.js`）
   - `test_js/test/config.js`（导出 `URL`、`JWT`、`PROJECT_ID`、`PERSON_ID`、`NIL_ID`、`NON_EXISTENT_ID`、`authHeader`、`filePath`、以及 `FACE_CAPTURE_SAMPLE` / `FACE_CAPTURE_UE_PROJECT` 一类模块级常量 fixture）
   - `test_js/test/helpers.js`（导出 `readJson` 等）
   - `test_js/package.json`（`type: module`，脚本 `test` / `test:seedance2` …）

   新文件放到 `test_js/test/<域>.js`；对齐既有文件时改写原文件。用 ESM `import { test } from '@playwright/test'; import { expect } from 'chai';`，只 import 现有 fixture 与 helper，不要另起一套。

2. **读路由注册，确定被测路由清单。** 用 `esearch`（限定 `path: E:\Doodle`）定位用户给出的 `reg.h` 或处理器头文件（如 `src\doodle_lib\http_method\kitsu\ai_light.h`），读指定行段，逐条记下：HTTP 方法、URL（含 `{param}`）、是否 JWT 保护、对应的处理器类名。用户点名**排除**的 URI（如 `session/{}/inference`）整组不写，并在文件头注释里写明排除了什么。

3. **读后端实现与结构体，确定断言依据。** 对每个处理器读其 `.cpp`（`DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(类名, 方法名)` 的实现），再读它使用的 `src/doodle_core/metadata/**` 结构体头文件里的 `to_json` / `from_json`，确认：字段名、字段类型（决定种子数据能落成什么值）、必填字段与缺失时的状态码（如缺 `title` 返回 400）、枚举可选值与 `background_mode` 一类字段的**默认值**（来自成员初始化，如 `background_mode_{canvas_background_mode::dots}`）、外键/唯一索引冲突的返回。断言只写后端真的会给出的东西。

4. **按维度分组写用例。** 使用 `test.describe` 分块，至少覆盖：
   - **生命周期**：创建 → 详情 → 列表 → 更新 → 删除 → 删除后再访问 404；子资源（节点/连线/可见人员）的 CRUD 与级联删除。
   - **参数校验**：必填字段缺失 → 400。
   - **鉴权**：该段每条 JWT 路由在无 JWT 时 401；非法 Cookie、篡改 JWT 亦 401。用一个 `noAuthCases` 表格一次性生成，别逐条手写（首版漏写鉴权是常见返工点）。例外：**WebSocket 升级路由后端在升级之后才校验 token**，此时「不带 token 也得到 101」是允许行为，只断言 101，不要建「必须带 token / 必须被拒」的相反断言，并在文件头注释说明本文件只覆盖握手与升级语义。
   - **枚举与默认值**：遍历枚举全部取值；未传字段时读回默认值；metadata 原样存取与整体替换语义。
   - **用例必须可独立运行**：每条用例在自身函数体内（或 `beforeEach`）创建它要改动的数据，结束时清理，绝不读取前面用例赋值的 `canvasId` / `imageNodeId` 等变量；集合断言用 `include.members`（按 id 子集）而非 `have.members`（硬编码全集）。
   状态码与响应体用 `readJson(response)` 读取后断言；给封装函数（如 `postConnection()`）已内部读过 `readJson` 的返回值**再套一层 `readJson`** 会在运行时崩溃（`response.status is not a function`），直接用返回对象。

### B. 写文件与校验

5. **写文件前先确认目录可写，写入被拒时换手法而不是反复重试。** 目标目录（如 `E:\Doodle\test_js\test`）可能被 ACL 或沙箱拒绝。实测两种形态：
   - 整个目录不可写（权限/沙箱拒绝）：立即停下，在回复里说明「哪个路径、被什么拒绝（ACL 条目 / `[sandbox: file access denied under workspace-write mode]`）」，然后结束本轮。**不要**逐目录反复探测、换 `Set-Content` / `[IO.File]::WriteAllText` / `New-Item` 重试，也**不要**请求把命令升级到 `danger-full-access`——批准提示被拒后再次尝试属违规。
   - **覆盖已有文件时报 `ReplaceFileW EIO (Win32 1175)`**：这是该文件被占用/替换受限，不是整个目录不可写。先 `Remove-Item <文件>` 删掉再写新内容（最后一次成功即可），不要在此路径上反复 `edit` 同一文件。

6. **列用例校验注册结果（不跑测试）。** 在 `test_js` 目录用 `node.exe` 直接调 Playwright CLI 列用例，**命令里除 `--list` 外不加任何管道、重定向或筛选**：
   ```powershell
   cd E:\Doodle\test_js
   node node_modules/@playwright/test/cli.js test <文件名>.js --list
   ```
   输出必须出现 `Listing tests:` 与 `Total: <N> tests`（N > 0），无 `Error` 一律视为通过；不要用 `node -e "import('./test/x.js')"` 之类代替 `--list` 校验。改过 `config.js` 后另外用 `node --check test/config.js` 与 `Select-String` 复核关键常量值。

7. **登记文档与脚本。**
   - `test_js/README.md` 的文件表补一行（对齐既有文件则更新该行）：`| `<文件名>.js` | <该路由段覆盖的内容简述> |`。
   - 改了 `test_js/test/config.js` 里任何环境变量默认值（如把 `FACE_CAPTURE_SAMPLE` 换成更短的样本视频），**同步改 `test_js/README.md` 的环境变量表对应行**，并在用例里写死旧数值的注释（如「31 秒约 939 帧」）一并更新，避免文档与配置漂移。
   - `test_js/package.json` 的 `scripts` 增加（或保持）`"test:<域>": "playwright test <文件名>.js"`。

8. **报告结果。** 按维度列出用例数量、每个关键断言的来源（后端文件:行号），并说明改动处于未提交状态；**不要** `git commit` / `git push`（提交由用户执行）。

### C. 实跑（仅在用户明确要求测试时）

9. **先确定要连的实例，不要自作主张起服。**
   - 用户说「我起了 / 用 VSCode 调试器起的」：先读 `.vscode/launch.json`，找到那个配置（如 `local`，端口 50024），确认它的 `--local` / `--root` / `--dbPath` 参数，把 baseUrl 定为 `http://127.0.0.1:<端口>`；必要时读调试服务端配置文件（如 `E:\build\my_debug_server.json`）确认 kitsu 目标。**不要**改用 `kitsu_server_start` 另起一个实例。
   - 用户没提实例：按 `AGENTS.md` §2 用 `kitsu_server_start`（端口 50030–50330、`mode: "local"`、有数据依赖时显式传 `dbPath`），baseUrl 一律取工具返回的 `baseUrl`，不要猜端口。

10. **探活后再跑，跑前抽两条 GET 确认实例可用。**
    ```powershell
    $c = New-Object System.Net.Sockets.TcpClient
    try { $c.Connect('127.0.0.1', 50024); '50024 LISTEN' } catch { "50024 down: $($_.Exception.Message)" } finally { $c.Close() }
    ```
    未起来就按 2 秒间隔轮询等待（例如 60 次）让用户拉起，而不是替用户起服。起来后先用 `Invoke-WebRequest`（带临时 Cookie）打该域的两个只读接口，确认 200 与数据量，再跑测试。

11. **跑单个用例文件并读计数。**
    ```text
    kitsu_playwright_test(args=["test", "<文件名>.js", "--reporter=line"], baseUrl="http://127.0.0.1:50024", isolateOutput=true, timeoutMs=900000)
    ```
    报告 `passed / failed / skipped / didNotRun` 计数与**失败用例名 + 报错首行 + 断言所在文件行号**。`didNotRun` 非 0 常见于默认 concurrent 下前面的失败先中止了后续用例。实跑用 `kitsu_playwright_test`，不要在 pwsh 里手拼 `npx playwright test`。

12. **失败先分类，再动手。**
    - **环境/进程类**：`kitsu_server_status` 报 `invalid output`（如 `"value.slots.local" must be an object`）说明该工具不可用，改用端口/进程探测：`netstat -ano | Select-String "LISTEN"`、`Get-Process` 过滤 `doodle|kitsu|Unreal`，再用 `TcpClient` 打一次目标端口。`ECONNREFUSED`、握手拿到**空 `statusLine`**（`expected '' to equal 'HTTP/1.1 101 ...'`）都表示**一个字节都没收到**，即服务端已退出/崩溃，不是断言写错——尤其当同一段 `rawHandshake`/URL 在独立探针里能稳定拿到 101 时。另外 `kitsu_server_start` 明明返回 `invalid output`/`no-shm-port` 但进程其实已起：用计划的端口 `TcpClient` 探活确认，结论要绑定「当前端口 + 当前实例」。此时不要下「用例需修」的结论。
    - **跨用例状态污染**：前序重负载用例（如提交转码任务后服务端在后台解帧、进程崩溃）会让同文件后面的用例失败。修法是重排 + 判定：重负载组放最后，或者提交后探活发现服务端掉线时 `test.skip`，而不是 fail。
    - **断言与服务端不符**：用户纠正口径（如「不带 token 返回 101 是允许的」）时按用户口径与 C++ 实际改断言，并同步文件头「刻意不覆盖」注释；注意用户可能改的是**另一处/另一个版本**，先比对报错里的文件行号确认现场。

13. **排障环：用临时探针拿真实响应，再回 C++ 核对映射。** 怀疑种子数据/字段映射不对（如列表只返回 `session_id`、只打 WARN 不报错）时：
    1. 在 `test_js/test/zz_dump.js` 写一个临时探针用例（直接打印原始响应文本/状态行，不做断言），用 `kitsu_playwright_test` 跑它。**必须放 `test/` 下**：放 `tmp_dbg/` 之类目录会被当作测试文件收集并 exit 1 且无计数。
    2. 用 `esearch` 读对应 C++ 源（`to_json` / `from_json` 与查询映射），确认字段类型与映射关系（例如 `inserted_frames` 是 `uint64_t`、`recording_json` 里的 `frames` 实际是 `raw_frames` 计数），再改种子数据。
    3. 只在测试侧修（`freshSession({ withCurves: false })` 一类种子构造、`config.js` 常量），**不改服务端代码**；改完重跑确认通过。
    4. 删掉 `zz_dump.js`（`Remove-Item`），确认 `git status` 里没有残留探针。

14. **服务端缺陷按现状断言，不改服务端。** HEAD/Range 这类当前实现与预期不符的行为，断言写成「当前实际返回」，并在用例注释里标明缺陷来源文件:行号；是否修服务端由用户决定。`AGENTS.md` §1「不修旁支」同样适用于排障中发现的服务端缺陷。

15. **同步阻塞的提交类用例按「已发出」处理。** 转码 `POST .../transcode` 等响应会等后台 `run()` 走到第一个 `co_await` 才回来（同步解帧 + 拉 UE 插件可能超过 Playwright per-test timeout）：用 `test.skip(!fs.existsSync(FACE_CAPTURE_UE_PROJECT), ...)` 守卫，并在**独立 request context** 里 fire-and-forget 地发出请求，只断言「已发出」，不要等完整响应。样本视频过长就按 B 段把它截短并同步 `config.js` / `README.md` / 用例注释。

16. **收尾。** 用户自己起的调试实例**不要停**；自己用 `kitsu_server_start` 起的按 `AGENTS.md` §2 用 `kitsu_server_stop` 停掉。最终结论按三类分开写：**用例需修** / **服务端已记录缺陷（附文件:行号）** / **环境或进程问题**，并说明改动未提交。

## Pitfalls

- **`--list` 在 pwsh 下不能接管道或重定向。** 把 `node node_modules/@playwright/test/cli.js test x.js --list` 接上 `| Select-String`、`| Select-Object -First N`、`2>&1` 或 `2>$null`，都会报 `ResourceUnavailable: 程序'node.exe'运行失败： 拒绝访问`（`2>$null` 另有 `StandardErrorEncoding is only supported when standard error is redirected`），而 `node -e` / `node --version` / `node .../cli.js --version` 都正常——指向的是管道/重定向把它启动失败，不是用例写错。换 `& "C:\Program Files\nodejs\node.exe"`、`Get-Command` 解析路径等写法都救不回来；**唯一可用做法是去掉管道与重定向，直接跑裸命令**，需要看部分输出就自己从完整输出里找。
- **`npx` 在 pwsh 下不可用。** `npx playwright test ...` 会报 `ResourceUnavailable: C:\Program Files\nodejs\npx.ps1:15 … 程序'node.exe'运行失败`，同时输出 `Total: 0 tests`——看起来像用例写错了，其实是 npx 启动失败。改用步骤 6 的 `node.exe` 直调 `node_modules\@playwright\test\cli.js`（实跑用步骤 11 的 `kitsu_playwright_test`）。总则见 [`AGENTS.md`](AGENTS.md)（搜索用 `esearch`、构建用 dsh-cmake 工具，不手工拼命令行）。
- **`--list` 只做加载检查、不能证明用例正确。** `Listing tests:` 后紧跟 `ReferenceError: X is not defined` 且 `Total: 0 tests`，说明文件加载阶段就崩了（典型是把 `NON_EXISTENT_ID` 以别名 `as PAGE_NOT_FOUND_ID` 导入、却在别处继续写原名）。别名导入后必须改全所有引用，或干脆保留原名导入；`--list` 出现 `Error` 一律不得交付。
- **探针放错目录等于没跑。** 临时探针必须放 `test_js/test/`（如 `test/zz_dump.js`）；放 `tmp_dbg/` 会被 `kitsu_playwright_test` 当作测试文件收集，表现为 exit 1、没有 passed/failed 计数，容易被误读成「用例失败」。它还必须用普通 `write` 新建、跑完 `Remove-Item` 删掉；若同名文件已存在导致覆盖失败，先删后写。
- **空 `statusLine` / `ECONNREFUSED` 不是断言问题。** 先探端口与进程，再判断用例；在确认服务端仍存活之前不要改断言、不要把失败归给用例。
- **种子数据必须与 C++ 字段类型/映射一致。** 类型不匹配（如 `uint64_t` 列塞了非整数值、`frames` 语义当成 `inserted_frames`）时后端只打 WARN、列表只回 `session_id`，用例失败但看不出原因——先按步骤 13 探针出真实响应，再读 C++ 改种子。
- **首版容易漏鉴权维度。** 写完立刻对照步骤 4 的维度自检一遍，缺的维度用 edit 补齐，而不是等 `--list` 后发现。
- **上下文布置在模块顶层会被 `--list` 抓到。** 放在函数体外、所有 `test()` 之外的 `const xxxCases = [ ... ]` 只要引用了未定义或后定义的常量，整个文件都收集不到用例；顶层表只需纯字面量 + 已 import 的常量。
- **默认不测试。** 仓库 `AGENTS.md` §1 规定「默认不测试」：没有用户明确要求时，验证止于步骤 6 的 `--list`（+ 编译）；只有用户明确要求实跑才走 C 段。**不要**在 `--list` 之外自行跑用例，也**不要**跑发布构建。
- **不要在 `src/test/**` 下加测试**，也不要改 `src/test/**` 既有内容；这些契约测试只放 `test_js/test/`。
- **搜索不要用 `pwsh` 递归。** 文件名/内容搜索走 `esearch` 并限定 `path`，否则 shell 会卡死；`Get-NetTCPConnection` 拼复杂条件时可能无输出并 exit 1，改用 `netstat -ano` + `Select-String` 兜底。
- **新文件必须被 `testMatch` 匹配**：`playwright.config.js` 排除了 `config.js` / `helpers.js`，把 fixture 或 helper 写进新文件名（如 `canvas-config.js`）会导致其被当成测试文件。
- **断言不要凭直觉**：默认值、状态码、冲突返回都要回到结构体头文件与 handler 实现里确认；空 UUID（`NIL_ID`）常被后端当作「未设置」而跳过校验，别断言 404。
- **不改服务端，不修旁支**：排障中发现的服务端缺陷（如 `face_capture_transcode.cpp` 里的空指针崩溃）只报告并写进用例注释/结论，由用户决定是否修。

## Verification

- 步骤 6 的 `--list` 输出中出现 `Listing tests:` 且 `Total: <N> tests`（N > 0），无 `Error` / `ReferenceError`。
- 每条 `test()` 都能在自身文件内独立成立：不依赖前序用例赋值的变量，集合断言用 `include.members`；WebSocket 升级路由只断言 101，不存在「必须带 token」的相反用例，文件头已说明只覆盖握手与升级语义。
- 写入被拒时已按步骤 5 区分「目录不可写」与「单文件 `ReplaceFileW EIO`」，前者停下说明原因、后者先删后写，没有反复换写法或请求升级。
- 实跑时 baseUrl 显式取自调试实例配置或 `kitsu_server_start` 返回值；报告了 passed/failed/skipped 计数与失败用例名；用户自己起的实例未被停掉。
- 失败分类结论能指到证据：端口探活结果/进程表、`ECONNREFUSED` 或空 `statusLine`、或临时探针打印的真实响应 + C++ 文件:行号。
- 临时探针（`test/zz_dump.js`）已删除，`git status` 无残留。
- 改了 `test_js/test/config.js` 的默认值时，`test_js/README.md` 环境变量表与用例注释已同步；`test_js/README.md` 文件表与 `test_js/package.json` 脚本均已包含该文件。
- 每条断言能指到具体的后端文件与行号。
- `git status` 显示改动未提交（仅报告，不提交）。
