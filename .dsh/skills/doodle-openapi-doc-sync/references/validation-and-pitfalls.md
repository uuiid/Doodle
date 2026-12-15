# V 节校验命令、Pitfalls 全文与 Verification 验收清单

## V. 校验（各类改动都做，且必须贴真实输出）

1. **先确认脚本在不在，再读脚本确认它检什么，最后才跑**：先 `Test-Path E:\Doodle\build\tmp\check_openapi.py` 并 `python --version`、`ls E:\Doodle\build\tmp\*.py`。**本工程 `build/tmp/check_openapi.py` 实际上常常已存在**（evidence 步骤 34 输出 `True`），直接 `read` 它确认检查项（遍历 `openapi.yaml` 的 `paths` 查每个 `$ref` 文件是否存在、再查分片里的 `#/components/schemas/...` 引用）并运行即可。只有 `Test-Path` 为 False 时才 `esearch` 搜 `check_openapi.py`（先 `path=E:\Doodle\build\tmp`，再放宽到 `E:\Doodle`，旧副本可能在 `E:\Doodle_old\build\tmp\check_openapi.py`），`read` 旧副本后 `write` 重建再跑。
   - 运行：`python build/tmp/check_openapi.py`（workdir 为仓库根）。它输出 `total paths: N`、`missing path refs: []`、`missing schema refs: []` 与若干 `parsed OK: ...` 行（evidence 步骤 36：`total paths: 227`，两个列表均空）。
   - 不要用 PowerShell 内联 `python -c` 写带 `$ref` 的完整脚本（`$` 会被吞掉）。
2. 对每个改动过的文件单独做 `yaml.safe_load` 解析校验（含 `openapi.yaml` 本体与新建 schema），例如：
   ```powershell
   python -c "import yaml,io; [yaml.safe_load(io.open(p,encoding='utf-8')) for p in ['docs/api/openapi.yaml','docs/api/paths/api_data_sequences_with-tasks.yaml','docs/api/paths/api_data_entities_{id}.yaml','docs/api/components/schemas/SequencesWithTasks.yaml','docs/api/components/schemas/EntityEpisodeExtend.yaml']]; print('YAML OK')"
   ```
3. **断言分片结构（不只解析）**：用 pyyaml 读回分片，打印被断言的具体值，证明改动真的落到了目标位置。对 F 类（描述说明）用下面这行的口径（evidence 步骤 37）：
   ```powershell
   python -c "
   import yaml,io
   p='docs/api/paths/api_doodle_ai_light_session_{session_id}_iteration.yaml'
   d=yaml.safe_load(io.open(p,encoding='utf-8'))
   print('methods:', list(d.keys()))
   print('get schema ref:', d['get']['responses']['200']['content']['application/json']['schema'])
   print('post schema ref:', d['post']['responses']['200']['content']['application/json']['schema'])
   print('get desc len:', len(d['get']['description']))
   print('post desc len:', len(d['post']['description']))
   print('get mentions 步骤一:', '步骤一' in d['get']['description'])
   print('post mentions ApplyCandidateToWorld:', 'ApplyCandidateToWorld' in d['post']['description'])"
   ```
   期望：`methods` 含 `get` / `post`、两边 schema `$ref` 完全相同、两段 description 非空且都含新写的小节关键字。字段/参数类改动则改为打印 `properties` 键清单与 `parameters` 里的 `name`（如 `ji_du2`、`backend`）。多行 `python -c` 在 pwsh 里用双引号包裹、脚本内用单引号，必要时写成 `build/tmp/` 下的一次性脚本。
