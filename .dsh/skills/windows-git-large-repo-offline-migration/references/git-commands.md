# Git 命令参考（Git Bash / PowerShell 双写法）

## 预检

```bash
cd /e/UnrealEngine
GIT_NO_LAZY_FETCH=1 git config --get core.sparseCheckout      # true
GIT_NO_LAZY_FETCH=1 git rev-parse --abbrev-ref HEAD           # 5.8
GIT_NO_LAZY_FETCH=1 git rev-parse --is-shallow-repository     # true
GIT_NO_LAZY_FETCH=1 git count-objects -vH | grep -E 'in-pack|size-pack'

GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine.git branch         # * 5.7
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine.git tag | wc -l    # 266
```

## A 段：补全 + 关闭稀疏

```bash
# 顶层清单
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine ls-tree --name-only 5.8 | sort > tree_top.txt
ls -1 /e/UnrealEngine | grep -v '^\.git$' | sort > wt_top.txt
diff tree_top.txt wt_top.txt

# 单个目录规模 / 是否在树上
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine ls-tree --name-only $(git -C /e/UnrealEngine rev-parse 5.8:Samples) | wc -l
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine ls-tree --name-only $(git -C /e/UnrealEngine rev-parse 5.8:Engine/Content) 2>&1   # fatal: path ... does not exist

# 逐个补拉（后台 job + job_output(wait=true, timeout_ms=1800000)）
cd /e/UnrealEngine && git sparse-checkout add <dir>

# 清锁 + 关闭稀疏（后台）
cd /e/UnrealEngine && rm -f .git/index.lock .git/info/sparse-checkout.lock
git sparse-checkout disable; echo exit=$?
git config --get core.sparseCheckout        # false

# 双向 diff（后台）
GIT_NO_LAZY_FETCH=1 git ls-tree -r --name-only 5.8 > tree_files.txt
find . -path ./.git -prune -o -type f -print > wt_files.txt
wc -l tree_files.txt wt_files.txt           # 224010 / 224010
diff <(sed 's|\\|/|g' tree_files.txt | sort) <(sed 's|\\|/|g' wt_files.txt | sort); echo diff exit=$?
git status --short | head -5
```

## B 段：离线备份

```bash
# 裸库预检与清理
cd /e/UnrealEngine.git
rm -rf objects/tmp_objdir-incoming-*; rm -f objects/pack/tmp_pack_*
GIT_NO_LAZY_FETCH=1 git rev-parse --is-bare-repository
test -w objects/pack && echo writable

# 失败路径 A：push 被拒
cd /e/UnrealEngine && git push --progress E:/UnrealEngine.git 5.8:refs/heads/5.8
# -> ! [remote rejected] 5.8 -> 5.8 (shallow update not allowed)
# 临时放行（只解决分支，不解 tag 卡死）：
git -C /e/UnrealEngine.git config receive.shallowUpdate true

# 失败路径 B：tag 推送卡死（ps 里 pack-objects CPU 0.0）
# -> job_kill，随后 ls objects/pack/tmp_pack_* 应为空

# 正式路径：复制 pack（后台）
pwsh -NoProfile -ExecutionPolicy Bypass -File /e/Doodle/build/clone_ue_state/copy_packs.ps1

# 同步 refs（只增不删）
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine rev-parse 5.8
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine.git update-ref refs/heads/5.8 <sha>
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine rev-parse <tag>
GIT_NO_LAZY_FETCH=1 git -C /e/UnrealEngine.git update-ref refs/tags/<tag> <sha>

# 完整性（索引 blob 口径）
pwsh -NoProfile -ExecutionPolicy Bypass -File /e/Doodle/build/clone_ue_state/check_bare.ps1
# present=1636 missing=0

# 裸库概况
cd /e/UnrealEngine.git && du -sh .
GIT_NO_LAZY_FETCH=1 git branch; GIT_NO_LAZY_FETCH=1 git tag | wc -l
GIT_NO_LAZY_FETCH=1 git count-objects -vH | grep -E 'in-pack|size-pack'
GIT_NO_LAZY_FETCH=1 git fsck --full        # broken link 来自未下载历史 blob，需在报告说明

# 工作树快照（后台）
robocopy E:\UnrealEngine E:\UnrealEngine-snapshot /E /XD .git /NFL /NDL /NP
```

## 恢复

```powershell
# 方式一：直接使用快照（零网络）
Rename-Item E:\UnrealEngine-snapshot E:\UnrealEngine-new
# 方式二：从裸库克隆
git clone E:\UnrealEngine.git E:\UnrealEngine-new -b 5.8
```
