# M 节详解：docs/api 下的 Maya 插件 MD 文档同步 / 新建

适用范围：`docs/api/maya_*.md`（如 `maya_dna_calib_node.md`、`maya_commands.md`、`maya_face_map_node.md`）。这些是给人读的接口文档，**不进 `openapi.yaml` 的 `paths:`**；`paths` 的键必须是以 `/` 开头的 URL 路径。

## M.1 同步已有文档：先定位再动手

1. **多文件一次定位**（PowerShell 下用 `Select-String`，一条命令扫多个文档）：
   ```powershell
   Set-Location "E:/Doodle"; Select-String -Path "docs/api/maya_dna_calib_node.md","docs/api/maya_commands.md" -Pattern "11658|k_channel_coef|k_channel_available|单通道|最小二乘|负" | Select-Object LineNumber,Filename,Line
   ```
   把命令成功与否看仔细：本工作区里 `Set-Location "E:/Doodle";` 后跟 `Select-String -Path <绝对路径>` 正常返回表格；命中为 0 时先换 pattern 再判断“文档没有该说法”。
2. **按命中行逐处 `read`**（带 `offset` / `limit` 读窗口，不要整篇读）：确认这一段属于“属性表行”“原理小节”“步骤清单”还是“失败表”，在报告里记下「节号 / 行号 → 要改什么」。
3. **逐处 `edit`** 或统一走 M.2 的补丁脚本：`edit` 适合 1–2 处精确替换；同一文件多处（尤其表格行、公式段、编号步骤）改成一段整体重写时用脚本更稳；**要追加一整段新章节**时走 M.3。
4. 全部改完进入 M.5 残留复查、M.6 转义复查、M.7 verify 脚本。

## M.2 写补丁脚本（pwsh 不支持 here-doc，Markdown 也不用 apply_patch）

1. **不要在 pwsh 里用 here-doc 喂 python**：`python - <<'PYEOF' … PYEOF` 在 PowerShell 下直接 `ParserError: 重定向运算符后缺少文件规范`（evidence 步骤 10）。不要换 `bash -lc`、不要改写引号后再试。
2. **不要用 `apply_patch` 给 Markdown 增段**：补丁正文里常含 `+` 前缀的行（Markdown 列表、代码块、`++` 之类），会被当成 diff 增行而解析失败：`Invalid patch at line 67: Expected a context (' '), added ('+'), removed ('-') line, or '@@'`（evidence 步骤 18 / 144）。小范围精确改动用 `edit`；整段新增走 M.3。
3. **改用 `write` 落临时脚本**（目录固定为 `E:\Doodle\build\maya\_scan\`，与 evidence 一致）：每个补丁一个文件，如 `build/maya/_scan/_doc_patch.py`（节点文档）、`_doc_patch2.py`（命令文档）。脚本用 `pathlib.Path(r"E:\Doodle\docs\api\maya_dna_calib_node.md")` 绝对路径 + `read_text(encoding="utf-8")`，用逐条 `s.replace(旧串, 新串)` 改，末尾 `p.write_text(s, encoding="utf-8")` 并 `print("done")`。
4. **`replace` 的旧串必须是刚从文档里读到的原文**（含表格 `|` 分隔符与反引号），不要凭记忆重写；旧串匹配不到时脚本不会报错，会让“done”变成假成功——见 M.5 用残留检查兜底。
5. 换行符：`read_text` / `write_text` 默认按平台换行处理，改完若出现整篇 CRLF/LF 翻转，先 `read` 一篇未改文件核对，再决定是否给 `read_text` 加 `newline=""`。
6. **执行**：
   ```powershell
   Set-Location "E:/Doodle/build/maya/_scan"; python _doc_patch.py
   ```
   期望输出 `done`。每个脚本只负责一个文档，改完立刻跑该文档的残留检查再写下一个。

## M.3 新增章节的落地：临时 md + python 幂等追加

适用于“文档里原本没有这条命令的章节，需要追加一节”的情况（evidence 步骤 19–24 / 145–150）。

1. **先确认原文件尾换行**，否则追加内容会与最后一行粘连：
   ```powershell
   Set-Location "E:/Doodle"; tail -c 120 docs/api/maya_commands.md | od -c | tail -5
   ```
   看到结尾是 `\n` 才继续；不是就先用补丁脚本补一个换行。
2. **用 `write` 把整段章节写到临时 md**：`build/maya/_scan/<name>_section.md`，内容含分隔线 `---`、`## \`<命令名>\`` 标题与各小节（`### 用途` / `### 参数` / `### 返回值` / `### 失败` / `### 调用示例` / `### 备注`，有算法时加 `### …计算规则`）。章节内容必须来自源码（`grep` 命令注册、`read` 参数解析与返回值构造的实现），不凭命令名猜语义。
3. **用 `write` 落追加脚本**，逻辑固定为：
   ```python
   from pathlib import Path
   doc = Path(r"E:\Doodle\docs\api\maya_commands.md")
   sec = Path(r"E:\Doodle\build\maya\_scan\xgen_abc_export_section.md")
   text = doc.read_text(encoding="utf-8")
   title = "## `doodle_xgen_abc_export`"
   if title in text:
       print("already present, skip")
   else:
       text = text.rstrip() + "\n\n" + sec.read_text(encoding="utf-8").strip() + "\n"
       doc.write_text(text, encoding="utf-8")
       print("appended")
   print("has heading:", title in doc.read_text(encoding="utf-8"))
   print("total lines:", len(doc.read_text(encoding="utf-8").splitlines()))
   ```
   要点：**先判标题是否已存在，存在则 `already present, skip` 直接退出**（幂等，重复执行不产生重复章节）；否则 `rstrip()` 原文后拼 `\n\n` + 新章节 + 结尾换行；打印落地证据（`appended` / `has heading` / `total lines`）。
