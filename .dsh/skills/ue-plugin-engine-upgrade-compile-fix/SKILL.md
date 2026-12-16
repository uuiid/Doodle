---
name: ue-plugin-engine-upgrade-compile-fix
description: 在 Doodle 仓库修复 UE 引擎版本升级（如 5.7 迁到 5.8）后 UE 插件的 C++ 编译错误——先跑 ue_build 编译 E:\Doodle\build\ue_main\ue_main.uproject、从 UnrealBuildTool 日志抽 error 行与 文件:行号，逐条到引擎源码 E:\UnrealEngine\Engine 下核实新 API 签名和头文件真实位置，再 apply_patch 改插件侧代码并循环重建直到 exit 0，最后按仓库约定只报告改动、验证结果与未提交状态。
whenToUse: 用户说“引擎升级后插件编译不过”“刚从 5.7 迁到 5.8 现在编译错误”“ue_build 报一堆 error C2039 / C2338 / C2664”“帮我把 UE 插件升级导致的编译错误修到能编过”“把刚才的升级修复改动按仓库约定汇总给我”时使用。只覆盖引擎升级引起的插件侧 API 漂移编译错误；UBT 报 "Could not find definition for module '<X>'" 的模块缺失只读诊断请用 ue-ubt-missing-module-diagnosis；不写注释、不 commit、报告格式等仓库基座纪律见 doodle-repo-conventions。
---

# UE 插件引擎升级编译修复

## 适用范围

- 做：定位并修复 Doodle 的 UE 插件代码（`E:\Doodle\unreal_plug\Doodle\Source\...`、`E:\Doodle\build\ue_main\Source\...`）在引擎版本升级后出现的 UBT 编译错误，验证到 `ue_build` exit 0，并按仓库约定收尾报告。
- 不做：不改引擎源码（`E:\UnrealEngine` 全程只读取证）；不改行为设计；不写注释；不 `git commit` / `git push`；不主动提议代提交。
- 路径形式：shell 里用 Git Bash 形式 `/e/Doodle`、`/e/UnrealEngine`；最终报告里的链接用 `E:/...` 绝对路径。
- 仓库通用纪律（不写注释、开工前停服再编译、edit 前必读、报告收尾格式）以 `doodle-repo-conventions` 为准，本技能只补升级修复专属流程。

## Steps

1. （可选）确认构建目标与入口：调 `ue_targets`，记录 build script（`E:\UnrealEngine\Engine\Build\BatchFiles\Build.bat`）、默认 target（`UnrealEditor`）与平台配置（`Win64 | Development`）。
2. **先编译取证，不要先读代码盲改**：调用
   `ue_build(target="UnrealEditor", projectFile="E:\\Doodle\\build\\ue_main\\ue_main.uproject", timeoutMs=3600000)`。
   记录 exit code、错误条数、UBT 自身耗时。失败时多是 exit 6 + `N compile error(s)`。`ue_build` 不可用时，用第 1 步的 `Build.bat` 走等效 dsh-ue 入口，产物同样落在 UBT 日志里。
3. 从 UBT 日志抽真实错误行（不要只看工具摘要）：
   ```bash
   grep -n "error C" /e/UnrealEngine/Engine/Programs/UnrealBuildTool/Log.txt | head -40
   ```
   专项错误再加一条，例如格式串静态断言：
   ```bash
   grep -n "error C2338\|FormatStringSanErrors\|missing format specifier" /e/UnrealEngine/Engine/Programs/UnrealBuildTool/Log.txt | head -20
   ```
   把输出整理成清单 `文件(行,列): 错误码: 符号`，按符号归并——同一次改名/迁移常在两三个文件里重复出现（如 `AiArrayGenerationMove.cpp(114)` 与 `AiArrayGenerationMoveSpline.cpp(124)`）。错误多于 `head` 行数时增大 `head` 数量或去掉管道再抽一次。
4. 读报错处的插件代码（改前必读）：`sed -n '<起>,<止>p' /e/Doodle/<文件>`，一次可串多个文件（`; echo ====;` 分隔）。确认上下文、同文件内是否还有同类写法。
5. 到引擎源码核实新 API，按符号归属挑目录：
   - 运行时：`/e/UnrealEngine/Engine/Source/Runtime/...`
   - 编辑器：`/e/UnrealEngine/Engine/Source/Editor/...`
   - 引擎插件：`/e/UnrealEngine/Engine/Plugins/<分组>/<插件>/Source/<模块>/Public|Private/...`
   - 引擎源码不在 Doodle 仓库索引里，用 shell 的 `grep -n` / `sed -n`（不是 esearch）。
   必须看清：新签名、字段/枚举新名字与作用域、声明所在头文件及其 include 路径。
