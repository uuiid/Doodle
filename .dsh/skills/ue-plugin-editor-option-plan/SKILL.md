---
name: ue-plugin-editor-option-plan
description: 为 Doodle 仓库的 UE 编辑器插件面板新增“美术可配置选项”产出只读方案（全程不改文件）：先在引擎源码核实目标开关是否存在、默认取值如何并给出 文件:行号 证据，再定位插件 Slate 面板构造、承载选项的结构体和把值传到网格/资产构建的链路，最后输出“现状 + 最小改动点 + UI 放置位置”；当用户说“UE 面板加个美术能勾的选项”“高精度 UV 默认开不开、面板能不能设”“先给方案、别改代码”时使用。
whenToUse: 用户要求给 Doodle 的 UE 编辑器面板（如「骨骼网格体转几何缓存」面板）加一个美术可配置选项，或先问某个引擎开关是否已存在/默认值、并要求“只调研先给方案不要改代码”时使用。范围外：UE 版本升级后的编译报错修复（ue-plugin-engine-upgrade-compile-fix）、UBT 缺模块诊断（ue-ubt-missing-module-diagnosis）、Maya 插件命令行 flag（doodle-maya-plugin-command-flag-plan）、以及真正落地改代码。
---

# UE 插件编辑器选项只读方案（引擎开关核实 + 面板/结构体落点）

为 Doodle 仓库的 UE 编辑器面板规划一个“美术可勾选”的选项，产出可直接评审的只读方案。全程只读：不 edit、不 apply patch、不生成文件、不 commit。与 doodle-repo-conventions 的“先给方案等确认”协议一致；本技能补的是 UE 面板 + 引擎源码取证这一层。

## Steps

1. **声明只读边界并收尾同样声明**。开头写“本轮只读核查，未改动任何文件”，结尾再写一次。整个过程中只用读命令（ls / find / grep / sed -n / cat / 读文件），不出现任何写入或编辑工具调用。

2. **先界定对象，避免打错模块**。用户说“几何缓存 / 几何集合”时可能是两条不同路径：
   - 引擎资产 `UGeometryCollection`（`E:\UnrealEngine\Engine\Source\Runtime\Experimental\GeometryCollectionEngine`）；
   - 引擎 GeometryCache 插件（`E:\UnrealEngine\Engine\Plugins\Runtime\GeometryCache\Source`）；
   - Doodle 插件里美术真正点开的面板（本次案例是 `E:\Doodle\unreal_plug\Doodle\Source\DoodleGeomCacheFix` 的「骨骼网格体转几何缓存」）。
   在方案里明写“按你说的 X 路径来规划”，若用户用语含糊就两条都核查并各自给证据，别默认其中之一。

3. **锚定三个根目录后取证**（Windows Git Bash 风格，`cd /e/...` 等价于 `E:\...`）：
   - 引擎：`cd /e/UnrealEngine`（源码 `Engine/Source`、插件 `Engine/Plugins`）；
   - Doodle 插件：`cd /e/Doodle/unreal_plug/Doodle/Source/<模块>`；
   - 工程侧：`cd /e/Doodle/build/ue_main/Source`。

4. **引擎侧开关存在性取证（给 文件:行号）**。在引擎里按属性名 + 相关关键字 grep，别凭记忆下结论：
   ```bash
   cd /e/UnrealEngine && grep -rn "bUseFullPrecisionUVs" Engine --include=*.h --include=*.cpp
   ```
   确认三件事并逐条附 `file:line`：`UPROPERTY(...)` 声明（含 `EditAnywhere` 与否、注释里的适用条件，例如“不适用于 Nanite”）、把权重传给渲染/构建数据的消费点、以及该组件对应的编辑器 UI 暴露点。

5. **默认值三处对照**，不要只看一处就回答“默认开/关”：
   - 属性声明处默认初始化（如 `bool bUseFullPrecisionUVs = false;`）；
   - 构造函数初始化列表（如 `bUseFullPrecisionUVs(false)`）；
   - 渲染/构建数据的创建参数默认值（如 `GeometryCollectionRenderData.h` 的构造参数）。
   用一张小表列出“位置 / 默认值”，再给结论句。注意按用户问的条件限定范围（例如“在非 Nanite 路径下”），不要用 Nanite 路径的状态回答非 Nanite 问题。

6. **看一眼引擎现成的 UI 暴露方式**，作为 Doodle 面板控件的参照：读对应编辑器的 DetailCustomization / AssetDefinition（案例：`Engine/Plugins/Experimental/GeometryCollectionPlugin/Source/GeometryCollectionEditor/Private/GeometryCollection/DetailCustomizations/GeometryCollectionCustomization.cpp`、同目录 `AssetDefinition_GeometryCollection.cpp`），以及引擎里把构建设置做成 Slate 布局的先例（案例：`Engine/Source/Editor/Persona/Private/PersonaMeshDetails.cpp` 的 `FSkeletalMeshBuildSettingsLayout`）。

7. **定位 Doodle 侧美术实际使用的面板**。列文件、看行数，读面板 `.h` 与 `.cpp`：记录 Slate 构造里现有控件（案例：`Private/SDoodleGeomCacheFixPanel.cpp:46-53` 只有动画/网格/节点/帧范围/法线平滑角/资产目录与按钮）和收集输出的函数（案例：`build_output_settings()` 在 `SDoodleGeomCacheFixPanel.cpp:206-219` 只含资产目录输入框）。据此明写“面板当前没有该选项”，附 文件:行号。

8. **定位承载选项的结构体**。读 `Public/*.h` 的选项结构体（案例：`Public/DoodleGeomCacheFixTypes.h:12-22`），逐个字段列出，指出“结构体当前没有该字段”，附 文件:行号——这就是最小改动要加的字段。

