---
name: ue-ubt-missing-module-diagnosis
description: 只读诊断 UnrealBuildTool 报错 "Could not find definition for module '<X>', (referenced via <Target> -> <Plugin>.Build.cs)"——在插件 Build.cs 中定位依赖声明行、读 Engine/Build/Build.version 锚定引擎版本、用 esearch 与 bash ls -d/find 多路交叉验证引擎 Source/Plugins 是否存在 <X>.Build.cs 或 <X>.uplugin（并正确处理 0 命中时的 scanComplete/skippedFiles）、用 ls -la/readlink 查 Engine/Plugins 下插件符号链接映射、用 git log/show 还原该依赖的引入/注释/恢复历史、检索源码实际使用点，最后给出根因与处置选项而不改动任何代码。
whenToUse: 当 UE 构建（Build.bat / UBT）报 "Could not find definition for module ..." 或“找不到模块定义”，用户要求只读定位原因、核实某个引擎模块是否存在定义、或判断该依赖能否从插件 Build.cs 移除时使用。
---

# 诊断 UBT 缺失模块定义（只读）

目标：给出一份有证据链的根因报告——引用位置、引擎版本、引擎侧不存在模块定义的多路证据、依赖历史、源码使用点——以及可选处置方向。

## 前置约束

- **全程只读**：不修改或新建任何 `Build.cs`、`.uplugin`、源码、配置，不 commit。处置方案只作为选项列出，由用户决定是否实施。
- `ops_bash` 在 Windows 上走 git-bash 路径写法：`E:\UnrealEngine` 写作 `/e/UnrealEngine`。
- 平台路径用定宽占位：`<引擎根>`（如 `E:/UnrealEngine`）、`<项目根>`（如 `E:/Doodle`）、`<插件目录>`（如 `E:/Doodle/unreal_plug/Doodle`）。

## Steps

1. **定位引用该模块的 Build.cs（不要相信旧路径）**
   用 esearch 在整个项目根按文件名找，而不是直接 `ops_glob` 某个猜的目录：
   ```
   esearch(pattern="DoodleEditor.Build.cs", path="<项目根>")
   ```
   返回里可能同时有当前副本与历史副本（如 `.../unreal_plug/Doodle/Source/...` 与 `E:\Doodle_old\script\uePlug\Doodle/...`）；插件目录可能已迁移（`script/uePlug` → `unreal_plug`），旧路径上 `ops_glob` 会直接 `error: NOT_FOUND`。以 `.uplugin` 所在目录和构建实际使用的路径为准。

2. **读出依赖声明行**
   ```
   ops_inspect_local_file(path="<插件目录>/Source/<PluginEditor>/<Plugin>Editor.Build.cs")
   ```
   记录 `PublicDependencyModuleNames` / `PrivateDependencyModuleNames` 中 `"<X>"` 条目的**文件路径与行号**（可用 `grep -n '"<X>"' <Build.cs>` 取得行号）。BUILD 报错中的 `referenced via <Target> -> <Plugin>.Build.cs` 就指向这里。

3. **锚定引擎版本**
   ```
   ops_inspect_local_file(path="<引擎根>/Engine/Build/Build.version")
   ```
   记录 MajorVersion.MinorVersion.PatchVersion（如 5.8.4）。若工作区存在引擎快照副本（如 `E:/UnrealEngine-snapshot`），一并核对它的 `Build.version`，避免把“快照里没有”当成“引擎里没有”。

4. **读插件描述符**
   `ops_inspect_local_file(path="<插件目录>/<Plugin>.uplugin")`：确认插件自身声明的 `EngineVersion`、模块列表，以及是否声明了对 `<X>` 的插件依赖。

5. **交叉验证引擎里是否存在该模块定义（至少三条独立路径）**
   - esearch 精确文件名：`esearch(pattern="<X>.Build.cs", path="<引擎根>")`、`esearch(pattern="<X>.uplugin", path="<引擎根>")`；再限定插件目录 `esearch(pattern="<X>", path="<引擎根>/Engine/Plugins", maxResults=100)` 与 `foldersOnly=true` 的 `esearch(pattern="<X>*", path="<引擎根>/Engine/Plugins", foldersOnly=true, maxResults=100)`。
   - bash 定向列目录（绕开文件数上限）：
     ```bash
     ls -d /e/UnrealEngine/Engine/Source/Editor/*Color* /e/UnrealEngine/Engine/Source/Runtime/*Color* /e/UnrealEngine/Engine/Plugins/*/*Color* 2>/dev/null
     ls /e/UnrealEngine/Engine/Plugins | head -40
     ```
     返回相邻的真实 color 相关插件（如 `Compositing/OpenColorIO`、`Editor/ColorGrading`、`Experimental/ColorCorrectRegions`）正好作为“引擎有其它 color 模块但没有 `<X>`”的对照证据。
   - bash 终结式 find + grep 插件声明：
     ```bash
     find /e/UnrealEngine/Engine/Source /e/UnrealEngine/Engine/Plugins \( -name 'ColorManagement.Build.cs' -o -name 'ColorManagement.uplugin' \) 2>/dev/null | head
     grep -rl '"ColorManagement"' /e/UnrealEngine/Engine/Plugins --include=*.uplugin 2>/dev/null | head
     ```
     无输出且 `[exit code: 0]` 才算否定证据。