4. 用 `glob`（如 `docs/api/paths/*canvas*`）或 `grep` 核对分片清单与 `openapi.yaml` 的 `$ref` 一一对应，并确认 `openapi.yaml` 里已无对旧分片的引用；新建的组合 schema 用 `grep` 其文件名确认被至少一个分片引用。
5. **Maya MD 文档校验不走 yaml**：跑 M.7 的 `verify_doc_<主题>.py`（[D] 文档断言 + [C] 源码断言全部 `OK`，同名章节任务实测 22 项、节点任务 14 项），粘贴真实输出；再跑 M.5 残留检索与 M.6 转义复查，逐条说明剩余命中属“正确新表述”还是漏改。
6. **核对改动边界**：`git status --porcelain -- docs/api` 覆盖 OpenAPI 与 Maya md，确认只改了预期文件（`M` 已改分片、`??` 新建 schema/新建 md），没有越界改动；报告里列出这些状态。
7. **确认临时文件已清理**：`ls build/maya/_scan/*.py build/maya/_scan:*.md` 一类命令列目录，报告里说明本次脚本已删、既有脚本未动。

## Pitfalls 全文

- **把用户给的 git 入口当成“没给入口”**：用户说“检查这两个 .cpp 的 git 更改并同步文档”时，起点是 `git diff --stat` + `git status --porcelain` + `git --no-pager diff`，不是行号。直接 `read` 整份 .cpp 会淹没在格式化噪音里，也无法在报告里说清哪些 hunk 是 clang-format。
- **`git diff` 不带 `--no-pager`**：沙箱里会卡在分页器。一律 `git --no-pager diff -- <files>`。
- **把格式化噪音当语义改动（或反之）**：`update(...)` 换行、`json{...}` 块移位只是 clang-format；只有新增键、新增分支、新增路由、新增成员才是语义改动。报告里两类都要写明，语义改动对应到文档，格式化部分标“对文档无影响”。
- **在 pwsh 里用 here-doc 跑 python**：`python - <<'PYEOF' … PYEOF` 在 PowerShell 下报 `ParserError: 重定向运算符后缺少文件规范`（evidence 步骤 10），命令直接失败。改法是 `write` 把补丁脚本落到 `build/maya/_scan/_doc_patch.py` 再 `python _doc_patch.py`（evidence 步骤 11–12），不要换 shell、也不要反复改写引号重试。
- **用 `apply_patch` 往 Markdown 里增段**：补丁正文中带 `+` 前缀的行会被当成 diff 增行，直接 `Invalid patch at line 67: Expected a context (' '), added ('+'), removed ('-') line, or '@@'`（evidence 步骤 18 / 144）。改用 `write` 落临时 md 章节文件 + python 拼接追加（M.3）。
- **追加前不确认文件尾换行**：`tail -c 120 <doc> | od -c | tail -5` 先看结尾是不是 `\n`（evidence 步骤 20），否则新章节会和上一行粘成一行。
- **追加脚本不判标题已存在**：脚本必须 `if "## \`<命令名>\`" in text: print("already present, skip")`，否则重复执行会出现两份章节；跑完再执行一次确认打印 skip 且行数不变。
- **补丁脚本 `replace` 旧串与文档原文不差一字**：旧串漏一个空格或少一个 `\|`，`str.replace` 静默不生效，脚本照样打印 `done`。旧串必须从刚 `read` 出来的原文复制；跑完立刻用 M.5 的残留检查判断成败，不靠 `done`。
- **残留命中一律当漏改**：`11658` 在新表述里还会作为区间边界出现（`face_map_coef[0..11657]`、`[11658..23315]`），属于正确的保留项（evidence 步骤 16–17）。逐条判定，报告里写清“保留原因”，同时也别把真正漏改的那条一起放过。
- **表格里的 `|` 没转义 / 反过来把正文 `|value|` 也改了**：转义规则**只在表格行（行首 `|`）内成立**。`Select-String -Pattern "value\|"` 命中的正文与列表（如“命令按 `gui / |value|` 反解系数”“只有一条样本时退化为 `gui / …`”）是正确写法，保持不动（evidence 步骤 29–30）；只有表格单元格漏转义才修。
- **verify 脚本一失败就改文档数字**：先查脚本自己的匹配串。evidence 步骤 23–25 的失败是脚本写了 `k_input_count` 而源码是局部变量 `l_input_count`；重读 `dna_calib_node.cpp` 确认代码无误后改脚本匹配串，得到全部通过。报告里要把失败归到「脚本匹配写错」或「文档与代码不符」两类之一。
- **用 `wc -l` 数条目**：末行无换行会少算，附录/通道表条目一律用 `splitlines()` 统计（如 870 行关节表）。
- **附录重复追加**：脚本不判断 `## 附录 A` 是否已存在就追加，重复执行会出现两份附录；先判锚点再加，并把“重复执行不产生重复附录”作为验收项。
- **清理时把既有脚本一起删了**：只删本次 `write` 出来的补丁/verify/临时章节 md（evidence 步骤 33 的 `rm -f _doc_patch_xgen.py verify_doc_xgen.py xgen_abc_export_section.md`），`_doc_patch.py`、`_doc_patch2.py`、`bench_*.py`、`build_scene*.py`、`appendix_a.md` 等既有文件保持不动（步骤 34）。
- **把 Maya 命令塞进 openapi.yaml 的 paths**：`paths` 键必须是 `/` 开头的 URL；Maya 插件命令（如读共享内存端口的 `doodle_kitsu_supplement_info`）不是 HTTP 路由。落点给用户选（主文件章节 vs 独立 md），选定后别在 `paths:` 里新增非法键。
- **把用户口语 URL 直接当分片名去搜，0 命中就断言文档缺失**：`iterate` vs `_iteration` 是已知情况——`docs/api/paths` 上 `*iterate*`、`content:/iterate`、`grep iterate` 全部 0 命中（evidence 步骤 9-11），但分片 `api_doodle_ai_light_session_{session_id}_iteration.yaml` 一直都在。退回 `src/doodle_lib/http_method` 找注册路由（`ai_light.h` 注释行 / `ai_light.cpp` 的 `iteration_submit_route` 实现 / `kitsu.cpp` 的 `reg_c`），由真实 URL 反推文件名再 `read`。
- **把“把实现逻辑提取为文档”当成六类之外的私活**：这是第七类 **F**，照样要按 F 定位真实分片、读源码、写 get/post 两段 description，并在报告里给出依据；不要因为“没有字段/路由变化”就跳过校验或自创一个新分片。
- **多函数名 `grep` + `include=*.cpp` 零命中当“函数不存在”**：evidence 步骤 19 用 `ResolveLightPlacement|ResolveSourceRadiusCm|...` + `include=*.cpp` 在 `src` 上无匹配，步骤 20 用 `esearch` 限定 `path=E:\Doodle\script\uePlug\Doodle\Source` 一次就命中 3 处。UE 插件源码优先 `esearch` + `path` 限定目录，命中后再 `grep` 单文件取行号。
- **把 esearch 的 0 命中当成“符号不存在”**：本工作区 Everything 索引陈旧是常态（同一次任务里 `iteration_submit_route` 在 `kitsu.cpp` 上 `total: 0`、`ai/light/session/...` 片段却能在 `openapi.yaml` 上命中）。0 命中只说明该范围内索引没刷。立刻退回 `grep`，并且**从窄到宽换两个目录**：先 `path=src/doodle_lib/http_method/kitsu` + `include=*.cpp` 找实现，再 `path=src/doodle_lib`（pattern 加 `|` 备选写法）找 `reg_c<>` 注册点。只有两轮都空、或 `grep` 报 `exit 2` 路径不存在，才能说该符号不在代码里。而且在 `docs/api` 上 0 命中恰恰是“文档缺失”的**有效信号**，要立刻新建 schema / 补字段。
- **从行号猜 URL / 猜结构体路径**：行号只告诉你 handler 在哪，真实注册 URL 要去注册表（`kitsu.cpp` 的 `reg_t<>` / `reg_c<>`）里按类名反查；`.h` 里的宏声明也只是声明。结构体在 `src/doodle_core/metadata/...`，`src/doodle_lib/metadata/seedance2` 这类路径不存在时 `grep` 会直接 `exit 2`，别在同一路径上反复重试，换成 include 头文件名 / `include=*x*.h` 过滤再搜。
- **已知路径只是缺引用就去加 `$ref`**：分片已存在说明这是改字段/参数/响应形状/描述说明，`openapi.yaml` 不动，报告里要明确说“不是新路径”。
- **`git mv` / `Remove-Item` 会被沙箱拒绝**（`ResourceUnavailable: ... 拒绝访问`）。别重试、别换 `cmd /c del`，按 A.3–A.5 的 write + edit 路径走。
- **只改 `openapi.yaml` 不改分片**：`$ref` 指向不存在的文件名，文档校验必挂。新建分片、改 `$ref`、处理旧分片必须一起做。
- **字段级只改一处**：只往 Write schema 加字段、忘了响应 schema 的“不含密钥”描述和 path 分片的“可写字段清单”，文档会自相矛盾。动手前先全量 `grep` 字段名拿到完整清单。
- **写了描述不核对就交差**：`write` / `edit` 出来的 description 常把项目过滤、外包账号、默认值、步骤顺序写反，**成稿后立刻回读并 `edit` 修正**（evidence 里就是 write 后马上 edit 才把过滤语义写对），再进入校验。
- **描述里写了代码没有的行为**：F 类的步骤、数值、回退规则必须逐条对应读过的源码（如 `DoodleLightingOps.cpp` 里的 `GDefaultDistanceM = 3.0`）；没有源码支撑的“看起来合理”的说法不要写。
- **只给 get 写说明、post 不写**：同一 URL 的 `get` 与 `post` 共用一份数据形状（evidence 步骤 31-33 两段都补了），只写一段会让两个方法的文档口径分裂；两段都补，且都不改 `responses.$ref`。
- **投影型响应漏写“未返回的字段”**：只写“返回 entity 部分字段”而不列 `code` / `project_id`，调用方会照 `Entity.yaml` 取全量字段导致空值；扩展数据（如 `ji_du2`）也要写清写入入口是哪个 PUT。
- **复用形状的后端清单只改一处**：`TransferStationTaskDataRequest.yaml` 说“只有 transfer_station”，而分片后端对照表没加 `kmt_image` 行（含 `/v1/images/generations`、`/v1/images/edits` 与计费方式），文档就会前后打架；先 `grep` 后端清单再逐处改，只留一种说法。
- **新增枚举型字段时在 `$ref` 与内联之间来回改判**：先看既有引用点（`Task.yaml` 的 `backend` 就是 `$ref: ./TaskBackend.yaml`），照抄仓库惯例落地一次，别“先 $ref → 嫌描述不贴切改内联 → 再改回 $ref”。枚举 schema 的 `description` 就是各引用点共用的权威说明，不算跑偏。
- **内联手抄枚举值**：无论是新字段属性还是查询参数 `schema`，都 `$ref` 到枚举 schema，避免值与 schema 漂移；也不要新建第二份 `TaskBackend` 副本。
- **可选字段没写默认值语义 / 误加进 `required`**：`if (j.contains(...))` + 成员默认值 = 可省略字段，必须进 `required` 之外，并把“省略时默认为 xxx”写进接口 description；只加 `properties` 属性会让调用方不知道省略后的行为。
- **查询参数级只加参数块**：只往分片 `parameters` 里塞 `backend`，却没在枚举 schema 里加值、没改分片 `description` 的过滤语义与“非法枚举值”清单，是最容易漏的联调点；三处一起改。也别只补用户点名的那一个参数：handler 里 `time_beg` / `time_end` / `episode` 等一起被读取时，分片缺的都要补齐。
- **响应体改形只换 `$ref` 不建 schema**：把分片 `$ref` 改成 `../components/schemas/TaskListPage.yaml` 却没 `write` 该文件，`check_openapi.py` 会直接报 missing schema refs；新建文件里的 `items.$ref` 也要指向真实存在的 `X.yaml`。
- **改形后没改描述**：分片 `description` 还写着“返回数组”，或没说明 `size` / `offset` 只作用于 `data`、`count` / `sum` 不受分页影响，调用方会误用。
- **只统一了一个方法的 responses**：同一 URL 的 `get` 改成新 schema 而 `post` 还挂在旧 schema（或反过来）时，用户看到的仍是“两个 URL 结构不一致”。改完必须 `read` 整个分片，确认每个方法各自的 `responses.200.$ref` 是同一个文件。
- **改了两处形状却没回读聚合 schema**：新 schema 的 `iteration` 字段若与 `AiLightSessionDetail.yaml` 的 `iterations` 项类型不同（如一处 `integer` 一处 `int64`/`nullable`），同一数据在文档里出现两种形状。改完顺手 `read` 聚合 schema 比对，**并把逐字段比对结果写进报告**，不能只写“已核对”。
- **没探测就重建校验脚本 / 没建脚本就说校验通过 / 用占位符充当执行结果**：`build/tmp/check_openapi.py` **在本工程已存在**，先用 `Test-Path` + `ls build/tmp/*.py` 探测（evidence 步骤 34 输出 `True`）。别跳过这一步，也别写 `missing path refs: []`（假设值）充当输出——报告里必须贴出真实运行结果（`total paths: N`、两个缺失列表、`YAML OK`），并且先 `read` 脚本确认它真的检查这些项。同样地，报告里**不允许出现 `<类名>`、`待定`、`需反查` 这类占位符**：每个类名、URL、行号、文件名都要是实际读到的值。
- **只解析不断言**：`yaml.safe_load` 通过只说明 YAML 语法没坏，不代表新字段落到了 requestBody / responses 里、或描述小节真的写进去了。按 V.3 把 `properties` 键清单、`responses.200.schema`、两段 description 的长度与关键字打印出来核对。
- **枚举值追加打乱顺序 / 漏写语义**：新值要接在 `enum` 末尾保持既有顺序，且枚举 schema 的 `description` 里必须写明它的中文语义（含异步/同步、是否已下线），只在 `enum` 里加一个裸字符串不算同步。
- **新路径多出的层级参数漏写**：`subproject_id` 之类必须同时出现在每个受影响分片的 `parameters` 里；反过来，路径缩短后要批量清掉则用脚本 + `grep` 验证，别靠肉眼。
- **文件名花括号**：参数名要保留 `{...}`（如 `api_..._{subproject_id}_canvas.yaml`），不要转成别的占位符。
- **用户先改过的文档不是错误**：不要把 `canvas` 回滚成 `canvas_ids` 之类，只修正真正不一致的地方。
- **Maya 文档没写清“不是 OpenAPI”**：`docs/api/maya_*.md` 必须在开头说明它是 Maya 节点/命令文档、不并入 `openapi.yaml` 的 `paths`；也不要反过来把它挂进 `paths` 制造非法键。
- **Maya 文档的属性表只改数字不改语义**：系数从 `11658` 变 `23316` 时，说明列要同时写出“正向 11658 + 负向 11658”和符号决定写入哪一组，否则前端按旧语义调用。
- **Maya 文档改了却没用机器比对**：属性表、通道表、附录、新增章节都跑 M.7 / M.10 脚本把文档断言对到源码，输出真实 `OK`/`FAIL`；没跑就写“已核对”不合格。数值/符号自查按 M.11 先读源码再改文档。
- **Maya 文档校验去装包**：`mayapy` 无 `yaml`、本机 `node` 无 `yaml` / `js-yaml`，改用既有 `docs/api/_check_refs.cjs` 或 `grep` 结构自检，**不要 `pip install`**。
- **不要碰 `external/` 与 `vcpkg/`**；文档改动只限 `docs/api/`，不要顺手改未涉及的其他 path/schema 文件。
- **不要跑构建/测试来“验证文档”**：本仓库禁止测试，验证只靠文档解析、`$ref` 完整性脚本与 M.7 的源码比对脚本。
- **不要 `git commit`**：提交一律由用户执行，只报告改动与未提交状态；也不要建议用户如何去提交。

