---
name: windows-git-large-repo-offline-migration
description: Migrates a Windows large-repo Git checkout (UE5-style shallow/partial clone) to a full worktree with sparse-checkout disabled, and backs it up offline into a bare repo plus worktree snapshot by copying pack files and syncing refs with update-ref instead of git push, verifying with index-blob sampling; use when asked to 补拉剩余目录、关闭稀疏检出、校验工作区与分支树一致, or to back up a repo to E:\<name>.git so later worktree creation or compilation needs no network download.
whenToUse: Trigger on requests like "把剩下没检出的目录全部拉下来并关闭稀疏检出", "确认工作区和 5.8 分支的树一一对应", "把 E:\UnrealEngine 备份到 E:\UnrealEngine.git 以后不用再联网下载", "现有裸库里的旧分支不能丢", or any Git operation on a Windows drive that hits `shallow update not allowed`, `File name too long` from cp globs, or a pack-objects push that hangs on tag push.
version: 1.0.0
user-invocable: true
---

# Windows 大仓库 Git 离线迁移与备份（UE5 稀疏/浅克隆）

两段流水线，可单独或连续执行：**A. 补全工作树并关闭稀疏检出**，**B. 把工作库离线备份成裸库 + 工作树快照**。

核心结论（来自实战）：

- 浅克隆（`--depth=1`）直接 `git push` 到非浅裸库会被拒：`shallow update not allowed`。
- 推 tag 在部分克隆上会卡死：`pack-objects` CPU 0.0、等待 `receive-pack`，因为老 tag 的对象不在浅历史里，触发按需拉取。此时要 `job_kill`，**改走复制对象库 + `update-ref`**。
- 裸库里的完整性**必须用 `git ls-files -s` 索引 blob 抽样 + `cat-file --batch-check`**；用 `git ls-tree -r` 全树抽样会得到 56%/75% 假缺失（LFS 指针、未下载的历史 blob）。
- `cp *.pack *.idx *.rev`（337 个 pack、1011 个文件）会报 `File name too long`，改用 PowerShell `Copy-Item` 逐文件。
- 所有大操作都以后台 job 运行 + `job_output(wait=true)` 等待；进度用 `count-objects`/文件计数，**不要**用 `find`/`du` 全树遍历轮询（224010 文件会超时）。

可复用脚本：[scripts/copy_packs.ps1](scripts/copy_packs.ps1)、[scripts/check_bare.ps1](scripts/check_bare.ps1)、[scripts/sync_refs.ps1](scripts/sync_refs.ps1)。命令参考与完整产物核对见 [references/git-commands.md](references/git-commands.md)，故障对照见 [references/troubleshooting.md](references/troubleshooting.md)，交付报告格式见 [references/report-template.md](references/report-template.md)。

## Steps

### A. 补全工作树并关闭稀疏检出

1. **预检（Git Bash）**，把状态写进 `build/clone_ue_state/`：
   ```bash
   cd /e/UnrealEngine
   git config --get core.sparseCheckout; git rev-parse --abbrev-ref HEAD; git rev-parse --short HEAD
   git rev-parse --is-shallow-repository; git count-objects -vH | grep -E 'in-pack|size-pack'
   ```
   预期：`true` / `5.8` / `true`（浅）/ 约 337 个 pack。用 `GIT_NO_LAZY_FETCH=1` 前缀避免只读命令触发按需拉取。
2. **看点：记录裸库原有 ref（若后面要做 B 段必须先做）**：`GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine.git branch`（预期 `* 5.7`）与 `git -C /e/UnrealEngine.git tag | wc -l`（预期 266）。这些旧 ref 只增不删。
3. **顶层差异清单**：
   ```bash
   mkdir -p /e/Doodle/build/clone_ue_state && cd /e/Doodle/build/clone_ue_state
   GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine ls-tree --name-only 5.8 | sort > tree_top.txt
   ls -1 /e/UnrealEngine | sort > wt_top.txt   # 排除 .git
   diff tree_top.txt wt_top.txt
   ```
   `diff` 左侧独有 = 树上存在但工作区缺的目录。
