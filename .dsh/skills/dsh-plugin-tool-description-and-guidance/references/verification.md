# 验证脚本与排障模板

## 1. vm 沙箱跑插件纯函数 / apply

`lib/index.js` 顶部是纯函数区，插件入口有 `//#region 插件入口` 标记；`apply` 变成 `async` 且内部 `await import("node:fs")`，vm 里没有 import 回调，所以要先改写源码：

```js
import * as fs from "node:fs";
import vm from "node:vm";

const source = fs.readFileSync("E:/Doodle/dsh_plug/dsh-tool-everything/lib/index.js", "utf8");
// 只取纯函数区
const block = source.slice(0, source.indexOf("//#region 插件入口"));
// apply 里的动态 import 在 vm 里不可用，替换成沙箱 stub
const sourceForAssembly = source
  .replace(/^import .*$/gm, "")
  .replace(/^export /gm, "")
  .replaceAll('await import("node:fs")', "nodeFs");

const tools = [];
const sections = [];
const sandbox = {
  z: {
    object: () => ({ default: () => ({}) }),
    string: () => ({ default: () => "" }),
    number: () => ({ default: () => 0 }),
    array: () => ({ default: () => [] }),
  },
  defineTool: (tool) => tool,
  console,
  process,          // 必须注入：ini 候选路径依赖 env / platform
  nodeFs: fs,       // 对应被替换掉的 await import("node:fs")
  ctx: { tool: (name, def) => tools.push({ name, ...def }), section: (s) => sections.push(s) },
};
vm.createContext(sandbox);
const mod = new vm.Script(`${sourceForAssembly}\nmodule.exports = { apply, esearchGuidanceText, /* 纯函数 */ };`)
  .runInContext(sandbox);
// apply 已是 async，记得 await
await mod.default.apply(ctxStub, config);
```

`test/pure.mjs` 里的 `assemblyContext` 原本没有 `nodeFs` / `process`，需补：

```js
  defineTool: (tool) => tool,
  console,
  nodeFs: fs,
};
```

## 2. 真实 Everything.ini 验证脚本（`E:/Doodle/build/dsh-tool-everything-check.mjs`）

断言点：

- `content_indexing_include_only_folders` 解析结果 === `["E:\\Doodle", "E:\\UnrealEngine"]`；
- `expandEnv("C:\\Users\\TD\\AppData\\Roaming\\Everything")` 一类 `%USERPROFILE%` 展开正确，未知变量保持原样；
- 工具描述与 `esearchGuidanceText` 文本：指引段含“优先用 esearch”，两处**不**重复声明同一优先目录规则。

运行：

```bash
cd /e/Doodle && node build/dsh-tool-everything-check.mjs
```

典型输出：

```
ini 键值       = E:\Doodle;E:\UnrealEngine
ini 范围       = ["E:\\Doodle","E:\\UnrealEngine"]
expandEnv      = C:\Users\TD\AppData\Roaming\Everything\Everything.ini
```

## 3. 回退链验证脚本（`E:/Doodle/build/dsh-tool-everything-fallback.mjs`）

把 ini 路径指向不存在的文件，断言：

- `apply` 不抛错；
- 范围回退到 `E:\UnrealEngine` / `E:\Doodle`（配置 scopes 存在时先用它，再是会话 workspace）；
- 描述里说明“pass `path`, or the tool falls back to its fallback scopes / the session workspace and refuses to run unscoped”。

```bash
cd /e/Doodle && node build/dsh-tool-everything-fallback.mjs 2>&1 | tail -20
```

## 4. edit 失配时的排障顺序

1. `cat -A <file> | tail -8` —— 看真实字节，确认 `^M$`（CRLF）与反斜杠个数。
2. 缩小 `old_string` 到 1-2 行唯一片段，重新 `edit`。
3. 仍失败 → 写 Python 脚本整体替换（避免 JS 字符串转义歧义）：

```python
import io
path = r"E:\Doodle\dsh_plug\dsh-tool-everything\README.md"
with io.open(path, "r", encoding="utf-8", newline="") as f:
    text = f.read()
old_start = "| 情形 | 行为 |\r\n"
old_end = "## 安装\r\n"
i = text.index(old_start)
j = text.index(old_end)
text = text[:i] + NEW_BLOCK + text[j:]   # NEW_BLOCK 里反斜杠按 Python 规则只写一层
with io.open(path, "w", encoding="utf-8", newline="") as f:
    f.write(text)
```

4. 若 `cordis.patch.yml` 的注释块整体要换，直接 `write` 整文件比反复 `edit` 稳。

## 5. ReplaceFileW EIO (Win32 1175)

```bash
cd /e/Doodle/dsh_plug/dsh-tool-everything && ls -la lib/ && node --check lib/index.js && echo SYNTAX_OK
```

文件大小正常、语法通过 ⇒ 内容没被截断，直接重试同一次 `edit`。

## 6. 收尾检查

```bash
cd /e/Doodle && rm -f build/dsh-tool-everything-check.mjs build/dsh-tool-everything-live.mjs \
  build/dsh-tool-everything-fallback.mjs build/patch_readme.py build/patch_readme2.py build/patch_readme3.py
git status --short && git diff --stat
grep -n "DEFAULT_MISS_SCOPE\|configuredScopes\|tried" dsh_plug/dsh-tool-everything/lib/index.js
```
