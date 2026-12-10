# 交付报告模板

```
## 最终结果

### 1. 裸库 E:\UnrealEngine.git
| 项 | 值 |
|---|---|
| 体积 | 3.7G |
| 分支 | 5.7（原有，保留）+ 5.8 |
| tag | 266 个 |
| 对象 | in-pack 10516687，size-pack 3.55 GiB |
| 已检出文件的对象 | 抽样 1636/1636 全在（missing=0） |
| 5.8 前 200 个对象 | 200/200 |
| fsck | 无损坏；broken link 仅来自未下载的历史 blob，不影响 5.8 工作树 |

### 2. 工作树快照 E:\UnrealEngine-snapshot
| 项 | 值 |
|---|---|
| 体积 | 3.3G |
| 文件数 | 224010 / 224010，0 失败 |
| 顶层 | Engine / Samples / Templates + 全部脚本与说明 |
| 不含 | .git（纯工作文件） |

### 3. 迁移校验（A 段）
- core.sparseCheckout=false
- 树上文件 224010 vs 工作区 224010，diff exit=0
- Engine/Content 不在 Git 树，需 Setup.bat 走 CDN

### 恢复方式
- 方式一：Rename-Item E:\UnrealEngine-snapshot E:\UnrealEngine-new（零网络，直接编译）
- 方式二：git clone E:\UnrealEngine.git E:\UnrealEngine-new -b 5.8

### 局限
- 裸库只覆盖 5.8 分支历史与已检出文件的 blob；checkout 其他历史版本仍可能按需联网拉取
```

报告要求：分支/tag 计数、`count-objects` 数字、blob 抽样 present/missing、快照文件数、`diff exit`、是否用网；任何被保留的旧 ref 必须点名。
