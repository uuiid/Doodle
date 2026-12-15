---
name: dsh-skill-library-audit-merge-split
description: Read-only audit of a .dsh/skills library that inventories every skill's size, reads each SKILL.md in full, and checks name/directory mismatches, cross-references, dangling skill names, description/whenToUse length and stale facts, then reports a merge / split / delete / keep disposition table with per-row evidence; use when the user asks which skills can be merged, split, deleted or trimmed, or wants an audit of a skill directory without edits.
whenToUse: 用户说“检查这些技能、哪些可以合并/拆分/删除”“整理 .dsh/skills”“技能库审计/精简/去重”，或想在不改任何文件的前提下得到一份带证据的技能处置方案时使用。只要审计对象是技能库本身（SKILL.md 的组织与体量）就用本技能；审插件与 DSH 版本兼容用 dsh-plugin-version-compat-audit，改插件描述串用 dsh-plugin-tool-description-and-guidance，审生产数据与代码形状是否吻合用具体产品的审计技能。
---

# 技能库只读审计与合并/拆分/删除处置方案

对一组技能目录做**只读**审计：先量化体量，再逐篇精读，然后用检索核实交叉引用、失效技能名、触发词长度与外部事实，最后输出按「合并 / 拆分 / 删除 / 保留」分组、每行都带证据的处置表，等用户选定后再执行修改。

核心原则：**没有证据不下结论，没有读完全部文件不说“重复”，本轮一个文件都不改。**

## Steps

1. **定位技能库与清单**。用 glob（`pattern=["**/SKILL.md","**/skills/**"]`, `path=.dsh`, `kind=all`, `limit=200`）确认技能目录（通常是 `.dsh/skills`），并核对返回的 `scanComplete=true`。再列一次顶层结构（`ls -la <skills 目录>/`）确认没有非技能目录或残留文件混在技能目录里。
2. **单条命令做体量统计**（一次拿到全库规模，决定精读顺序）：
   ```bash
   cd <skills 目录> && for d in */; do n="${d%/}"; f="$d/SKILL.md"; if [ -f "$f" ]; then \
     lines=$(wc -l < "$f"); bytes=$(stat -c%s "$f"); \
     refs=$(find "$d" -type f ! -name SKILL.md | wc -l); \
     refbytes=$(find "$d" -type f ! -name SKILL.md -exec stat -c%s {} \; | awk '{s+=$1} END {print s+0}'); \
     printf "%-46s SKILL:%5s lines %7s B  refs:%3s %8s B\n" "$n" "$lines" "$bytes" "$refs" "$refbytes"; \
   fi; done
   ```
   把总数（技能数、SKILL.md 总行数、references 文件数、脚本数）写进结论开头的现状段。
3. **逐篇精读全部 SKILL.md**（不抽样）：用 `inspect_local_file` 带 `limit` 读取每个文件（如 `limit=220`），直到覆盖到文件末行；返回头里的 `Lines 1-N of N` 用来确认已读完整，未读完就继续读。读的时候同步记录：体量是否与职责不匹配、是否写死环境路径、是否描述了已完成的一次性迁移、是否与 AGENTS/文档内容重复、是否引用了别的技能或旧工具名。
4. **核对 frontmatter 的 name 与目录名是否一致**：
   ```bash
   cd <skills 目录> && for d in */; do n="${d%/}"; nm=$(grep -m1 '^name:' "$d/SKILL.md" | sed 's/^name: *//'); [ "$nm" != "$n" ] && echo "$n -> $nm"; done
   ```
   为空的输出本身就是一条“未发现不一致”的证据。
5. **统计交叉引用次数**：`grep -rn "<本库技能名前缀>[a-z-]*\|<其它库前缀>[a-z-]*"` 统计每个技能名在全库被提到的次数，输出形如 `3 doodle-test-js-contract-tests`。被多处引用是**不可删除**的关键判据；只有一处且就在它自己文件里出现的，属于自引用，不算外部依赖。
6. **统计 description / whenToUse 长度**：
   ```bash
   cd <skills 目录> && for d in */; do n="${d%/}"; \
     dl=$(grep -m1 '^description:' "$d/SKILL.md" | wc -c); \
     wl=$(grep -m1 '^whenToUse:' "$d/SKILL.md" | wc -c); \
     printf "%-46s desc=%5s  when=%5s\n" "$n" "$dl" "$wl"; done
   ```
   注意 `wc -c` 含换行符，报数时说明是“字节数（含行尾）”，不要和 `wc -m` 字符数混用。几百字节是常态；上千字节、整段堆“用例触发词清单”的描述就是拆分/改写的候选。
