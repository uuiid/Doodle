---
name: dsh-plugin-tool-description-and-guidance
description: 改 DSH 插件（node modules 里 link 进 profile 的本地插件，如 dsh-tool-everything）的工具描述串、系统提示词指引段（esearchGuidanceText / guidance order）与 apply() 里的范围兜底链，并补 test/pure.mjs 单测、用临时脚本在 vm 沙箱里验证真实 ini/描述文案、最后同步 README 与 cordis.patch.yml 并清理临时脚本。当用户说“改插件工具描述”“让搜索范围从 Everything ini 读”“guidance 排在 glob/grep 之前”“补插件单测”时使用。
version: 1
---

# 改 DSH 插件的工具描述、指引段与范围兜底链

适用：`E:\Doodle\dsh_plug\dsh-tool-everything` 这类本地插件（`lib/index.js` 用 `defineTool` + `apply(ctx, config)` 注册工具）。
通用工具设计原则见 `dsh-doc` 的 `skills/dsh-doc/references/tool-design.md`（只有原则，没有本流水线），本技能负责落地步骤。

## Steps

1. **摸目录**：`ops_glob`，`pattern=["**/*"]`，`path=E:/Doodle/dsh_plug/dsh-tool-everything`，`limit=100`。记住 `cwd: resolvedFrom` 提示的当前工作目录（如 `E:\Doodle`）。
2. **读文件用 `ops_inspect_local_file`**（分段，`offset` + `limit`；`read` 在部分会话里不存在，以当前工具表为准）。依次读：`lib/index.js`（`limit=400`，文件常有 500+ 行，按需再读尾段）、`cordis.patch.yml`、`README.md`、`test/pure.mjs`、`test/e2e.ps1`。
3. **确认插件是 link 而非副本**。**不要写死 profile 路径**（每台机器的 profile 目录与名字都可能不同）：

   1. 先用 `plugin_manager` 的 `list_plugins` 找到该插件的 `entryId`，确认它 `enabled`、且 `readOnlyReason` 为空（只读条目改不了）；
   2. 再用运行时上下文给出的 DSH 安装位置或 `dsh-doc` 技能确认 profile 根目录，然后用变量引用，不要写绝对路径：
      ```bash
      PROFILE=<当前 profile 目录>
      ls "$PROFILE" ; echo --- ; grep -n -A8 "tool-everything" "$PROFILE"/cordis.patch.yml | head -30
      ls -la "$PROFILE"/node_modules/ | grep -i everything
      ```
   3. 期望 `node_modules/dsh-tool-everything -> E:\\Doodle\\dsh_plug\\dsh-tool-everything`（symlink ⇒ 改源码即时生效，无需重装）。若不是 link，先停下来向用户确认。
4. **读通用设计参考**（可选）：用 `dsh-doc` 技能附带的工具设计参考（`skills/dsh-doc/references/tool-design.md`），路径以当前 DSH checkout 为准，不要写死绝对路径。
5. **定位真实范围配置**：
   ```bash
   cd /c/Users/TD/AppData/Roaming/Everything && grep -n "content_indexing_include_only_folders" Everything.ini
   ```
   真实引擎键：`content_indexing_enabled=1`、`content_indexing_include_only_folders=E:\Doodle;E:\UnrealEngine`（分号分隔）。
6. **改 `lib/index.js`**，改动点固定为四处（`edit`，`old_string` 尽量短且唯一）：
   - 工具描述字符串（`description`）：说明优先用于文件搜索，且**只说一次**优先目录规则；
   - `esearchGuidanceText`（系统提示词指引段）：文案里显式说明“优先用 esearch”，并解释 `order` 排在 `tool:glob` / `tool:grep` 之前的原因；未注册的工具名不要提及；
   - 范围来源辅助函数：`describeScopeSource(resolvedOptions)` 返回来源描述；`loadScopesFromIni(options)` 失败只返回 `{ scopes: [], reason }`、**绝不抛错**；
   - `apply()` 里取范围：兜底链固定为 **ini → 配置 scopes → 会话 workspace → 内置默认值**（默认值 `E:\UnrealEngine`、`E:\Doodle`），并把 `apply` 改为 `async`，内部 `const { readFileSync } = await import("node:fs")` 后用 `createRequire`/`import { createRequire } from "node:module"` 定位 ini。
   盘根护栏只约束模型显式传入的 `path`，不要用它拦 ini/配置里的范围。
