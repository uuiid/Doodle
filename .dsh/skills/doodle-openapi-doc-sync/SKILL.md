---
name: doodle-openapi-doc-sync
description: 在 Doodle 仓库同步 docs/api 下的接口文档——OpenAPI 分片（后端路由新增/删除/迁移 URL、结构体或响应字段如 kmt_key、canvas_ids、person_links、backend、get 与 post 返回同一结构体、列表响应整体改形裸 array 改为 {data,count,sum}、查询过滤参数 backend/task_type/time_beg/time_end/episode、枚举取值如 TaskBackend 加 kmt_image、按既有 .cpp/.h 行号与 git diff 核对、把 UE 插件或后端实现代码的运行时行为写成既有分片 description），以及 docs/api 下的 Maya 插件非 OpenAPI Markdown 文档（maya_dna_calib_node.md、maya_commands.md、maya_face_map_node.md 的节点属性表、通道/关节名表、命令参数与失败语义、附录）的同步与新建章节，含临时 md + python 幂等追加、verify 脚本逐条对源码、残留与表格竖线复查；当用户说“检查这几个 .cpp 的 git 改动并同步文档”“根据 git diff 同步 docs/api”“把 ai_studio 的字段更改同步到 docs/api/openapi.yaml”“路由改了同步文档”“新增 backend 查询参数同步文档”“列表响应改成 data/count/sum 同步文档”“新增后端枚举值同步文档”“get 与 post 让两个 URL 返回结构一致”“把这段实现逻辑提取为文档写进这个 URL 的 OpenAPI 描述里”“文档也改一下（Maya 节点/命令）”“系数改成 23316 了同步 maya_dna_calib_node.md”“补一个 Maya 节点前端文档并附关节名表附录”“补一个 Maya 命令章节并自校验”“openapi 引用校验”时使用。
version: 10
---

# Doodle docs/api 文档同步（OpenAPI 分片 + Maya 插件 MD 文档）

`docs/api/` 是接口文档的唯一来源，分两类文件：

- **OpenAPI 分片**：`openapi.yaml`（`paths` 里每条只是 `$ref: paths/xxx.yaml`）+ `paths/*.yaml` 分片 + `components/schemas/*.yaml` 分片。
- **Maya 插件 MD 文档**：`docs/api/maya_dna_calib_node.md`、`maya_commands.md`、`maya_face_map_node.md` 等，是给人看的前端使用文档，**不写进 `openapi.yaml` 的 `paths:`**（`paths` 的键必须以 `/` 开头的 URL 路径；Maya 节点命令不是 HTTP 路由）。这类文档同样要随代码重构同步，但改动对象是属性表、通道/关节表、命令参数与失败语义、附录。

本 skill 覆盖八类改动，都要“先全量定位、再改文件、最后校验”：

- **G. git 改动入口**：用户只给 .cpp 文件（或目录），要求“按 git 更改同步文档”，先划定改动范围再分流到 A–F / M。
- **A. 路由级**：新增 / 删除 / 迁移 URL（`git mv` 改名、去掉路径层级参数）。
- **B. 字段级**：后端结构体或响应新增/改名一个字段，需要同步可写 schema、响应 schema 描述、以及 path 分片里硬编码的字段清单。若新增字段是枚举型（如 `task_backend backend_`），还要决定“复用既有枚举 schema 还是内联手抄”，并把代码里的默认值与可选性写进 description。
- **C. 查询参数级 / 枚举取值级**：给 GET 等接口新增 `in: query` 过滤参数（可能一次缺多个，如 `backend`、`time_beg`、`time_end`、`episode`），或给枚举 schema（如 `TaskBackend.yaml`）追加取值，需要同步分片 `parameters`、枚举 schema 的 `enum` 与各取值 `description`、分片 `description` 里硬编码的过滤字段与“非法枚举值”清单。
- **D. 响应体改形级**：整个响应体形状变了（如列表接口从裸 `type: array` 改为 `{data, count, sum}` 对象），需要新建组合 schema、把分片 `responses.200` 的 `$ref` 改指新 schema，并核对 `description` 里对 `size` / `offset` 等参数作用范围的硬编码说明。
- **E. 多方法一致性级**：同一分片下 `get` 与 `post`（或 `put` / `delete`）共用一条 URL、且现在要返回同一个结构体时，要把两个方法的 `responses` 统一指向同一个 schema，并回读聚合读模型 schema 核对字段不漂移。
- **F. 实现逻辑说明级**：用户给的不是“结构变了”，而是“某段实现 / UE 插件代码怎么执行”的运行时逻辑，要求写进既有分片的 `description`（如“把 `DoodleLightingExecutor.cpp:636-677` 的灯光方案应用方式提取为文档，放到 `/api/doodle/ai/light/session/{}/iterate` 的描述中”）。本类**不改 `$ref`、不加字段、不改 `parameters`**，只写描述性说明，且必须先把口语 URL 反查到真实分片（见 F 第 1–3 步）。
- **M. Maya 插件 MD 文档同步 / 新建**：`docs/api/maya_*.md` 的属性表、通道/关节名表（常数、索引区间、维度）、命令参数与失败语义随代码重构同步；也覆盖“新增一条 Maya 命令章节”。手法是 `Select-String` 多文件定位 → 逐处 `read` + `edit` → 需要追加整段时走「临时 md + python 幂等追加」（M.2）→ 残留与 `\|` 转义复查（M.4 / M.5）→ verify 脚本把文档断言逐条对到源码（M.6）。新建文档的落点、附录锚点与可复跑校验见 M.9–M.12。