4. **执行并核对**：`cd "E:/Doodle/build/maya/_scan" && python _doc_patch_xgen.py`，输出应形如 `appended` / `has heading: True` / `total lines: 365`；再手工跑一次确认变成 `already present, skip` 且行数不变。
5. **章节结构复核**：`grep -n "^## \|^### " docs/api/maya_commands.md | tail -12` 确认标题层级与既有命令节一致（`##` 命令、`###` 子节），`awk 'NR>=<起> && NR<=<止>'` 看一眼边界没有断行。
6. 文档开头的“这些命令不是 HTTP 接口、不并入 `openapi.yaml` 的 `paths`”声明保持不动；新章节不重复声明，也不往 `paths` 加键。

## M.4 文档里要改的内容（Maya 节点 / 命令类）

1. **属性表行**：`| 长属性名 | 短名 | 类型 | 方向 | 说明 |`。维度/数量改了（如系数矩阵从 `11658` 个改成 `23316` 个）必须同时改数字**和**说明里的分组语义（如“正向 11658 + 负向 11658”），不能只换数字。
2. **原理 / 公式小节**：写清系数怎么用、正负是否对应两套系数、是否镜像。凡涉及正负、分组、写入区间的，必须和源码里的常量与区间逐字对得上。
3. **步骤清单**：步骤数变了（如 5 步 → 6 步：按符号分组 → 组内最小二乘 → 写入 `[0..11657]` / `[11658..23315]`）要整段重写并保持编号连续。
4. **失败表 / 边界小节**：失败消息文案、越界判定区间、删除/清理范围（如 `removeMultiInstance` 范围 23316）都要与代码一致。
5. **命令参数表**（`maya_commands.md`）：每个标志的长/短名、类型、默认值、是否必填，以及标志值语义（如 `fmsv` 的“符号决定写入哪一组系数”）；命令帮助文本与表必须一致。
6. **附录 / 表锚点**：锚点统一写成 `## 附录 A`（或已有编号），重复执行脚本时先判断锚点是否已存在再追加，保证不产生重复附录。

## M.5 残留复查（改完必做）

1. 补丁脚本跑完后，用 `Select-String` 复查旧值残留，一次扫全部改动文档：
   ```powershell
   Set-Location "E:/Doodle"; Select-String -Path "docs/api/maya_commands.md","docs/api/maya_dna_calib_node.md" -Pattern "11658" | Select-Object LineNumber,Filename,Line
   ```
   同时查占位符：`grep -n "待定\|TODO\|<类名>\|需反查" docs/api/maya_commands.md`（空输出 = 无占位符）。