9. **贯通数据链路**（面板 → 结构体 → 网格/资产构建）：在实现文件里 grep 关键环节（案例：`Private/DoodleGeomCacheFixer.cpp` 里的 Alembic 导出、`AbcImportSettings` / `AssetImportTask` / `GeometryCache.h` 导入路径）。再回引擎确认该路径能不能承载高精度数据，别停在插件侧：
   - 网格数据与场景代理的存储类型（案例：`Engine/Plugins/Runtime/GeometryCache/Source/GeometryCache/Classes/GeometryCacheMeshData.h:43` 的 `bHasUV0`、`:48` 的 `bConstantUV0`，以及 `Private/GeometryCacheSceneProxy.cpp` 里缓冲区的元素类型是 `FVector2f` 还是 `FVector2DHalf`）；
   - 顶点工厂/渲染数据的转换点（案例：`GeometryCacheConstantTopologyWriter.cpp:131`、`SkeletalMeshLODRenderData.cpp`）。
   目的是判断“加一个 bool 够不够”，还是必须同时改数据类型/传递环节——这决定最小改动清单的长度。

10. **找到改动后的可验证入口**。在工程侧找 commandlet / 测试点（案例：`E:\Doodle\build\ue_main\Source\DoodleFaceProbe\Private\DoodleGeomCacheFixTestCommandlet.cpp`，依赖写在 `DoodleFaceProbe.Build.cs:32`），写进方案“改完怎么验证”，但本次仍不编译、不改代码。

11. **输出方案**，固定用下面结构（顺序即评审顺序）：
    - **只读声明**：本轮未改动任何文件。
    - **对象界定**：按哪条路径规划；用户原先问的另一种对象放文末“补充说明”里澄清。
    - **结论**：能不能做、难度/风险、引擎里是否已有开关（有则说“不是从零新增，主要是把值接上/补 UI”）。
    - **现状**（每句带 文件:行号）：面板无该控件 / 结构体无该字段 / 数据链路在哪 / 引擎侧已有属性与默认值表。
    - **最小改动清单**：① 选项结构体加字段；② 面板加控件（写清控件类型如 `SCheckBox` 与**放置位置**：放在哪个分区、紧跟哪个已有选项之后，以及 `build_output_settings()` 里如何取值）；③ 把值传到网格/资产构建的具体环节与属性；④ 若引擎缺开关则另列引擎侧新增点。
    - **UI 放置位置**：明确到面板名 + 分区 + 控件，别只写“在 UI 上暴露”。
    - **验证方式**：commandlet/编译验收入口（本次不执行）。
    - **待确认项**：需要用户拍板的默认值与命名。

## Pitfalls

- **把“引擎已有属性”答成“Doodle 面板已有 UI”**（或反过来）。两件事必须分开成节回答，各自给证据；用户问“现在能不能设”时答案是面板，不是资产属性。
- **只读任务里夹带已改动的迹象**：不要出现 edit/apply 调用、不要写“已添加”“已改好”，也不要贴出“修改后”的代码并当成事实。方案里的代码只作字段/控件示意。
- **默认值只查一处**。属性默认初始化、构造函数、创建参数可能不一致，必须三处对照成表；也别忘了把结论限定在用户问的路径（非 Nanite）。
- **不界定对象就开查**。用户说“几何缓存”时容易在 `UGeometryCollection` 与 GeometryCache 插件之间答错；先说明适用哪条路径，含糊则两条都给证据。
- **验收路径漏掉引擎数据层**。只在插件里加 bool 就宣布可行，却不知道 UV 存储是 `FVector2DHalf` 还是 `FVector2f`；高精度类需求必须先核实数据链路能否承载。
- **grep 命中数太少就下结论**。先按插件的完整目录树列文件（`find . -name "*.h" -o -name "*.cpp"`）再搜，避免漏掉编辑器模块里真正的面板；找不到就按 doodle-repo-conventions 的 0 命中兜底策略换关键字或换目录。
- **方案没有“放哪”**。只列“加一个选项”不算方案；必须写明面板分区、控件类型、紧跟哪个已有选项，以及它汇入哪个输出函数。
- 别把本技能用成编译修复或代码落地：用户说“先给方案”就停在方案，等确认。

## Verification

- 方案中每一条断言都能回读验证：附带 `文件路径:行号`（引擎侧用绝对路径或 `/E:/...` 形式链接），抽查两三条确认行号确实指向所引代码。
- 引擎开关三处默认值表齐全，且结论句与表中数值一致、限定在同一路径（如非 Nanite）。
- 三个落点齐备：UI 放置位置（面板 + 分区 + 控件）、选项结构体字段、以及值传到网格/资产构建的环节；结构体/面板“当前没有”的说法各自带 文件:行号。
- 全程调用中没有任何写操作；开头与结尾都写明未改动文件。
- 参考案例（供对照，不要照抄行号，实际以本轮 grep 为准）：`GeometryCollectionObject.h:611-614` 声明 `UPROPERTY(EditAnywhere) bool bUseFullPrecisionUVs`（默认 `false`，注释标注不适用于 Nanite）、`GeometryCollectionObject.cpp:114` 构造函数 `bUseFullPrecisionUVs(false)`、`GeometryCollectionRenderData.h:130` 创建参数、`GeometryCollectionRenderData.cpp:622-625` 消费点；Doodle 侧 `SDoodleGeomCacheFixPanel.cpp:46-53` / `206-219` 与 `DoodleGeomCacheFixTypes.h:12-22` 均无该选项。