每类都要用 `pyyaml` 校验；`build/tmp/check_openapi.py` **在本工程已存在（已实测 `Test-Path` 为 True）**，先探测再运行，只有确认不存在才按 V.1 原样重建。本工作区里 `git mv`、`Remove-Item` 常被沙箱拒绝：迁移只能走“write 新建 + edit 旧文件 + 改 $ref”，删除旧分片也只能写占位说明。`git status` / `git diff` **是可用的**（G.1 就是靠它们），被拒绝时不要反复重试同一条命令。

分节编号沿用下表（A–E 为格式类改动，F 为“实现逻辑说明”改动，M 为 Maya 插件 MD 文档，V 为校验）：

| 节 | 内容 |
| --- | --- |
| G | 从 git 改动出发 |
| 0 | 从代码行号出发 |
| A | 路由级 |
| B | 字段级 |
| C | 查询参数级 / 枚举取值级 |
| D | 响应体改形级 |
| E | 多方法一致性 |
| F | 从实现代码提取行为逻辑写进既有分片 description |
| M | docs/api 下的 Maya 插件 MD 文档同步 / 新建 |
| V | 校验（所有类型都做，必须贴真实输出） |

详细清单与模板（按需打开，别在正文里重复抄写）：

- [references/steps-g0-ef.md](references/steps-g0-ef.md)：G / 0 / A–F 各节逐步操作（git 入口、行号反查注册 URL、路由/字段/参数/改形/多方法/描述说明）。
- [references/maya-doc-sync.md](references/maya-doc-sync.md)：M.1–M.12 全文细节（定位、补丁脚本、新增章节追加、verify 脚本骨架、附录、通道表机器比对）。
- [references/validation-and-pitfalls.md](references/validation-and-pitfalls.md)：V 节校验命令与全部 Pitfalls、Verification 验收清单。

## Steps

### G. 从 git 改动出发（用户只给 .cpp 文件或目录时，先做这一步）

1. 在仓库根先划范围：`git diff --stat -- <文件…>` 与 `git status --porcelain`，两处都要看（未跟踪文件不出现 `--stat` 里）。
2. 读完整 diff：`git --no-pager diff -- <文件…>`（不带 `--no-pager` 会卡在分页器）。
3. 按 `@@` 函数头把改动落到具体函数，得到「文件:函数 → 语义」清单。
4. 逐 hunk 区分**纯 clang-format 重排**与**语义改动**，两类都要写进报告，格式化类标“对文档无影响”。
5. 新键 / 新类名在 `docs/api` 上 `esearch` 一次，`total: 0` 即文档缺失；再用宽关键字确认该 URL 分片是否已存在（已存在则不加 `$ref`）。
6. 改动落在 `src/maya_plug/**` 时走 M 分支：先在 `maya_*.md` 上 `Select-String` 旧常量/旧字段名。
7. 报告里保留「git 改动 → 代码位置 → 注册 URL 或文档锚点 → 生效文档 → 是否新增 $ref」链条。

完整命令与逐 hunk 判定细则见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### 0. 从代码行号出发（用户给了 .cpp / .h / reg.h 路径 + 行号，或其口语 URL 时）

