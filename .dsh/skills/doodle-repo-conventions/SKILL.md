---
name: doodle-repo-conventions
description: Doodle 仓库（E:\Doodle）所有改动类技能的公共基座——仓库硬约束速查（不写注释 / 不 commit / 默认不测试 / 只以编译验收）、esearch 搜索与 0 命中兜底、dsh-cmake 与 dsh-ue 构建入口、停服再编译、edit 前必读且 old_string 失配的处理、"先给方案等确认"协议、命名空间与 kitsu.cpp 注册表一致性、报告收尾格式；当任何技能或用户任务要在 Doodle 里改代码、构建、起服务或写方案时先加载本技能。
whenToUse: 任何在 E:\Doodle 里动代码 / 跑构建 / 起 kitsu 服务 / 写方案的任务开始时加载。本技能只给跨任务通用的纪律与工具用法，具体流程看对应领域技能（route-add / route-refactor / add-image-backend-client / test-js-contract-tests 等）。不适用于纯答疑、纯只读代码讲解。
version: 1
---

# Doodle 仓库通用纪律（所有改动类技能的基座）

权威原文是仓库根目录的 [AGENTS.md](../../AGENTS.md)，本技能只是把各领域技能里反复抄写的公共部分收敛到一处，**冲突时以 AGENTS.md 原文为准**。领域技能正文不再重复这些内容，只写本领域特有的步骤。

## 1. 不可协商项（每次动手前过一遍）

| 约束 | 含义 |
| --- | --- |
| **不 commit** | 改动完成后只报告"改了什么 / 验证结果 / 未提交"。不要 `git commit`、`git push`，也不要主动提议代提交。 |
| **默认不测试** | 没有用户明确要求时，验证只到编译通过；不跑测试、不构建测试目标。用户明确要测试时才按 AGENTS.md §2 起 `doodle_kitsu_supplement_test`。 |
| **不跑 release** | `Ninja_release` / `Release_*` / `package_release` 一律不用。 |
| **不写注释** | 除任务明确要求，代码里不出现任何注释。 |
| **不修旁支** | 只做请求范围内的改动；顺手发现的缺陷先报告，由用户决定改不改。 |
| **不绕过权限** | 遇到权限不足 / 拒绝访问 / 沙箱拒绝 / 无法写入：**就地停止**，把完整错误与上下文报告给用户。不换 shell、不改用别的命令行、不自行提权、不改路径重试。 |
| **临时文件只进 `build/`** | 脚本、导出 json/csv、dump、抓的日志一律放工作区根的 `build/`（按用途分子目录），不写系统临时目录、盘符根、上级目录或桌面。`build/` 不在版本控制里。 |
| **依赖只经 `vcpkg.json`** | 自定义 port 放 `vcpkg_ports/`，triplet 放 `vcpkg_triplets/`；不在 `CMakeLists.txt` 硬编码外部依赖路径。 |
| **不动的目录** | `external/`、`vcpkg/` 是第三方内容，各有自己的 AGENTS.md；`dsh_plug/dsh-ue` 插件文件不改。 |

## 2. 搜索：esearch 是唯一主入口

- **文件名与内容搜索一律走 `esearch`，且必须带 `path`**。不要用 `pwsh` 拼 `Get-ChildItem -Recurse` / `Select-String` 遍历仓库——全量递归会让 shell 卡死。
- `ops_glob` / `ops_grep` 只在 `esearch` 无结果或 Everything 不可用时兜底。
- **0 命中不等于不存在**，先换表达式再下结论：
  - C++ 签名里的 `(` 等字符常让正则失配（实测 `run_next_task\(` → `total: 0`，而 `grep` 找到 6 处）→ 直接换 `ops_grep`。
  - `esearch` 限定到**单个文件**时可以合法地返回 0（实测 `pattern=seedance2_pictures path=...\seedance2\pictures.cpp` → 0）→ 把 `path` 放宽到目录，再 `ops_grep` 具体文件。
  - 一次只搜一个 token，**不要用 `;` 串多个 pattern**（`face_capture*.h;face_capture*.cpp` 返回 0）。正则交替 `a|b` 也不可靠。
  - 宏名 0 命中时读源码（`core/http/http_function.h` 等），不要断定符号不存在。
