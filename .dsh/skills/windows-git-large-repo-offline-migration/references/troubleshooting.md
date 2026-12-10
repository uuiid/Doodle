# 故障对照表（来自真实执行）

| 现象 | 根因 | 处置 |
|---|---|---|
| `fatal: path 'Engine/Content' does not exist in '5.8'` | UE5 内容不在 Git 树（走 `Setup.bat` CDN） | 列入报告，不补拉 |
| `shallow update not allowed`（推 5.8） | 工作库 `--depth=1` 仅 1 个提交，裸库 5.7 有 35 万+ 提交（非浅） | `git -C <bare> config receive.shallowUpdate true` 临时放行，或改走复制对象库 + `update-ref` |
| `git push --tags` 20 分钟无进展，`pack-objects` CPU 0.0 | 266 个 tag 很多指向 4.x 老提交，部分克隆要按需拉取 | `job_kill` → 清 `tmp_pack_*`/`tmp_objdir-incoming-*` → 改用复制 pack + `update-ref` |
| `cp ... pack/*.pack ...` 报 `File name too long`，`cp_exit=1` | glob 展开 337 个 pack / 1011 个文件，参数超长 | 改 PowerShell `Copy-Item` 逐文件（copy_packs.ps1） |
| `ls-tree -r` 抽样 present 只有 56% / 75% | 全树含 LFS 指针与从未下载的历史 blob | 改用 `git ls-files -s` 索引 blob 抽样 → 1636/1636、missing=0 |
| `find`/`du` 统计 224010 文件超时 | 全树遍历慢 | 只做一次最终计数对比，进度看 `count-objects`/复制文件数/job 状态 |
| `git sparse-checkout disable` 失败 | 残留 `.git/index.lock` 或 `.git/info/sparse-checkout.lock` | disable 前 `rm -f` 两个锁 |
| `git status` 显示若干 ` M` 文件 | LFS 指针 / 换行差异 | 不算遗漏，双向 diff exit=0 才是口径 |
| 裸库旧分支消失风险 | `push --mirror`/`--prune`/`--force`/删 ref | 只用 `update-ref` 新增或前移，先记录 `branch` 与 `tag | wc -l` |