4. **逐个判规模**：`GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine ls-tree --name-only $(git -C /e/UnrealEngine rev-parse 5.8:<dir>) | wc -l`。返回 `fatal: path '<dir>' does not exist in '5.8'` 说明 Git 根本不提供该目录（UE5 的 `Engine/Content` 由 `Setup.bat` 从 CDN 下载，`Samples` 下的 `Games/StarterContent` 在树上），**报告即可，不要当遗漏去补**。
5. **逐个补拉**：对剩余每个真实缺失目录，一个目录一个后台 job：
   ```bash
   cd /e/UnrealEngine && git sparse-checkout add <dir>
   ```
   以 `run_in_background=true` 运行，然后 `job_output(job_id, timeout_ms=1800000, wait=true)`；全部 `exit=0` 再继续。
6. **清锁并关闭稀疏（后台）**：
   ```bash
   cd /e/UnrealEngine
   rm -f .git/index.lock .git/info/sparse-checkout.lock
   git sparse-checkout disable; echo exit=$?
   git config --get core.sparseCheckout   # 期望 false
   ```
   同样后台运行 + `job_output` 等待；成功后顶层应出现 `Engine`/`Samples`/`Templates`。
7. **双向 diff 校验（后台）**：
   ```bash
   cd /e/UnrealEngine
   GIT_NO_LAZY_FETCH=1 git ls-tree -r --name-only 5.8 > /e/Doodle/build/clone_ue_state/tree_files.txt
   find . -path ./.git -prune -o -type f -print > /e/Doodle/build/clone_ue_state/wt_files.txt
   wc -l tree_files.txt wt_files.txt        # 期望 224010 / 224010
   cd /e/Doodle && diff <(sed 's|\\|/|g' build/clone_ue_state/tree_files.txt | sort) \
                       <(sed 's|\\|/|g' build/clone_ue_state/wt_files.txt | sort) | head -10; echo "diff exit=$?"
   ```
   以 `diff exit=0` + 计数相等作为“无遗漏”结论；再用 `git status --short | head -5` 记录本地修改（LFS 指针文件等常显示为 ` M`，属于正常，不算遗漏）。

### B. 离线备份：裸库（复制 pack + 同步 refs）

8. **裸库预检与清理**：
   ```bash
   cd /e/UnrealEngine.git
   rm -rf objects/tmp_objdir-incoming-*; rm -f objects/pack/tmp_pack_*   # 上次失败 push 的残留
   git rev-parse --is-bare-repository; git branch; git tag | wc -l
   test -w objects/pack && echo writable
   ```
   若存在 `pack-objects`/`push`/`receive-pack` 残留进程，先 `job_kill` 并确认进程消失再复制。
9. **明确不要走 `git push`**：工作库 `5.8` 只有 1 个提交（`--depth=1`），裸库 `5.7` 有 35 万+ 提交 → `push` 报 `shallow update not allowed`；即使临时 `git config receive.shallowUpdate true` 让 5.8 推成功，`git push --tags` 仍会卡死（见下步）。改用第 10–11 步。
10. **复制对象库（后台）**：用 [scripts/copy_packs.ps1](scripts/copy_packs.ps1)（`Get-ChildItem -File` 过滤 `.pack/.idx/.rev`，`Copy-Item -Force` 逐文件，每 50 个打进度）：
    ```bash
    pwsh -NoProfile -ExecutionPolicy Bypass -File /e/Doodle/build/clone_ue_state/copy_packs.ps1
    ```
    `run_in_background=true`，再 `job_output(job_id, timeout_ms=1800000, wait=true)`。**不要**用 `cp /e/UnrealEngine/.git/objects/pack/*.pack ... *.rev`——glob 展开 1011 个文件会报 `File name too long`。