1. `read` 用户给的行号范围，拿到 handler 类名、HTTP 方法（`DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(<类名>, get)` 的第二实参）。
2. **用类名反查真实注册 URL**：在 `src/doodle_lib/http_method`（先 `<域>` 目录、再放宽到 `http_method` / `doodle_lib`）搜 `reg_t<` / `reg_c<`，写出 `reg_c` 所在文件与行号。行号与 `.h` 注释里的 URL 都不算注册事实。
3. 由 URL 反推分片文件名（A.1 规则），在 `openapi.yaml` 上确认它已被引用；已存在 = 改字段/参数/形状/描述，**不新增 `$ref`**。
4. `read` 目标分片全文作底稿，按 B / C / D / E / F 分支落地。
5. 若逐项比对后代码与文档已一致，结论就写“文档已与代码一致”，不编造改动；V 节校验照跑并贴真实输出。

细节见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### A. 路由级同步

1. 分片命名 = 路径转文件名：`/api/a/{id}/b` → `api_a_{id}_b.yaml`，参数保留花括号。
2. `write` 新分片（保留 `tags` / `summary` / `responses`，补齐新增层级参数，`description` 改成新语义）。
3. `edit` `openapi.yaml` 把旧 path 条目换成新 path + 新 `$ref`。
4. 删不掉旧分片：把旧文件整体替换为 `# 已迁移至 …` / `# 已删除：…` 注释，**并在报告里写明“需手工 `git rm`”**；`openapi.yaml` 里的旧 `$ref` 必须真的删掉。
5. 组合 schema 优先 `allOf` 复用既有 schema；关联对象外键必须读实现确认来源，不凭字段名猜。

完整步骤见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### B. 字段级同步

1. 先 `grep` 字段名在 `docs/api` 上全量定位（字段级改动通常不止一处）。
2. `read` 后端源头（`src/doodle_core/metadata/...`，路径别猜）确认可写性、默认值、是否只写不读。
3. 三处联动改：可写 schema、响应 schema 描述（含“不含密钥”清单）、path 分片里的可写字段清单。
4. 枚举型字段 `$ref` 复用既有枚举 schema（响应 `./X.yaml`、分片 `../components/schemas/X.yaml`），照抄仓库惯例，不内联手抄、不新建副本。
5. `if (j.contains(...))` + 成员默认值 = 可省略字段：不写进 `required`，并在 description 写明“省略时默认 xxx”；默认值只来自读到的代码。

完整步骤（含投影型响应、序列化语义、后端清单对齐）见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### C. 查询参数级 / 枚举取值级同步

1. `grep` 枚举 schema 名与参数名，列出所有引用点与分片里硬编码的过滤字段清单。
2. `read` handler 的取参调用，**一次可能缺多个参数**，别只补用户点名的那一个。
3. 改分片 `parameters`：`schema` 用 `$ref` 复用枚举；时间参数写明格式与是否闭区间。
4. 改枚举 schema：新值追加在 `enum` 末尾保持原顺序，`description` 补中文语义（含异步/同步、是否已下线）。
5. 改分片 `description` 的过滤语义行与“非法枚举值”清单，两处同步。

完整步骤见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### D. 响应体改形级同步（裸 array → 组合对象）

1. 比对代码实际写出的键与分片 `responses.200.schema`，确认是整体改形而非加字段。
2. `write` 组合 schema（如 `components/schemas/TaskListPage.yaml`）：`data.items.$ref` 指向已存在的 schema，`count` / `sum` 的类型与可空性来自代码。
3. `edit` 分片把 `responses.200` 的 `$ref` 改指新 schema（2xx 其他状态码与 `default` 一起改）。
4. 改分片 `description` 为对象语义，说明 `size` / `offset` 只作用于 `data`。

完整步骤见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### E. 多方法一致性同步（同一 URL 的 get / post 返回同一结构体）

1. `grep` 类名确认 `get` 与 `post` 实现行号都存在，报告里两个都写。
2. `read` 两个实现写出的 JSON 键，确认键名与形状确实相同。
3. 依聚合/读模型结构体定义出权威字段清单，`write` 新 schema（description 写明“get 与 post 都返回本形状”）。
4. 整体重写分片，让两个方法的 `responses.200` 都 `$ref` 同一 schema，其他方法保持原样。
5. 回读聚合读模型 schema（如 `AiLightSessionDetail.yaml`）逐字段比对，差异写进报告。