6. **正确解读 0 命中（关键）**
   `ops_glob` / esearch 返回 `total: 0` 或 `changed=0` 时，先看诊断字段：`scanComplete`、`pageComplete`、`scannedFiles`、`skippedFiles`、`skipReasons`。证据中曾出现 `scanComplete=false; scannedFiles=10000; skippedFiles=10003; skipReasons={"excluded":2,"file-limit":1,"pattern":10000}`——此时 0 命中**不能**作为“不存在”的证据。只有 esearch 精确名检索为空 **且** `ls -d` 列目录为空 **且** `find` 无输出 **且** `.uplugin` 声明 grep 为空时，才断言“当前引擎版本中不存在 `<X>` 模块定义”。esearch 的宽泛词结果里混有 `ThirdParty/MaterialX` 等第三方同名文件（如 `PyColorManagement.cpp`），不要当作模块定义。

7. **解析插件符号链接映射**
   ```bash
   ls -la /e/UnrealEngine/Engine/Plugins/Doodle; readlink /e/UnrealEngine/Engine/Plugins/Doodle
   ```
   典型输出 `Engine/Plugins/Doodle -> E:\Doodle\unreal_plug\Doodle`：说明引擎构建时读的插件源码实际来自工程目录。把这条映射写进报告，才能把“插件 Build.cs 位置”与“引擎内插件位置”对上号。

8. **还原依赖历史（引入 / 注释 / 恢复）**
   ```bash
   cd /e/Doodle && git log --format='%h %ad %s' --date=short -- 'script/uePlug/Doodle/Source/DoodleEditor/DoodleEditor.Build.cs' | head -10
   git log --all --oneline -S ColorManagement -- '*DoodleEditor.Build.cs' | head
   git show <sha> --stat; git show <sha> -- '*DoodleEditor.Build.cs' | head -80
   ```
   注意插件目录迁移后旧路径不再被跟踪，用通配路径 `'*DoodleEditor.Build.cs'`（配 `--all`、`-S <X>`）跨路径查改。重点关注“注释 `<X>` 依赖”与“恢复 `<X>` 依赖”这一对提交，说明依赖是被有意加回还是历史遗留。

9. **找源码中的实际使用点**
   ```bash
   cd /e/Doodle/unreal_plug && grep -rn "ColorManagement" --include=*.cs --include=*.h --include=*.cpp --include=*.uplugin . | head -40
   grep -rn "ColorManagement" /e/Doodle/unreal_plug/Doodle/Source --include=*.h --include=*.cpp | head -20
   ```
   若只在 Build.cs 出现、没有任何 `#include` 或模块 API 调用，则“移除该依赖”是低风险选项，写进报告。

10. **禁止对巨型引擎仓库做递归 git 检索**
    不要在 `<引擎根>` 执行 `git log --all -S`、`git ls-tree -r --name-only HEAD | grep` 之类的全树扫描：会在 120000ms 后超时并被转为后台任务（`moved to background job ...`）。若发生，直接 `job_kill(job_id="<job id>", reason="No longer needed")` 取消，不要等待 `job_output`，改用第 5–8 步的定向枚举证据收束结论。

11. **输出结论报告（不改代码）**
    - 根因：`<Plugin>Editor.Build.cs` 第 N 行的 `"<X>"` 依赖，当前 `<版本>` 引擎中不存在对应模块定义。
    - 证据清单：Build.version 版本号；引擎 Source/Plugins 中 `ls -d` / `find` / esearch 的结果与 0 命中完整性说明；Engine/Plugins 符号链接映射；git 历史提交（注释/恢复依赖）；源码使用点检索结果。
    - 处置选项（只列不实施）：a) 移除或注释该依赖（若源码无使用点，并参考历史提交的注释写法）；b) 为该模块补写实现/恢复对应插件；c) 切换到确实包含该模块的引擎版本或分支。

## Pitfalls

- **在猜的旧路径上 `ops_glob` 得到 `NOT_FOUND`**：路径迁移后立即改用 esearch 按文件名定位。
- **把 0 命中当不存在**：`scanComplete=false` + `skippedFiles` 里的 `file-limit` 说明扫描被截断；必须用 `ls -d`/`find` 在更小范围复验。
- **只靠 esearch 宽词**：`ColorManagement` 在整盘会命中 `Doodle_old/external/USD/.../MaterialX` 的第三方 C++ 文件，与 UBT 模块定义无关。
- **忽略引擎快照副本**：同时查工作区内的引擎快照，避免结论被某一份副本误导。
- **对大引擎仓库跑递归 git 检索**：必超时且被后台化，浪费一轮；超时后 kill 掉即可。
- **用旧路径查 git 历史**：目录搬移后旧路径日志为空，用 `'*<PluginEditor>.Build.cs'` 通配 + `-S`。
- **顺手改代码**：本技能只读；修复动作留给用户确认后再执行。

## Verification

- 报错中的模块名与 Build.cs 中记录的行号、代码片段一致。
- 报告中出现了 `Engine/Build/Build.version` 的版本号，且结论明确写明“该版本下不存在 `<X>.Build.cs` / `<X>.uplugin`”。
- 否定结论有 ≥2 条独立证据（esearch 精确名、`ls -d` 目录枚举、`find`/grep 声明文件），并标注了 0 命中时扫描是否完整。
- 已给出 `Engine/Plugins` 下插件符号链接指向，以及依赖的 git 历史与源码使用点结论。
- `git status` 无改动：未创建/修改任何 Build.cs、.uplugin、源码或配置。