6. **首猜路径为空就改用全树定位，不要顺着猜**：
   ```bash
   find /e/UnrealEngine/Engine/Plugins /e/UnrealEngine/Engine/Source -name '<Header>.h' 2>/dev/null
   grep -rn "<符号>" /e/UnrealEngine/Engine/Source --include=*.h 2>/dev/null | head -20
   grep -n "<Header>.h" <引用它的引擎头文件> -B2 -A2 | head
   ```
   用“谁 `#include` 它”反证依赖关系与真实路径（5.8 取证实录见 `references/ue58-api-drift-examples.md`）。
7. 判定漂移类型并确定修法：字段/函数改名、枚举迁到全局作用域、虚函数签名变化、函数拆分为带参数的新查询接口、头文件搬家需补/改 include、重载集合变化、格式串静态断言命中插件侧 `UE_LOG`。常见变体的引擎侧证据与插件侧修法见 `references/ue58-api-drift-examples.md`。
8. 用 `apply_patch` 改**插件侧**代码。同一轮里同符号的多处改动合并成一个 patch 一次打完；只做让新 API 编译通过的机械替换、签名对齐、补 include，不加注释、不顺手重构、不改行为设计。
9. 重新 `ue_build`（参数同第 2 步），**直到返回 exit 0 / `UBT Result: Succeeded` / no error diagnostics** 才算完成。第一轮补完常会露出下一批错误，需重复 3→9（5.8 那轮就是两轮：第一轮 patch 后 exit 0 暴露剩余项，第二轮 patch 后再次 exit 0）。每次重建后重抽日志，`Log.txt` 会被覆盖。
10. 收尾取证：
    ```bash
    cd /e/Doodle && git status --short && git diff --stat
    cd /e/Doodle && grep -n "<改动符号>" <改动文件>   # 取每处改动的真实行号
    ```
    然后只输出三块报告（格式见下），不做任何提交动作。

## 收尾报告格式（必须三块齐全）

```markdown
## 改了什么
### 插件侧的 <版本> API 升级修复
- **<漂移名/类别>**：把 `<旧写法>` 改为 `<新写法>`，涉及 [File.cpp:114](</E:/Doodle/.../File.cpp#L114>)、[File2.cpp:124](</E:/Doodle/.../File2.cpp#L124>)。
（逐文件逐项列，文件名 + 路径 + 行号链接；一个文件多处的分行号）

## 验证结果
- `ue_build`（target=UnrealEditor，`E:\Doodle\build\ue_main\ue_main.uproject`）：exit 0 / UBT Result: Succeeded（耗时 xx s）
- 测试：未运行（此类改动以编译为验收，按上条构建结果验证）

## 未提交
- 以上改动均在本地工作区，未 commit / 未 push，由你自行提交。
```

硬性要求：改动清单里每个文件都带路径与行号链接；明确写出构建结果（exit 0 / Succeeded）与是否跑过测试；明确说明未提交、由用户提交，且不主动提议代提交。

## Pitfalls

- 先读代码猜着改：必须先 `ue_build` 拿错误清单，再逐条到引擎源码取证，最后才 `apply_patch`。
- 只照工具摘要改、不抽 `Log.txt` 真实行：真实错误行带 `文件(行,列): error Cxxxx: ...` 与符号名，是修复清单的唯一依据。
- 首猜头文件路径为空仍照样写 `#include` 或照样改签名：一次 `cat` 无输出就立刻 `find`/`grep` 全树定位（那次 `ControlRigAssetReference.h` 不在 MetaHuman 插件目录，真实位置在 `Engine/Plugins/Animation/ControlRig/Source/ControlRig/Public/`）。
- 漏改同名符号的第二处：同一符号在多个 `.cpp` 或 `.h` 与 `.cpp` 里成对出现，按第 3 步的归并结果一次改全。
- 把 `error C2338` 的 `FormatStringSanErrors.inl(40,1)` 当成本体去改：那是引擎侧的静态断言落点，真正要改的是触发它的插件 `UE_LOG` 行。
- 修完一轮就宣布完成：必须重建到 exit 0；中间态 `exit 0` 只是“这一批修完了”，要按实际工具输出判定。
- 在 patch 里加注释、顺手重构、或执行 `git commit`/`git push`：都不允许；收尾只做 `git status` / `git diff` 取证。
- 用 esearch 找引擎头文件：引擎树不在 Doodle 索引范围，用 `grep -rn` / `find`。

## Verification

- `ue_build(target=UnrealEditor, projectFile=E:\Doodle\build\ue_main\ue_main.uproject)` 返回 exit 0、`UBT Result: Succeeded`、no error diagnostics。
- `git status --short` 里只有预期的插件源文件（及必要的 include/Build.cs 改动），没有多余或临时文件。
- `git diff` 里没有新增注释行，不包含行为设计改动。
- 报告三块（改了什么带行号链接 / 验证结果含构建与测试状态 / 未提交由用户提交）齐全。