完整步骤见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### F. 实现逻辑说明级（写进既有分片 description）

1. **别用口语 URL 搜分片**：`iterate` vs `_iteration` 这类 0 命中是已知现象，不代表文档缺失，**不要因此新建分片**。
2. 从注册路由反推真实 URL 与分片名（`.h` 注释只是口语写法，以 `reg_c` / 实现为准）。
3. `read` 分片确认 `get` / `post` 两段都在，并写出「口语 URL → 真实 URL → 分片文件」对照与依据。
4. 读用户给的实现行号；它调用的辅助函数用 `esearch` **限定目录**定位（多函数名 `|` + `include=*.cpp` 会零命中），再 `read` 拿常量与分支。
5. 只写代码里真实存在的步骤与数值；代码没有的行为不补。
6. 用 `edit` 给 `get` 与 `post` 的 `description` 各追加一个小节，**不改 `responses.$ref`**。
7. 回读分片核对叙述与源码一致、YAML 块内缩进正确，再走 V 节。

完整步骤见 [references/steps-g0-ef.md](references/steps-g0-ef.md)。

### M. docs/api 下的 Maya 插件 MD 文档（属性表 / 通道表 / 命令参数 / 附录 / 新增章节）

适用范围：`docs/api/maya_*.md`。这些是给人读的接口文档，**不进 `openapi.yaml` 的 `paths:`**。M.1–M.12 的完整命令、脚本骨架与判定细则见 [references/maya-doc-sync.md](references/maya-doc-sync.md)。

#### M.1 同步已有文档：先定位再动手

1. `Select-String` 一条命令扫多个文档（旧常量、旧字段名、旧措辞），先看命中再判断“文档没有该说法”。
2. 按命中行用 `read` 带 `offset` / `limit` 读窗口，记下「节号 / 行号 → 要改什么」。
3. 1–2 处精确替换用 `edit`；同一文件多处（表格行、公式段、编号步骤）或要**追加整段章节**时走 M.2。
4. 改完进入 M.4 残留复查、M.5 转义复查、M.6 verify 脚本。

#### M.2 写补丁/追加脚本（pwsh 不支持 here-doc）

1. **不要在 pwsh 里用 here-doc 喂 python**（`ParserError: 重定向运算符后缺少文件规范`）。
2. 用 `write` 把脚本落到 `E:\Doodle\build\maya\_scan\`（每个补丁一个文件，如 `_doc_patch.py`），脚本用 `pathlib.Path(r"E:\Doodle\docs\api\...")` 绝对路径 + `read_text(encoding="utf-8")`，`replace` 逐条改，末尾 `write_text`。
3. **改 Markdown 正文不要用 `apply_patch`**：补丁正文里带 `+` 前缀的行（列表、代码块、`++` 之类）会被当成 diff 增行，直接 `Invalid patch at line N: Expected a context …` 解析失败。要加内容就走 M.3 的「临时 md + python 拼接追加」。
4. `replace` 的旧串必须是刚从文档里读到的原文（含 `|` 分隔符与反引号）；匹配不到时 `str.replace` 静默不生效、脚本照样打印 `done`，靠 M.4 残留检查兜底。
5. 执行：`cd "E:/Doodle/build/maya/_scan" && python _doc_patch.py`。每个脚本只改一个文档，改完立刻做该文档的残留检查。

#### M.3 新增章节的落地：临时 md + python 幂等追加

1. **先用 `od` / `tail` 确认原文件尾换行**：`tail -c 120 docs/api/maya_commands.md | od -c | tail -5`，确认最后是 `\n`，否则追加会与上一行粘连。
2. 用 `write` 把整段章节（含开头的 `---` 与 `## \`<命令名>\`` 标题）写到临时 md：`build/maya/_scan/<name>_section.md`。
3. 用 `write` 落一个 python 追加脚本，逻辑固定为：读原文 → **判断目标标题（如 `## \`doodle_xgen_abc_export\``）是否已存在，已存在则打印 `already present, skip` 直接退出**（幂等，重复执行不产生重复章节）→ 否则 `text.rstrip()` 后拼接章节再 `write_text` → 打印 `appended` / `has heading` / `total lines` 作为落地证据。
4. 跑脚本后确认打印的标题与行数符合预期；建章内容必须来自源码（M.1 第 2 步读到的实现），不凭命名猜参数语义。
5. 新增命令章节的小节顺序与既有命令节对齐：`用途` / `参数` / `计算规则`（若有）/ `返回值` / `失败` / `调用示例` / `备注`。
6. 文档开头已有的“这些命令不是 HTTP 接口、不并入 `openapi.yaml` 的 `paths`”声明保持不动，新章节不重复声明、也不往 `paths` 里加键。