- `ops_grep` 的 `afterContext` 上限 32 行，超了报 `INVALID_ARGUMENT`；需要长上下文就换更精确的 pattern 多查几次。
- 判断结果是否完整要看 `matchedTotal` / `pageComplete` / `scanComplete`，不要只看是否为空。

## 3. 构建：只经插件工具

| 工具 | 用途 |
| --- | --- |
| `cmake_presets` | 只读查询可用 preset（不确定先用它） |
| `cmake_configure` | `cmake --preset <name>`，`Ninja_debug`（独立软件 / 测试）或 `Ninja_RelWithDebInfo`（Maya） |
| `cmake_build` | `cmake --build --preset <name>`，常用 `debug_doodle` / `debug_maya` |
| `cmake_clean` | 按 configure preset 清理 |
| `ue_targets` / `ue_build` / `ue_editor` | UE 侧唯一入口（dsh-ue 插件） |

- **不要自己拼 cmake 命令行**、不要手工激活 VS 环境、**不要用 `--fresh`**（会让增量状态归零）。
- 保持 `parallel` 默认值——调高会让 `cl` 抢写 obj 报 `Permission denied: cannot open compiler generated file`。
- 以工具返回的 `ok` 为准，失败先看 `diagnostics` 里的文件与行号，**不要凭猜一次补一堆 include**。
- 在 `pwsh` 里直接 `cmake --build` 会被沙箱拒绝（`ninja: error: WriteFile(.ninja_lock): Permission denied`）；`buildDir` 只接受 repoRoot 内相对路径，构建树在仓库外，所以**传 preset，不传路径**。
- 构建耗时参考：改实体头会触发数十个目标重编（实测约 76 个 / 253s），完整 `debug_doodle` 约 357s。首次失败属常态，把 `timeoutMs` 给足（如 `3600000`）。

## 4. 起服务与停服

- 测试服务唯一入口是 `kitsu_server_start`，**不传任何路径**（工具按会话工作区与 git 分支解析 exe）。默认 `exeName` 就是 `doodle_kitsu_supplement_test.exe`；返回的 `exeKind` 应为 `test`。
- `port` 必填（50030–50330）；`baseUrl` 一律取返回值的 `baseUrl`，**不要猜端口**。
- **编译前必须先停服**：服务进程持有 `bin\doodle_lib.dll`，不停服直接编译会在链接期报 `LNK1168: cannot open bin\doodle_lib.dll for writing`。顺序固定：`kitsu_server_stop` → `cmake_build` → 需要时再 `kitsu_server_start`。
- 测完（含失败）都要 `kitsu_server_stop`，别把端口和进程留给下一次。`kitsu_server_status` 可随时查实例与端口占用。
- 查日志按当前实例 PID 取 `log\doodle_lib.<pid>.1.txt`，不要直接读"最新日志文件"（可能是上一实例的旧日志）。

## 5. 编辑文件

- **每次 `edit` 前先读目标区间**（`ops_inspect_local_file` 带 `offset` + `limit`，或 `read`）。未读就改会报 `file has not been read`。
- `old_string` 只从刚读到的原文里构造。报 `old_string was not found` 或 `file changed since it was read` 时**重读再改**，不要拿旧字符串盲重试。
- `old_string` 匹配多处时，连带上一行或下一个函数首行扩大上下文；只有确实要全替换时才用 `replace_all: true`。
- **批量改前先读用户给的行号范围整段**，逐条确认归属；一次 `edit` 只改一处，不要用一个 edit 同时改多条相邻代码。
- 用脚本批量改写**源码**常被沙箱拦截且静默失败（输出看似 `OK`、实际没改），源码改动走 `read` + `edit`。
- 写文件报 `ReplaceFileW EIO (Win32 1175)` / 权限类错误时**不要绕道**（不改用 Python/脚本间接改写），按 §1「不绕过权限」处理。