11. **同步 refs（只增不删）**：用 [scripts/sync_refs.ps1](scripts/sync_refs.ps1)：对每个本地分支 `git -C E:\UnrealEngine rev-parse <ref>` → `git -C E:\UnrealEngine.git update-ref refs/heads/<b> <sha>`，对全部 tag → `update-ref refs/tags/<t> <sha>`。绝不 `--mirror`/`--prune`/`--force`/`tag -d`，裸库原有 `5.7` 与原有 tag 必须保留。
12. **裸库完整性校验（关键）**：用 [scripts/check_bare.ps1](scripts/check_bare.ps1)：从 `git -C E:\UnrealEngine ls-files -s` 取已检出文件的 blob hash，抽样约 1600 个，在裸库执行 `git cat-file --batch-check` 统计 `present`/`missing`，要求 `missing=0`（实战 1636/1636）。另跑 `git -C E:\UnrealEngine.git ls-tree -r 5.8 | head -200` 前 200 个对象存在性（200/200）。**不要**用 `ls-tree -r` 全树抽样判定缺失。
13. **工作树快照（后台）**：`E:\UnrealEngine-snapshot`，不含 `.git`，约 224010 文件 / 3.3G；用 `robocopy` 或 PowerShell 复制并核对文件数 `224010 / 224010`、`0 失败`。
14. **汇总报告**：按 [references/report-template.md](references/report-template.md) 输出裸库分支（`5.7`+`5.8`）、tag 数（266）、`count-objects -vH` 的 in-pack/size-pack、blob 抽样 `missing=0`、快照文件数，以及两种恢复方式（直接用快照 / `git clone E:\UnrealEngine.git <目标>`）。

## Pitfalls

- **`shallow update not allowed`**：浅工作库推非浅裸库被拒。要么临时 `git -C <bare> config receive.shallowUpdate true`（只解决分支推送），要么直接走复制对象库方案；最终备份一律用后者。
- **推 tag 卡死**：`git push --tags` 时 `pack-objects` CPU 0.0 长时间无进展（老 tag 指向 4.x 提交，部分克隆要去远端按需拉取）。先 `job_kill`，`ls objects/pack/tmp_pack_*` 与 `objects/tmp_objdir-incoming-*` 清零后再改道。
- **`cp` glob → `File name too long`**：1011 个文件的参数展开超限，退出码 1 但 job 仍显示 completed，必须看 `cp_exit`。改用 PowerShell 逐文件 `Copy-Item`。
- **用 `ls-tree` 全树抽样得假缺失（只有 56%/75%）**：全树包含 LFS 指针路径与从未下载的历史 blob。完整性口径是“已检出文件的 blob 在裸库中存在”，用 `git ls-files -s`。
- **`find`/`du` 轮询进度会超时**：224010 文件的遍历很慢；只做一次最终计数对比，进度靠 `count-objects`、复制文件数、job 状态。
- **`Engine/Content` 不是遗漏**：`git ls-tree 5.8:Engine/Content` 返回 `path does not exist`，UE5 内容需 `Setup.bat` 走 CDN；把它列进报告而不是当差距补拉。
- **锁文件**：`git sparse-checkout disable` 前先 `rm -f .git/index.lock .git/info/sparse-checkout.lock`，否则中途被杀留下的锁会让 disable 失败。
- **破坏现有裸库**：任何 `--mirror`/`--prune`/`--force`/删除 ref 都会丢 `5.7` 旧分支；refs 同步只允许新增。
- **路径混用**：Git Bash 用 `/e/UnrealEngine`，`update-ref`/`cat-file` 用 `git -C E:\UnrealEngine.git`，别在 PowerShell 脚本里混用两者导致找不到仓库。
- **只读沙箱**：若当前会话无法写入 `E:\`，不要反复重试或申请提权；给出一到第 14 步的完整命令序列交由有写权限的会话执行。

## Verification

- A 段：`git config --get core.sparseCheckout` 为 `false`；`tree_files.txt` 与 `wt_files.txt` 均 224010 行且 `diff exit=0`；顶层含 `Engine`/`Samples`/`Templates`。
- B 段：`git -C E:\UnrealEngine.git branch` 同时列出 `5.7` 与 `5.8`；`git tag | wc -l` = 266（≥ 原值）；`git count-objects -vH` 有 in-pack 与 size-pack；`check_bare.ps1` 输出 `missing=0`（如 1636/1636）；`git fsck --full` 的 broken link 仅可能来自未下载的历史 blob，需在报告中说明其不影响 5.8 工作树。
- 快照：文件数相等、0 失败、不含 `.git`，可直接重命名后编译。