#### M.4 文档里要改的内容（节点 / 命令类）

属性表行（数字与说明里的分组语义同时改）、原理/公式小节（正负、分组、写入区间与源码逐字对齐）、编号步骤清单（整段重写且编号连续）、失败表与边界小节、命令参数表（长短标志、类型、默认值、必填、标志值语义与命令帮助文本一致）、附录锚点（`## 附录 A` 已存在则跳过）。

#### M.5 残留复查（改完必做）

1. 一次扫全部改动文档：`Select-String -Path "docs/api/maya_commands.md","docs/api/maya_dna_calib_node.md" -Pattern "<旧常量>"`（或 `grep -n "待定\|TODO\|<类名>\|需反查" docs/api/maya_commands.md`，空输出 = 无占位符）。
2. 逐条判定剩余命中：属于正确的新表述（如区间边界 `face_map_coef[11658..23315]`）保留并在报告里说明原因；漏改的回 M.1 补。
3. 旧名字还在头顶解释里的情况，交给 M.6 的头文件断言一次性覆盖。

#### M.6 Markdown 表格转义复查（只判表格行）

1. **表格内**的 `|` 必须写成 `\|`；**正文段落与列表里**的 `|value|` 属于正常数学写法，**不要动**。补丁脚本最容易把 `\|` 写回 `|` 把表格打断。
2. 复查：`grep -n "value|" docs/api/maya_commands.md`，逐行看**行首是否为 `|`**：在表格行里就必须是 `\|`；出现在正文/列表（如“命令按 `gui / |value|` 反解系数”）就是正确保留项，不能盲改。
3. 再抽查失败表那几行，确认 `gui[i] / \|value\|` 这类单元格没被破坏。

#### M.7 verify 脚本：把文档断言逐条对到源码

1. 落到 `E:\Doodle\build\maya\_scan\verify_doc_<主题>.py`，写死文档与源码绝对路径（如 `docs/api/maya_commands.md`、`src/maya_plug_mll/comm/export_xgen_abc.cpp` / `.h`）。
2. 断言分两组、逐条打印 `OK` / `FAIL` 与所在文件：
   - **[D] 文档组**：章节存在、开头声明非 OpenAPI、参数长短标志行（`-rs` / `-ml`）、返回值成对形状（`MStringArray` 成对排列）、算法要点关键字、表格行 `\|` 转义仍在。
   - **[C] 源码组**：头文件里新常量存在、旧常量已无、实现里的维度表达式（如 `l_channel_count * l_input_count * 2`）与文档声明一致。
3. 跑 `cd "E:/Doodle/build/maya/_scan" && python verify_doc_xgen.py`，期望逐项 `OK`（同名章节类任务实测 22 项全过），把真实输出贴进报告。
4. **首次失败先怀疑脚本自己的匹配串**（如脚本写 `k_input_count`、源码是 `l_input_count`），重读源码确认后改脚本；失败必须归到「脚本匹配写错」或「文档与代码不符」两类之一。
5. 数条目一律用 `splitlines()`，不要用 `wc -l`（末行无换行会少算 1）。

#### M.8 新建 Maya 插件文档（docs/api 下的独立 md）

落点 `docs/api/maya_<节点或命令>.md`，开头声明“Maya 节点/插件命令文档，不是 HTTP 路由，不并入 `openapi.yaml` 的 `paths`”；风格对齐同目录既有 md；属性长短名、维度、通道表全部来自 `src/maya_plug/node/<node>.cpp` 与 `src/maya_plug/data/<x>.h`；内部链接逐个核对目标存在；写完做 M.5 / M.6 / M.7 三连。

#### M.9 非 HTTP 的 Maya 命令该写到哪里

`MPxCommand` 注册、读共享内存端口的命令不是 HTTP 路由，不能塞进 `paths:`（键必须是 `/` 开头的 URL）。给用户 2 个落点选择（主文件加章节 vs `docs/api` 下新建独立 md），两者都说明“不并入 `paths`”；选定后按 M.8 落地，正文覆盖注册机制、参数/返回值与失败语义。

#### M.10 通道表 / 常量表与头文件逐项机器比对