## Verification 完整清单

- 在仓库根跑 `python build/tmp/check_openapi.py`：输出 `total paths: N`（如 227 条或当前实际条数），`missing path refs` 与 `missing schema refs` 均为空列表；只有 `Test-Path` 为 False 时才按 V.1 从 `E:\Doodle_old\build\tmp` 重建后运行。
- 对每个改动过的 YAML（含 `openapi.yaml` 与新建 schema）逐个 `yaml.safe_load`，无 parse failure，报告 `YAML OK`。
- 按 V.3 断言分片结构：打印新字段/新 schema 所在位置的键清单与 `responses` 形状，确认与代码一致。
- `git status --porcelain -- docs/api`：只出现预期的 `M` / `??` 条目，报告里列出。
- 从 git 改动出发的任务：报告里有 `git diff --stat` 的增删行数、逐 hunk 的“语义 / 纯 clang-format”判定，以及每个语义改动对应的文档位置。
- 从行号出发的任务：报告里先写出「行号 → 类名 → 实际注册 URL（含 `reg_c` 所在文件行号）→ 对应分片 → 是否新增 `$ref`」的对照，再列字段/参数改动；代码与文档已一致时直接写“文档已与代码一致”，且不乱改文件。
- `grep` 新路由前缀与旧路由前缀：新 path 都有 `$ref` 且格式与相邻条目一致；旧前缀（如 `paths/api_canvas.yaml`）在 `openapi.yaml` 里已无引用。
- 字段级：`grep` 字段名，确认可写 schema 有属性、响应 schema 描述含该名、path 分片字段清单含该名，三处齐全。
- 共享形状的后端清单：`grep` 后端值（如 `kmt_image`、`apipy_image`）在 `TaskBackend.yaml`、`TransferStationTaskDataRequest.yaml` 与相关 path 分片里表述一致，`grep` “只有|仅” 已无残留旧说法。
- 枚举型新字段：`read` 改过的 schema 与分片，确认 `backend` 这类属性写的是 `$ref` 到枚举 schema（响应 `./TaskBackend.yaml`、分片 `../components/schemas/TaskBackend.yaml`），与 `Task.yaml` 既有写法一致；`read` 分片 `description` 确认写了“省略时默认 `seedance2`”一类语义，且该字段不在 `required` 列表里。
- 查询参数 / 枚举级：`read` 改过的分片，确认 `parameters` 里有 `name: backend`（及 `time_beg` / `time_end` 等）且 `schema.$ref` 指向枚举 schema；`read` 枚举 schema，确认新值在 `enum` 末尾、`description` 含其语义；`grep` 分片 `description`，确认过滤字段与“非法枚举值”清单都含新参数。
- 响应体改形 / 投影型响应：`read` 新建或改动的响应 schema，确认 `data.items.$ref` 或投影字段指向原有 schema、`count` / `sum` 的类型与可空性与代码一致，`description` 写明投影未返回的字段；`grep` 新 schema 文件名，确认至少一个分片引用它，且该分片不再指向裸 array。
- 多方法一致性：`read` 整个分片，确认 `get` 与 `post` 的 `responses.200.$ref` 都指向同一 `components/schemas/*.yaml`；`grep` 该 schema 文件名，确认没有别的分片还指向旧形状；`read` 聚合读模型 schema（如 `AiLightSessionDetail.yaml`），逐个比对字段名与类型，差异已修正或在报告里说明。
- 实现逻辑说明（F 类）：报告里有「口语 URL（如 `/iterate`）→ 真实注册 URL → 分片文件」对照及其 `.h` 注释行 / `.cpp` 实现行 / `reg_c` 行依据；`V.3` 输出两段 description 都非空且含新写小节关键字、两段 `responses.200.schema` 相同；`grep` 分片里 `$ref` 与改动前一致，`openapi.yaml` 未新增条目。
- Maya 插件文档（M 类，含新增章节）：verify 脚本真实输出里 [D] 文档断言与 [C] 源码断言全部 `OK`（同名章节任务 22 项、节点任务 14 项）；追加脚本第二次执行打印 `already present, skip` 且 `total lines` 不变；`has heading: True`；残留检索剩余命中逐条归为“正确新表述”或已修；表格行 `\|` 未破坏、正文/列表里的 `|value|` 未被误改；条目类表格用 `splitlines()` 计数并报出数字（如附录 870 条、通道 50 = 27 + 23）；`ls build/maya/_scan` 确认本次临时文件已清理、既有脚本未动；报告用表格按「位置 / 改动」列出每处同步点，明确区分“脚本匹配写错”与“文档与代码不一致”。
- 新建 Maya 文档：开头声明它是 Maya 节点文档、不并入 `openapi.yaml` 的 `paths`；属性长/短名与维度来自源码；内部 `[...](...)` 链接目标 `Test-Path` 全部存在；附录以 `## 附录 A` 锚点追加且重复执行不产生重复附录。
- 通道表 / 关节表：抽取脚本打印的条目数与分组数（如情绪 7、音素 16、semantic 23、共 50；关节 870）来自头文件，逐项比对输出“无缺失、索引顺序一致”。
- 组合 schema：`read` 新 schema，确认用 `allOf` 复用主 schema（如 `./Task.yaml`），外键 `description` 里写明的取值来源与实现（实际读过的 .cpp 文件与字段）一致。
- `read` 至少一个新分片，确认 `tags` / `summary` / `parameters`（含新增层级参数）/ `responses` 结构完整、YAML 缩进正确。
- 最终报告固定用表格收口（每行一个改动点，无改动也列一行说明），并附校验输出：

  | 代码位置（文件:行/函数） | 实际注册 URL / 文档锚点 | 生效文档（分片 / schema / md） | 是否新增 `$ref` | 说明 |
  | --- | --- | --- | --- | --- |
  | `entities.cpp:101-116`（`data_entities::put` 新增 `entity_episode_extend` 分支） | `PUT /api/data/entities/{id_}` | `paths/api_data_entities_{id}.yaml` | 否，路径已存在 | 请求体字段清单追加 `ji_du2` |
  | `sequences.cpp:18-60, 94-102, 186-189`（`sequences_with_tasks`） | `GET /api/data/sequences/with-tasks` | `paths/api_data_sequences_with-tasks.yaml` + 新建 `components/schemas/SequencesWithTasks.yaml` | 否，路径已存在 | 新建投影型响应 schema |
  | `DoodleLightingExecutor.cpp:636-677`（`ApplyCandidateToWorld`）+ `DoodleLightingOps.cpp` | `/api/doodle/ai/light/session/{session_id}/iteration`（`kitsu\ai_light.h:109` 注释口语写作 `/iterate`） | `paths/api_doodle_ai_light_session_{session_id}_iteration.yaml` 的 `get` / `post` description | 否，路径已存在 | 只补描述小节，`responses` 仍指 `AiLightIterationView` |
  | `export_xgen_abc.cpp` / `.h`（`measure_it`、参数解析）+ `maya_commands.md` 新增章节 | `docs/api/maya_commands.md` 第 260 行起的 `## \`doodle_xgen_abc_export\`` | `maya_commands.md` | — （非 OpenAPI） | 新增 110 行章节，verify 22 项全过 |
  | `face_map_data.h`（`k_channel_coef_pos` / `k_channel_coef_neg`）+ `dna_calib_node.cpp`（`l_channel_count * l_input_count * 2`） | `docs/api/maya_dna_calib_node.md` 第 5 属性表 / 第 12 节 | `maya_dna_calib_node.md`、`maya_commands.md` | — （非 OpenAPI） | 系数 11658 → 23316、正负分组与 `fmsv` 符号语义 |
  | `entities.cpp` / `sequences.cpp` 其余 diff | — | 无影响 | — | 纯 clang-format 重排（`update(...)` 换行、`json{...}` 块移位） |

  表格下方另列：`check_openapi.py` 的真实输出（total paths 与两个缺失列表）、`YAML OK`、verify 脚本输出、`git status --porcelain -- docs/api` 结果、临时脚本清理后的目录列表，以及“改动处于未提交状态”；若残留旧分片，明确列出“需手工 `git rm`”。