2. **逐条判定剩余命中**：属于“正确的新表述”（如 `face_map_coef[0..11657]`、`face_map_coef[11658..23315]` 这类区间边界写法）就保留，并在报告里说明为什么保留；属于漏改就回到 M.1 补。
3. 旧常量的另一种残留形态是“旧名字还在头顶解释里”（如 `k_channel_coef` 被拆成 `k_channel_coef_pos` / `k_channel_coef_neg` 后，原文里的 `k_channel_coef{` 就应清零）。这类用 M.7 verify 脚本的头文件断言一次性覆盖。

## M.6 Markdown 表格转义复查（只在表格行内判定）

1. **表格内**的 `|` 必须写成 `\|`（`gui[i] / \|value\|` 这类写法只在表格单元格里成立）；**正文段落与列表里**的 `|value|`（如“命令按 `gui / |value|` 反解系数”）是正常的数学写法，**不需要也不能转义**。补丁脚本里写 `replace` 字符串时容易把 `\|` 写成 `|`，把整行表格打断。
2. 复查命令：
   ```powershell
   Set-Location "E:/Doodle"; Select-String -Path "docs/api/maya_commands.md" -Pattern "value\|" | Select-Object LineNumber,Line
   ```
   逐个看命中行**行首是否为 `|`**：在表格里就必须是 `\|`，在正文/列表里就应保持 `|`，不能盲改（evidence 步骤 29–30：命中的两处 `|value|` 一处在正文、一处在列表，都是正确保留项）。
3. 再抽查失败表那几行（`-Pattern "超出|反解为"`），确认 `gui[i] / \|value\|` 这类单元格没被破坏。

## M.7 verify 脚本：把文档断言逐条对到源码

1. **落到 `E:\Doodle\build\maya\_scan\verify_doc_<主题>.py`**（写死绝对路径：文档、对应的 `.cpp` 与 `.h`；例如 `docs/api/maya_commands.md`、`src/maya_plug_mll/comm/export_xgen_abc.cpp` / `.h`；节点类任务则是 `docs/api/maya_dna_calib_node.md`、`src/maya_plug/data/face_map_data.h`、`src/maya_plug/node/dna_calib_node.cpp` 与 fit 实现文件）。
2. 脚本结构：`doc = Path(...).read_text(encoding="utf-8")`、`src = ...`、`hdr = ...`，每个断言写成一个 `check(编号, 名称, 条件, 依据)`，命中打印 `print("OK  ", 编号, 名称)`，不命中打印 `FAIL` 并计入失败数，末尾汇总。
3. 断言分两组，都要打印 `OK` / `FAIL` 与所在文件：
   - **[D] 文档组**：章节存在（`## \`<命令名>\``）、开头声明非 OpenAPI（不是 HTTP 接口、不并入 `paths`）、参数长短标志行（`-rs` / `-ml` 成对出现、类型与默认值）、返回值成对形状（如 `MStringArray` 成对排列）、算法要点关键字（重采样、跳过首尾隐藏 CV、多 patch 取最长等，只写源码里有的）、表格行里 `\|` 转义仍在。
   - **[C] 源码组**：头文件里有新常量（`k_channel_coef_pos` / `k_channel_coef_neg` / `available_pos/neg`），头文件里**已无**旧常量（`k_channel_coef{`），节点实现里系数句柄判定写成 `l_channel_count * l_input_count * 2`，`n_in` / `n_ch` 等维度常量与文档声明一致。
4. **执行**：`cd "E:/Doodle/build/maya/_scan" && python verify_doc_xgen.py`，输出形如：
   ```
   OK   D1 章节存在  [heading]
   OK   D2 声明非 OpenAPI  [intro note]
   OK   D3 参数表 rs  [param row rs]
   OK   D4 参数表 ml  [param row ml]
   OK   D5 返回值成对  [result shape]
   ...
   22 PASS / 0 FAIL
   ```
   把真实输出（全部 `OK` 行或 PASS/FAIL 汇总）贴进报告，不许写“假设脚本可用”。
5. **首次失败先怀疑脚本自己的匹配串，不要直接改文档数字**：evidence 里一条 `[C]` 断言失败，实际是检查脚本用了 `k_input_count`，而源码写的是局部变量 `l_input_count`（evidence 步骤 23–25）。重读源码确认后改脚本匹配串，得到“14 项全部实际通过”。
6. 判定口径固定两类：**「脚本匹配写错」**（改脚本）与**「文档与代码不符」**（改文档）；报告里每条失败都要归到其中一类，不能含糊。
7. 涉及维度提取时**用 `splitlines` 数条目**，不要依赖 `wc -l`（末行无换行时 `wc -l` 会少算 1）。