脚本从数据头（如 `face_map_data.h` 的 `k_channel_names`）提取名字与索引，**情绪 7 个、音素 16 个、semantic 共 23 个（索引 0–22）** 这类数字只能是提取结果；脚本把文档表格与头文件逐项比对并输出“无缺失、索引顺序一致”；不一致先按 M.7 第 4 条排查脚本正则，再改文档。通道表规模（如 50 = 27 实机 + 23 语义）在文档里写明分组归属。

#### M.11 数值/符号类改动自查

文档自查怀疑数值写错时，**回头读源码再下结论**，不要直接改文档数字；`grep` 常量定义处确认实际维度，再决定改文档还是改脚本断言。

#### M.12 命名规则类文档（自动命名、序号不复用）

写自动命名规则时必须写明生成规则、改名入口（如 PATCH 改名）与序号复用策略，全部来自代码；删除/边界情形（如删掉唯一最大序号后回到 `录屏_1`）作为独立小节写清，对应 OpenAPI 分片（Summary / 详情 / 上传 / 转码）也要同步 `name` 字段。

#### M.13 收尾：清理本次临时脚本，不动既有脚本

1. 删掉本次产生的临时文件（`rm -f _doc_patch_xgen.py verify_doc_xgen.py <name>_section.md`）后 `ls` 确认目录只剩既有文件。
2. `build/maya/_scan` 下的 `_doc_patch.py`、`_doc_patch2.py`、`bench_*.py`、`build_scene*.py`、`appendix_a.md` 等是**此前任务留下的既有文件，保持不动**，报告里明确写“这些不是本次产生”。

### V. 校验（八类改动都做，且必须贴真实输出）

1. **先 `Test-Path` 探测、再 `read` 确认检查项、最后才跑** `python build/tmp/check_openapi.py`（workdir 为仓库根）；输出 `total paths: N` 与两个空的缺失列表。只有 `Test-Path` 为 False 时才重建：把脚本写到工作区 `build/tmp/check_openapi.py`（临时文件只进 `build/`，见 AGENTS.md §1），让它遍历 `docs/api/openapi.yaml` 里每个 `paths:` 条目的 `$ref`、逐条确认分片文件存在，并汇总各分片引用的 `components/schemas/*.yaml` 是否存在，最后打印 `total paths` 与两个缺失列表。**不要**从仓库外的旧 checkout 复制。
2. 对每个改动过的 YAML 逐个 `yaml.safe_load`，报告 `YAML OK`。
3. **断言分片结构不只解析**：打印 `properties` 键清单 / `parameters` 的 `name` / 两个方法的 `responses.200.schema` 与两段 description 长度和关键字。
4. `glob` / `grep` 核对分片清单与 `openapi.yaml` 的 `$ref` 一一对应，新建 schema 至少被一个分片引用。
5. **Maya MD 不走 yaml**：跑 M.7 的 verify 脚本贴真实输出，再做 M.5 残留与 M.6 转义复查，逐条说明剩余命中属“正确新表述”还是漏改；未转义竖线只在表格行内判。
6. `git status --porcelain -- docs/api` 核对改动边界只含预期文件；临时脚本清理后 `ls build/maya/_scan` 确认既有脚本未被动。

命令原文见 [references/validation-and-pitfalls.md](references/validation-and-pitfalls.md)。

## Pitfalls

按类别速查（完整说明与 evidence 出处见 [references/validation-and-pitfalls.md](references/validation-and-pitfalls.md)）：