## 6. 命名空间与注册表一致性

（原 HTTP 层命名空间扁平化任务完成后沉淀的核心知识）

- `src/doodle_lib/http_method` 与 `src/doodle_lib/http_client` 下的二级命名空间已并入 `doodle::http`。新增代码不要再起 `doodle::http::<子名>`。
- **注意同名双层命名空间**：`doodle::ai_light` / `doodle::seedance2` 是模型数据层，`doodle::http::ai_light` / `doodle::http::seedance2` 曾是路由层。只对带 `http::` 限定的那一层做扁平化，**不要误伤模型层**。拿不准就 `read` 该文件确认层级。
- 改命名空间时开闭两处都要改，闭括号注释 `}  // namespace doodle::http::<子名>` 也要跟着改，否则残留 grep 会命中。
- **注册表是第二落点**：`src/doodle_lib/http_method/kitsu.cpp` 里的 `.reg_c<ai_light::...>` / `.reg_c<seedance2::...>` 若仍用旧限定名，会出现"只有 kitsu.cpp 失败、其余编译单元通过"的现象——回头扫注册表，不要怀疑改错了别处。
- 兜底 grep：`namespace doodle::http::(ai_light|preview|seedance2)|http::(ai_light|preview|seedance2)::` 必须无结果。

## 7. 先方案后代码

用户说「先给我方案 / 先给方案 / 别改代码 / 不要动文件」时：

1. 本轮**只读**：不 `edit`、不 `write`、不构建。方案开头和结尾都明说要"本轮不改代码"。
2. 方案必须落到可执行粒度：位置（`文件:行`）、要写的宏块或函数签名、实现草稿（复用了哪些既有 helper）、失败策略（哪些 `DOODLE_CHICK`）、将改动哪些文件。
3. 等用户说「确认 / 开始改 / 按方案执行」再动手。方案既然确认了，就按方案执行，不要顺手扩大范围。

## 8. 收尾报告

固定三段，不要写成长篇：

1. **改了什么** —— 按文件分组，带 `文件#L行号` 链接；涉及注册/声明/实现三处的要分别列出。
2. **验证结果** —— 构建的 `ok` / exit 0 与是否有 diagnostics；有没有跑测试（默认没有）。
3. **未提交状态** —— 明确写"改动未提交，交由用户提交"。

不要 `git commit` / `git push`，也不要提议代提交。

## 9. 技能选择速查

| 任务 | 技能 |
| --- | --- |
| 加 / 补一条 HTTP 路由（含注册） | `doodle-http-route-add` |
| 路由结构重构（拆子类、合并头文件、去单例、去异步壳） | `doodle-http-route-refactor` |
| 新增图片/视频中转站后端客户端 | `doodle-add-image-backend-client` |
| HTTP 请求/响应抽象层、sender、协程生命周期 | `doodle-http-request-sender-abstraction` |
| 实体加字段 / 函数签名变更（不动升级脚本） | `doodle-add-entity-field-no-migration` |
| 生产库字段覆盖审计 | `doodle-production-db-request-shape-audit` |
| `src/test` 下 C++ 客户端 mock 测试 | `doodle-mock-http-client-for-test` |
| `test_js` 下 Playwright 契约测试 | `doodle-test-js-contract-tests` |
| `docs/api` OpenAPI 文档同步 | `doodle-openapi-doc-sync` |
| Maya DNA 面部 rig 接线 | `maya-dna-facial-rig-wiring` |
| Maya 插件命令加 flag 的方案 | `doodle-maya-plugin-command-flag-plan` |
| XGen 导出曲线炸开排障 | `xgen-guide-export-explosion-diagnosis` |