7. **查失效技能名**（引用了不存在的技能）：对精读时怀疑的名字逐个 `grep -rohn "<技能名>"`，并同时列出目录确认该技能不存在；命中只在引用方文件里出现一次，即为失效引用，必须在结论里给出 `文件:行号`。
8. **查过时工具名与陈旧表述**：用 `grep` 工具（不是 shell）检索“旧工具被替换”的痕迹，例如 `pattern=没有 `read`|read 工具|不可用|`read` 与 `write` 工具`，`path=<skills 目录>`，`glob=["**/SKILL.md"]`，`outputMode=content`，`limit=30`，逐条核对当前工具集是否还存在。
9. **核实被引用的事实与“内置能力”再下删除结论**：技能里写的仓库路径、文档规模、门户技能等，先验证存在性再判断可删：
   ```bash
   cd <仓库根> && ls -d <被引用的目录> 2>/dev/null && (find <目录> -name "*.yaml" | wc -l; git ls-files <目录> | wc -l)
   # 技能里提到的门户/内置技能名，逐个检查本库是否有同名目录
   for s in <名字列表>; do [ -d <skills 目录>/$s ] && echo "present: $s" || echo "absent: $s"; done
   ```
   若某技能只是复述由 DSH 内置或上游文档提供的能力，可作为“与内置重复”的删除候选；但**必须在证据里写明它引用的仓库侧内容确实存在**，避免把真依赖误判成可删。
10. **输出处置表**（只读，不动文件）。先写现状诊断表（问题 | 证据），再按四组给结论：**合并 / 拆分 / 删除 / 保留**，每条都要能追到 `文件:行号`、字节数或检索结果；保留项也写理由（被 N 处引用、职责唯一等）。开头明确声明本轮未修改任何技能文件，结尾列出待用户确认的可执行动作清单，等用户选定再动手。

## Pitfalls

- **不要抽样判断重复**：只看体量或标题就说“这两个可以合并”会把共享同一前缀但职责不同的技能并掉。必须读完所有 SKILL.md，再用交叉引用次数确认是否真的重叠。
- **不要再写一条 sed 管线**：Windows 环境下 `sed 's/.../.../; ...'` 会报 `sed: unknown flag in s command`，导致整条命令部分失败却仍打印半截结果。需要正文检索时直接用 `grep` 工具（`pattern` / `path` / `glob` / `outputMode` / `limit`），只做简单冒号截断时才用 `sed`。
- **shell 与 grep 工具混用时注意跳过原因**：grep 工具的 `skippedFiles` 多为 pattern 跳过，`matchedTotal` 才是真实命中数；报告里引用命中数要标注来源工具，避免把 shell 输出和工具输出当成同一口径。
- **描述过长本身不是删除理由**：上千字节的 description 是拆分/改写触发词的理由，不是合并技能的理由；两者要分开列。
- **失效引用 ≠ 可删技能**：引用不存在的技能名说明引用方过期或笔误，处置应是修正引用，而不是删掉引用方。
- **名字反映一次性迁移的技能**：名字里带已完成动作（如某个 flatten/迁移）的技能是“过时”候选，但仍要确认没有其他技能或文档依赖它再判删除。
- **写死环境的路径**：`node_modules`、固定构建输出目录、旧仓库盘符等硬编码属于“需改写为相对/可配置”，与是否合并无关，单独列条目。
- **只读**：全程不写、不移动、不删除任何技能文件；用户没选定前不要“顺手”改一行。

## Verification

- 技能数 = glob 与 `ls` 结果 = 逐篇精读过的文件数（例如 18 个目录就读 18 篇），每个文件都确认读到末行。
- 体量统计表覆盖全部技能，且汇总行与逐行相加一致。
- name/目录一致性检查有输出（为空也要写明“无不一致”作为证据）。
- 每条失效引用都带 `文件:行号`，且已确认该技能名在目录中不存在。
- 每条“可删除”结论都附有：被引用次数、引用的仓库事实已核实的记录。
- 结论中出现合并/拆分/删除/保留四组，且每条都有证据字段。
- 明确声明本轮未修改任何文件，并给出待确认的执行清单。