- **在 pwsh 里用 here-doc 跑 python**：报 `ParserError`，改用 `write` 落脚本到 `build/maya/_scan/`。
- **用 `apply_patch` 往 Markdown 加章节**：正文里带 `+` 前缀的行被当成 diff 增行，报 `Invalid patch at line N: Expected a context …`；改走 M.3 的临时 md + python 幂等追加。
- **追加前不确认尾换行 / 脚本不判标题已存在**：前者把新章节粘到上一行，后者重复执行出两份章节；先 `od -c` 看尾部，脚本里加“标题已存在则跳过”。
- **补丁脚本 `replace` 旧串与原文不差一字**：静默不生效还打印 `done`，只能靠 M.5 残留复查判成败。
- **残留命中一律当漏改**：区间边界写法是正确保留项，逐条判定并写清保留原因。
- **表格里的 `|` 没转义（或反过来把正文 `|value|` 也改了）**：只在行首为 `|` 的表格行里判 `\|`，正文与列表里的 `|value|` 保持不动。
- **verify 脚本一失败就改文档数字 / 用 `wc -l` 数条目 / 附录重复追加**：先查脚本匹配串；条目用 `splitlines()`；追加前判 `## 附录 A` 已存在。
- **清理时误删既有脚本**：只删本次生成的补丁/verify/临时章节 md，`build/maya/_scan` 下其他文件保持不动。
- **把 Maya 命令塞进 `openapi.yaml` 的 `paths`**：键必须是 `/` 开头的 URL。
- **口语 URL 0 命中就断言文档缺失 / 从行号猜 URL / 猜结构体路径**：反查注册表拿真实 URL；结构体路径读 include 头文件定位。
- **esearch 的 0 命中当成“符号不存在”**：索引陈旧是常态，立刻回落 `grep` 并从窄到宽换两个目录；但在 `docs/api` 上 0 命中是“文档缺失”的有效信号。
- **已知路径只是缺引用就去加 `$ref`**；**只改 `openapi.yaml` 不改分片**；**字段/参数/响应改形只改一处**（可写 schema、响应描述、分片硬编码清单三处联动）。
- **枚举型字段内联手抄 / 与 `$ref` 来回改判**：照抄 `Task.yaml` 的 `backend: $ref: ./TaskBackend.yaml` 惯例。
- **可选字段漏写默认值语义或误入 `required`**；**只统一一个方法的 `responses`**；**改了两处形状却没回读聚合 schema**。
- **写了描述不核对就交差 / 描述里写了代码没有的行为 / 只给 get 写说明 post 不写**：成稿立刻回读修正，两段都写且不改 `$ref`。
- **没探测就重建校验脚本 / 没跑就说校验通过 / 用占位符充当执行结果**：报告里不许出现 `<类名>`、`待定`、`需反查`。
- **`git mv` / `Remove-Item` 被沙箱拒绝**：按 A 的 write + edit 路径走，别重试也别换 shell。
- **不要碰 `external/` 与 `vcpkg/`**，文档改动只限 `docs/api/`；**不要跑构建/测试来“验证文档”**；**不要 `git commit`**。

## Verification

- `python build/tmp/check_openapi.py`：`total paths: N`，`missing path refs` 与 `missing schema refs` 均为空。
- 每个改动过的 YAML `yaml.safe_load` 通过并报 `YAML OK`；V.3 断言打印的键清单 / `$ref` / description 关键字与代码一致。
- `git status --porcelain -- docs/api` 只出现预期的 `M` / `??` 条目。
- git 入口任务：报告含 `git diff --stat` 增删行数与逐 hunk 的“语义 / 纯 clang-format”判定。
- 行号入口任务：报告先给「行号 → 类名 → 注册 URL（含 `reg_c` 文件行号）→ 分片 → 是否新增 `$ref`」对照。
- 字段 / 参数 / 枚举 / 改形 / 多方法：`grep` 确认三处（可写 schema、响应描述、分片清单）或两方法 `$ref` 同一 schema，聚合 schema 已比对。
- F 类：两段 description 非空且含新写小节关键字，`responses.200.schema` 相同，`openapi.yaml` 未新增条目。
- **Maya 文档（M 类）**：verify 脚本真实输出里 [D] 文档断言与 [C] 源码断言全部 `OK`（同名章节任务实测 22 项）；追加脚本第二次执行打印 `already present, skip` 且行数不变；M.5 残留剩余命中逐条归为“正确新表述”或已修；表格行 `\|` 未被破坏、正文 `|value|` 未被误改；条目表用 `splitlines()` 报出数字（如附录 870 条、通道 50 = 27 + 23）；`ls build/maya/_scan` 确认本次临时文件已清理、既有脚本未动。
- 新建 Maya 文档：开头声明不并入 `paths`；属性长/短名与维度来自源码；内部链接目标全部存在；`## 附录 A` 重复执行不产生重复附录。
- 最终报告固定用表格收口（每行一个改动点，无改动也列一行），列：代码位置（文件:行/函数）| 实际注册 URL / 文档锚点 | 生效文档 | 是否新增 `$ref` | 说明；表格下方附 `check_openapi.py` 真实输出、`YAML OK`、verify 脚本输出、`git status --porcelain -- docs/api`，并注明改动未提交、残留旧分片需手工 `git rm`。