## M.8 新建 Maya 插件文档（docs/api 下的独立 md）

1. **落点先说清**：文档写进 `docs/api/maya_<节点或命令>.md`，开头一段明确说明“这是 Maya 节点/插件命令文档，不是 HTTP 路由，不并入 `openapi.yaml` 的 `paths`”。
2. **风格对齐同目录**：`read` 一篇既有 `maya_*.md`（如 `maya_commands.md`）确认章节层级、表格列（长名/短名/类型/说明）与措辞风格，新文档照此排版。
3. **属性长名/短名、维度、通道表全部来自源码**：`read` 节点实现（`src/maya_plug/node/<node>.cpp`）与数据头（`src/maya_plug/data/<x>.h`），不凭命名猜；表格逐行照源码属性注册与常量数组填写。
4. **内部链接必须指向真实存在的文件**：写完 `Test-Path` 或 `Select-String` 核对每个 `[...](...)` 目标（如 `openapi.yaml`、`maya_commands.md`）确实在 `docs/api` 下。
5. 写完进入 M.5 残留、M.6 转义（若新增表格）、M.7 verify 三连。

## M.9 非 HTTP 的 Maya 命令该写到哪里

1. 先判定：命令走 `MPxCommand` 注册、从共享内存读端口，就不是 HTTP 路由，**不能往 `openapi.yaml` 的 `paths:` 里塞**（键必须是 `/` 开头的 URL）。
2. 给出 2 个落点并把选择权交回用户：① 主文件里加扩展字段/章节；② 在 `docs/api` 下新建独立 md。两者都要说明“不并入 `paths`”。
3. 选定后按 M.8 落地；正文覆盖命令注册机制、参数/返回值（如每实例 3 项 `pid` / `port` / `exe_path`）与失败语义。

## M.10 通道表 / 常量表与头文件逐项机器比对

1. 从数据头（如 `src/maya_plug/data/face_map_data.h` 的 `k_channel_names`）用脚本提取名字与索引，**情绪 7 个、音素 16 个、semantic 共 23 个（索引 0–22）** 这类数字只能是提取结果，不能是估计值。
2. 脚本把文档里的通道表与头文件数组逐项比对，输出“无缺失、索引顺序一致”；不一致时先按 M.7 第 5 条排查脚本正则/切割方式，再改文档。
3. 通道表规模（如 50 = 27 实机 + 23 语义）在文档里写明分组归属。

## M.11 数值/符号类改动自查

1. 文档自查发现数值可能写错时（如系数个数、通道数），**回头读源码再下结论**，不要直接改文档数字。
2. `grep` / `read` 常量定义处（如 `face_map_data.h` 的 `k_channel_coef_pos` / `k_channel_coef_neg`）确认实际维度，再决定改文档还是改脚本断言。

## M.12 命名规则类文档（自动命名、序号不复用）

1. 文档里写自动命名规则时，必须写明生成规则、改名入口（如 PATCH 改名）与序号复用策略，全部来自代码。
2. 删除 / 边界情形（如删掉唯一最大序号后回到 `录屏_1`）要作为独立小节写清；对应 OpenAPI 分片（如 `FaceCaptureRecordingSummary.yaml`、详情分片、上传分片、转码分片）要同步写 `name` 字段，转码命令里含 `name` 也要写出。

## M.13 收尾：清理本次临时脚本，既有脚本保持不动

1. 只删本次生成的临时文件：`cd "E:/Doodle/build/maya/_scan" && rm -f _doc_patch_xgen.py verify_doc_xgen.py xgen_abc_export_section.md`，然后 `ls *.py *.md | head` 确认目录里只剩既有文件（evidence 步骤 33）。
2. `build/maya/_scan` 下早于本次任务的 `_doc_patch.py`、`_doc_patch2.py`、`appendix_a.md`、`bench_*.py`、`build_scene*.py`、`build_joint_mapping.py`、`build_link_map.py` 等**是既有文件，保持不动**（evidence 步骤 34），报告里明确写“这些是之前任务留下的，不是本次产生”。
3. 目录里若有与本次同名但更早的脚本，不要顺带删除；只清理本次 `write` 出来的路径。