7. **语法自检**：
   ```bash
   cd /e/Doodle/dsh_plug/dsh-tool-everything && node --check lib/index.js && echo SYNTAX_OK
   ```
8. **补 `test/pure.mjs`**：新增 ini 解析、兜底顺序、描述/指引文案断言；由于 `apply` 变 async，`await apply(...)`（或 `await apply` 后再校验 `tools` 数组与 `sections`）。注意 vm 沙箱里没有动态 `import`：需把源码中的 `await import("node:fs")` 替换成指向沙箱 stub 的表达式，并在沙箱里注入 `nodeFs: fs` 与 `process`。
9. **跑单测**：`cd /e/Doodle/dsh_plug/dsh-tool-everything && node test/pure.mjs`，要求全部通过。
10. **临时脚本验证真实 ini 与文案**：在 `E:/Doodle/build/` 写 `dsh-tool-everything-check.mjs`（用 `readFileSync` 读 `lib/index.js`，`source.slice(0, source.indexOf("//#region 插件入口"))` 取纯函数区，放进 `vm` 执行），断言：真实 `Everything.ini` 解析出 `["E:\\Doodle","E:\\UnrealEngine"]`、`expandEnv` 展开正确、描述与指引段文本不含重复的优先目录声明。再写一个 `-fallback.mjs` 在 ini 缺失时验证回退到 `E:\UnrealEngine` / `E:\Doodle` 且能实搜。
    ```bash
    cd /e/Doodle && node build/dsh-tool-everything-check.mjs
    ```
    详见 [references/verification.md](references/verification.md)。
11. **同步文档**：`README.md` 更新“范围从哪来”表格（未给 path + ini 有范围 → 用 ini；ini 读不到 + 配置 scopes → 第一个可用 scope；都无 → 会话 workspace；全无 → 内置默认值），`cordis.patch.yml` 注释补 `everythingIniPath` / `scopes` / `guidanceOrder` 等 config 项。
12. **清理 + 复核**：
    ```bash
    cd /e/Doodle && rm -f build/dsh-tool-everything-check.mjs build/dsh-tool-everything-fallback.mjs build/patch_readme*.py && git status --short && git diff --stat
    ```
    确认只动了 `README.md`、`cordis.patch.yml`、`lib/index.js`、`test/pure.mjs`。

## Pitfalls

- **`read` 工具不存在**：连续 4 次失败（step 4-7）才换 `ops_inspect_local_file`。第一次就读不出来立刻换。
- **多字节 + Windows 路径的 edit 极易失配**：`old_string` 里的 `E:\` 在 JS 字符串里是转义，导致 “old_string was not found”。先 `cat -A <file> | tail -8` 看原始字节和 `^M$`（CRLF）；仍失配就写 Python 脚本用 `io.open(..., newline="")` 整体替换（见 references/verification.md 的模板）。
- **新插入的测试字面量被双重转义**：文件本来只用单个 `\`、CRLF 换行；插入后 `\r\n` 变成了字面反斜杠。`cat -A` 核对后**只改自己新增的块**，不要动既有内容。
- **vm 沙箱没有动态 import**：`await import("node:fs")` 在 vm 里会失败，必须替换成指向 stub 的表达式并注入 `nodeFs`；`apply` 改 async 后所有调用点都要 `await`。
- **`edit` 报 `ReplaceFileW EIO (Win32 1175)`**：先 `node --check lib/index.js` 确认文件完整（未被截断），再重试同一次 edit；通常第二次就成功。
- **文案重复**：优先目录规则只在指引段说一次，工具描述不再重复（eval 会检查）。
- **ini 读取失败必须静默回退**，不得抛错中断 `apply`。

## Verification

- `node --check lib/index.js` 输出 `SYNTAX_OK`。
- `node test/pure.mjs` 全部通过（含新增 ini/兜底/文案断言）。
- 临时脚本输出：`ini 范围 = ["E:\\Doodle","E:\\UnrealEngine"]`，`expandEnv` 指向真实 ini，fallback 脚本在 ini 缺失时回退到两个默认盘。
- `git diff --stat` 只含 `README.md`、`cordis.patch.yml`、`lib/index.js`、`test/pure.mjs`；`build/` 下无残留 `dsh-tool-everything-*.mjs` / `patch_readme*.py`。
- `grep -n "DEFAULT_MISS_SCOPE\|configuredScopes\|tried" lib/index.js` 无遗留未使用变量。
