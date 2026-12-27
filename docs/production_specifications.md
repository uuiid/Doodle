# 格式规范

**以下路径规范即 Doodle 服务端的实际生成逻辑**：

- `src/doodle_lib/core/entity_path.cpp`：资产与镜头/工序的路径公式（及 `src/doodle_lib/http_method/up_file.cpp` 的上传落点）。
- `src/doodle_lib/http_method/kitsu/auto_task.cpp`：镜头渲染、同步与 AI 灯光装配的路径拼接。

改这里的任何一条都要同步改代码；改代码也要同步改这里。

## 记号与填充规则

下文统一用下面的记号；先看记号，再看各节的公式即可。

| 记号 | 含义 |
| --- | --- |
| `P` | 项目根目录（`project.path_`） |
| `A` | 资产根目录：`P + project.asset_root_path`（`asset_root_path` 为空时就是 `P` 本身） |
| `{项目缩写}` | 项目短代号（`project.code_`） |
| `JD` | `JD{归档:02d}_{开始集数:02d}`：归档、开始集数两位补前导 0；取不到时按 `0` 处理（即 `JD00_00`） |
| `{编号}` | 资产扩展 `bian_hao_`，原样拼入，不解析、不校验；取不到就是空串（生产库中 `BG024J`、`Ch090A` 都合法） |
| `{名称}` | 资产扩展 `pin_yin_ming_cheng_`：地编/道具/特效的拼音名，或角色的拼音名 |
| `{地编拼音}` | 场景资产的 `{名称}` |
| `{场景归档编号}` | 场景资产的 `{编号}` |
| `{版本}` | 资产扩展 `ban_ben_`，可空 |
| `{版本段}` | `{版本}` 非空时为 `_{版本}`，为空时为空串（整段省略，不留空下划线） |
| `{解算标记}` | `_cloth`、`_hair`、`_cloth_hair`（按位组合，`cloth` 在前，追加在 `{版本段}` 之后）；普通资产为空串 |
| `{制作人}` | 可空。取该资产绑定任务（`绑定` 类型）指派的第一个人员英文名中**大写字母的小写形式**，每位前加下划线（`YYJ` → `_yyj`）；没有人则整段省略 |
| `E` | 集实体原名（`episode_.name_`，如 `EP012`） |
| `S` | 镜头实体原名（`shot_.name_`，如 `SC025A`） |
| `e3` / `e4` | 从集实体解析出的集号数值，分别按 3 / 4 位补前导 0；实体名末尾带字母后缀时保留（如 `EP012A` → `e4 = 0012A`、`e3 = 012A`） |
| `s3` | 从镜头实体解析出的镜头号数值按 3 位补前导 0；保留 A/B 等后缀（如 `SC025A` → `025A`） |
| `D`（镜头目录） | `{项目缩写}{e3}_sc{s3}`（`sc` 小写；UE 的 `Content/Shot/ep{e4}/` 下的目录名） |
| `U`（镜头标识） | `{项目缩写}_EP{e3}_SC{s3}`（`EP`、`SC` 大写；`.uasset`/`.umap`/`.mp4` 文件名主体） |
| `F`（镜头文件名） | `{项目缩写}_{E}_{S}`（集、镜头实体原名以 `_` 拼接；实体名形如 `EP012`/`SC025A` 时 `F` 与 `U` 相同） |
| `I`（导入后缀） | 动画 `_DH`；解算 `_JS` |
| `{UE工程名}` | 场景 `.uproject` 的 stem（场景即 `{名称}`），工程文件为 `{UE工程名}.uproject` |
| `R` | 工作机渲染场景工程根：`D:/sy_magic/ue_projects/{项目缩写}/EP{e4}/{UE工程名}`（`auto_task.cpp` 的 `scene_ue_path_`） |
| `L` | 同步 / AI 灯光装配的本地工程根（相对工作机工作根）：`{项目缩写}/{场景归档编号}/{UE工程名}`（`auto_task.cpp` 的 `project_dir_` / `l_prj_dir`） |
| `角色根` / `角色UE根` | `角色根 = A/Ch/{JD}/Ch{编号}`；`角色UE根 = 角色根/{名称}_UE5` |
| `场景根` / `场景UE根` | `场景根 = A/BG/{JD}/BG{编号}`；`场景UE根 = 场景根/{名称}` |
| `道具模型根` / `道具UE根` | `道具模型根 = A/Prop/{JD}`；`道具UE根 = A/Prop/{JD}/{JD}_UE` |

**填充规则**

- **集数的两种写法不要混**：
  - 制作目录、服务器同步根直接用集实体原名 `E`（如 `P/03_Workflow/Shots/{E}/...`、`P/8_VFX/Vfx_File/{E}/...`）。
  - UE 内容路径、自动灯光路径、同步派生路径用数字补零后的 `e4` / `e3`（如 `ep{e4}`、`EP{e4}`、`{e3}`）。
  - `ep{集数}` / `EP{集数}` 是旧的模糊写法，不再表示“保留实体名写法”；一律按上表的 `e4`/`e3` 区分。
- **镜头号补三位**：`s3` 用于 `D`、`U` 以及 `sc{s3}` 等片段；实体名里的后缀字母保留。
- **大小写固定**：`Ch`、`BG`、`Prop`、`SK`、`Low`、`EP`/`SC`（`U` 中）与 `sc`（`D` 中）按文中写法，不做大小写归一。
- **`{版本段}` 总是可空**：空版本直接省略；非空时一律是 `_{版本}`。
- **场景的版本规则**：`map/umap`、`SK/` 下的 SK 资产、`Mod/` 下的 `ma/abc` 带 `{版本段}`；`BG{编号}` 目录名与 `Content/{名称}` 目录**不带版本**。
- **普通资产皮肤**：`SK_{名称}{版本段}.uasset`、`SK_Ch{编号}{版本段}.uasset` 同时是动画任务的皮肤和 `without_abc` 下道具 / 场景的皮肤（见「解算输出的扫描、配对与 abc 导入模式」）。

---

## 原画规范

类别目录 `{类别}` 只能取这四个（原画路径保留原文的 `EP{集数}` 写法，不与上表的 `e4`/`e3` 混用）：

- `1-角色`
- `2-场景`
- `3-道具`
- `4-特效`

**psd 文件**

- 单集素材：`P/2-前期/EP{集数}/{类别}/{中文名称}/{中文名称}.psd`
- 海报/logo：`P/2-前期/0-海报+logo/{中文名称}/{中文名称}.psd`

**png / jpeg**（任选其一）

- 单集素材：`P/2-前期/EP{集数}/{类别}/{中文名称}/{中文名称}.(png|jpg|jpeg)`
- 海报/logo：`P/2-前期/0-海报+logo/{中文名称}/{中文名称}.(png|jpg|jpeg)`

---

## 资产路径（`A` 下）

### 角色（`Ch`）

记 `角色根 = A/Ch/{JD}/Ch{编号}`。

**基础判断**：检查下列模型 maya（可空）与 UE 工程 / 皮肤路径；绑定任务沿用角色本身的存在判断。

- 模型 maya：`角色根/Mod/Ch{编号}.ma`（可空）
- 绑定 maya：`角色根/Rig/Ch{编号}_rig{制作人}.ma`
- UE 工程文件：`角色根/{名称}_UE5/{名称}_UE5.uproject`
- UE 皮肤（含普通/解算）：`角色根/{名称}_UE5/Content/Character/{名称}/Meshs/SK_Ch{编号}{版本段}{解算标记}.uasset`
  - `{解算标记}` 取空串 / `_cloth` / `_hair` / `_cloth_hair`；`without_abc` 下角色固定按 `_cloth`。
- 毛发（Groom）检查路径：`角色根/{名称}_UE5/Content/Character/{名称}/Meshs/Groom/{毛发名称}_SK_Ch{编号}{版本段}{解算标记}_Binding.uasset`
  - 只有解算任务才有 `{解算标记}`（`_cloth` / `_hair` / `_cloth_hair`）；例：`(毛发名称)_SK_Ch006A_Binding.uasset`、`(毛发名称)_SK_Ch006A_cloth_Binding.uasset`。
- 材质：
  - `角色根/{名称}_UE5/Content/Character/{名称}/Material/{材质名称}.uasset`
  - `角色根/{名称}_UE5/Content/Character/{名称}/Material/{版本}/{材质名称}_{版本}.uasset`
- Xgen：
  - maya → `角色根/XgenYC/**`
  - UE → `角色根/{名称}_UE5/Content/Character/{名称}/Meshs/Groom/**`

### 场景 / 地编（`BG`）

记 `场景根 = A/BG/{JD}/BG{编号}`，`场景UE根 = 场景根/{名称}`。

**基础判断**：符合 `场景UE根` 路径，服务端就认为存在一个场景（地编）资产，缺失会报 400。

- UE 工程文件：`场景UE根/{名称}.uproject`
- 场景 map：`场景UE根/Content/{名称}/Map/{名称}{版本段}.umap`
- 场景 SK：`场景UE根/Content/{名称}/SK/SK_{名称}{版本段}.uasset`
- 场景 maya：`场景根/Mod/{名称}{版本段}_Low.ma`
- 场景 abc：`场景根/Mod/{名称}{版本段}_Low.abc`

### 道具 / 特效（`Prop`）

记 `道具模型根 = A/Prop/{JD}`，`道具UE根 = A/Prop/{JD}/{JD}_UE`。

**基础判断**：符合 `道具UE根/Content/Prop/{名称}` 路径，服务端就认为存在一个道具资产，缺失会报 400。特效资产的路径规则与道具完全相同（服务端把 `道具` 与 `特效` 归为同一类）。

- 模型 maya：`道具模型根/{名称}/{名称}{版本段}.ma`
- 绑定 maya：`道具模型根/{名称}/Rig/{名称}{版本段}_rig{制作人}.ma`
- UE 皮肤：`道具UE根/Content/Prop/{名称}/Mesh/SK_{名称}{版本段}{解算标记}.uasset`
  - 会排除后缀为 `_PhysicsAsset` 和 `_Skeleton` 的 UE 文件。
- 资产本体目录：`道具UE根/Content/Prop/{名称}`
- 公共资源目录：`道具UE根/Content/Prop/a_PropPublicFiles`（工程里没有这个目录时会跳过）

---

## 绑定规范

绑定任务的基础判断沿用对应资产自己的判断，资产存在即可开工。

| 资产类型 | 绑定 maya |
| --- | --- |
| 角色 | `角色根/Rig/Ch{编号}_rig{制作人}.ma` |
| 道具 / 特效 | `道具模型根/{名称}/Rig/{名称}{版本段}_rig{制作人}.ma` |
| 场景 | `场景根/Mod/{名称}{版本段}_Low.ma` |

- 导出 SK：`(绑定.ma 所在目录)/SK_(绑定.ma 文件名).fbx`
- 例子：
  - `Ch/JD02_21/Ch090A/Rig/Ch090A_rig_yyj.ma`
  - `BG/JD05_81/BG024J/Mod/{名称}_Low.ma`（不带版本）
  - `BG/JD05_81/BG024J/Mod/{名称}_PoSui_Low.ma`（带版本）
  - `Prop/JD01_01/{名称}/Rig/{名称}_rig_yyj.ma`（不带版本）
  - `Prop/JD01_01/{名称}/Rig/{名称}_FengKou_rig_yyj.ma`（带版本）

---

## Maya 导出绑定 SK

本规范面向绑定制作者，说明「导出绑定骨骼 / 皮肤」时 Maya 场景、文件和输出的要求。导出的 FBX 会由流程自动改名、导入 UE 并回传，不需要手工放置 `SK_*.fbx`。

### 适用任务

- 绑定任务：角色、道具、特效、地编。
- 解算任务：角色、道具、特效、地编；按布料 / 毛发分件输出。

### 场景要求

1. **导出组**
   - 场景中必须有一个名为 `UE4` 的组，且位于场景根级。
   - 导出范围是该组下的全部 mesh；组外的模型不会进 FBX。场景里没有 `UE4` 组时不会导出任何文件，任务失败。

2. **分件属性**
   - 网格的**变换节点**上可添加布尔属性：
     - `cloth = true`：该网格属于布料分件；
     - `hair = true`：该网格属于毛发分件。
   - `UE4` 组节点自身可添加布尔属性 `xgen = true`，表示使用 XGen 分件流程。
   - 属性不存在或为 `false` 都按「否」处理；`cloth` / `hair` 与场景里是否有 Qualoth 布料求解器无关，只看网格变换节点上的布尔属性。
   - **绑定任务**输出单个 `SK_...fbx`，上述属性请全部保持为否（不加属性或为 `false`）；否则会生成带 `_cloth` / `_hair` / `_cloth_hair` 后缀的分件，与绑定任务要求的单个无后缀文件不匹配，任务会失败。
   - **解算任务**至少要有 `cloth=true` 或 `hair=true` 的网格；不要只勾 `xgen=true` 而不标 `hair=true`，否则会同时生成无后缀文件，导致任务失败。

3. **蒙皮与材质**
   - 每个参与导出的 mesh 都必须带 skinCluster（蒙皮簇）；缺少蒙皮的 mesh 会使导出失败。
   - 每个 mesh 都必须能通过 shading engine 找到有效材质；找不到材质会使导出失败。
   - 骨骼会按蒙皮关系自动补齐：skinCluster 的 influence 骨骼及其祖先链、以及骨骼层级下的 transform / joint 都会进入 FBX，无需把骨骼手动放进 `UE4`。

4. **命名与变换**
   - 导出范围内任何节点名都不能以 `rig1` 结尾，否则导出失败。
   - 导出帧范围内任一 transform / joint 节点的任一轴缩放不能接近 0（阈值 `1e-10`），否则导出失败。

### 文件命名与输出

自动导出流程中，FBX 先生成在 **Maya 当前工作区的 `fbx/` 目录**，再由流程改名为 `SK_...` 并导入 UE。工作区按打开的 `.ma` 所在目录或上一级目录的 `workspace.mel` 确定；两处都没有时，Maya 会在 `.ma` 所在目录创建并保存工作区。

输出文件中的 `<stem>` 是**被打开导出的 `.ma` 文件名 stem**（保留文件名原有的 `_cloth` 等后缀）。设：

- `C` = 变换节点 `cloth=true` 的网格集合
- `H` = 变换节点 `hair=true` 的网格集合

下表各行条件独立判断，命中几行就生成几个文件：

| 条件 | 输出文件（位于工作区 `fbx/` 下） | 文件内包含的网格 |
| --- | --- | --- |
| `C` 非空 | `<stem>_cloth.fbx` | `UE4` 下除 `C` 外的全部网格 |
| `H` 非空，或 `xgen=true` | `<stem>_hair.fbx` | `UE4` 下除 `H` 外的全部网格 |
| `C` 非空，且 `H` 非空或 `xgen=true` | `<stem>_cloth_hair.fbx` | `UE4` 下除 `C`、`H` 外的全部网格 |
| `C`、`H` 都为空 | `<stem>.fbx` | `UE4` 下全部网格 |

- 例 1：绑定场景没有任何 `cloth` / `hair` 标记 → 只生成 `<stem>.fbx`。
- 例 2：解算场景同时有布料、毛发标记 → 生成 `_cloth.fbx`、`_hair.fbx`、`_cloth_hair.fbx` 三个分件：`_cloth` 不含布料网格（保留毛发网格和其他网格），`_hair` 不含毛发网格（保留布料网格和其他网格），`_cloth_hair` 两者都不含。
- 例 3：只勾 `xgen=true` 且没有 `hair=true` 网格 → 生成 `_hair.fbx`（全部网格）和无后缀 `<stem>.fbx`（全部网格）。

**最终皮肤 FBX 名**（流程自动改名得到；`[_{版本}]` 在资产未填版本时整段省略）：

| 任务 / 资产 | 打开的 Maya 文件 | 最终皮肤 FBX |
| --- | --- | --- |
| 绑定 · 角色 | `Ch{编号}_rig{制作人}.ma` | `SK_Ch{编号}[_{版本}].fbx` |
| 绑定 · 道具 / 特效 | `{名称}[_{版本}]_rig{制作人}.ma` | `SK_{名称}[_{版本}].fbx` |
| 绑定 · 地编 | `{名称}[_{版本}]_Low.ma` | `SK_{名称}[_{版本}].fbx` |
| 解算 · 角色 / 道具 / 特效 | `<绑定 rig 名>_cloth.ma` | `SK_…_cloth.fbx`、`SK_…_hair.fbx`、`SK_…_cloth_hair.fbx` |
| 解算 · 地编 | `{名称}[_{版本}]_Low.ma` | `SK_{名称}[_{版本}]_cloth.fbx`、`SK_{名称}[_{版本}]_hair.fbx`、`SK_{名称}[_{版本}]_cloth_hair.fbx` |

- 解算 · 角色 / 道具 / 特效必须使用 `A/CFX` 下的 `<绑定 rig 名>_cloth.ma` 命名；每个分件后缀必须与上表对应，Maya 文件名 stem 与任务要求不匹配时，流程会因找不到改名目标而失败。
- 每个分件最终名保留自己的 `_cloth` / `_hair` / `_cloth_hair` 后缀，并以 `SK_...` 皮肤资产名开头：角色为 `SK_Ch{编号}[_{版本}]`，道具 / 特效 / 地编为 `SK_{名称}[_{版本}]`。

### FBX 内容规范

- **格式**：二进制 FBX（非 ASCII）。
- **单位与轴向**：厘米（cm）、Maya Y 轴向上。
- **帧率**：按 Maya 当前时间单位；25fps 按 PAL，24fps、30fps 按对应帧率，其他按 PAL。
- **帧范围**：当前场景时间轴首帧到末帧，逐帧采样并打 key；不是固定从 1001 帧开始，请在 Maya 中设置好播放范围。
- **动画**：
  - transform / joint 节点写出逐帧 `translate`、`rotate`（度）、`scale` 曲线；
  - mesh 节点写出逐帧 blendShape 权重（`DeformPercent` = 权重 × 100）。
- **骨骼**：skinCluster 的 influence 骨骼及祖先链自动补入；joint 写为 LimbNode，包含 radius、jointOrient（作为 pre-rotation）、inherit type。
- **网格**：顶点、多边形、材质、全部 UV 集、顶点法线、平滑标记。
- **蒙皮**：写 skinCluster 权重（只写非零权重）、绑定矩阵、skinningMethod 对应的蒙皮类型；所有导出 mesh 都必须有蒙皮。
- **blendShape**：导出非零目标；以下固定命名的层不导出：`EyeLidLayer`、`SquintLayer`、`EyeBrowLayer`、`LipLayer`、`JawLayer`、`zipperLips_RLayer`、`zipperLips_LLayer`、`NoseLayer`、`SmilePullLayer`、`SmileBulgeLayer`、`CheekRaiserLayer`、`MouthNarrowLayer`、`CheekLayer`、`RegionsLayer`、`UpMidLoLayer`、`asFaceBS`、`ByeLidLayer`、`Envelope`、`ByeBrowLayer`。
- **绑定姿势**：FBX 内含名为 `main_post` 的 bind pose。
- **材质**：按 Maya shading engine 找到的材质节点名写出 Lambert 材质，同名材质复用。

### 导出后的自动处理

1. 导出的 FBX 自动改名为上表的 `SK_...` 皮肤资产名。
2. 清理目标资产目录下旧的 `.uasset`，并清理旧的 Groom 绑定资产（文件名以 `<皮肤 FBX 名>_Binding` 结尾的文件）。
3. 逐个 FBX 导入 UE：复用已有皮肤骨骼（没有则新建）；按版本后缀替换对应版本的材质；如果存在 Groom 目录，为其中每个 Groom 资产重新生成绑定到新网格的 Groom 绑定资产。
4. 回传原始绑定 `.ma` 与更新后的 UE 资产目录；解算任务会自动写任务评论「完成上传解算资产」。

### 常见失败原因

| 现象 | 原因与处理 |
| --- | --- |
| 没有生成 FBX，任务报「导出骨架文件失败」 | 场景里没有根级 `UE4` 组，或 `UE4` 下没有 mesh |
| 「未找到皮肤簇」 | 有参与导出的 mesh 没挂 skinCluster |
| 「未找到材质」 | 某个 mesh 的 shading engine 找不到材质 |
| 「不支持导出rig1根节点」 | 导出范围内有节点名以 `rig1` 结尾，请改名 |
| 「缩放为 0」 | 导出帧范围内某节点缩放接近 0，请检查缩放 |
| 「文件名无法找到重命名配置」 | Maya 文件名 / 分件后缀不符合上表要求（解算任务尤其注意 `_cloth.ma` 命名，绑定任务不要设置分件标记） |

---

## 动画与解算工序路径

### 制作目录（`P/03_Workflow/Shots/...`）

- 动画制作集目录：`P/03_Workflow/Shots/{E}`
  - maya：`.../ma/{F}.ma`
  - fbx 输出目录：`.../fbx/{F}/`（生成的 `.fbx` 在该目录内）
  - mov：`.../mov/{F}.mov`
- 解算集目录共用同一个 `{E}` 目录，子目录是 `sim` / `abc`（没有 `Ep{集数}JS` 这种集目录名）：
  - 解算 maya 上传目录：`P/03_Workflow/Shots/{E}/sim/`
  - 解算输出缓存目录：`P/03_Workflow/Shots/{E}/abc/{F}/`（`.abc` / `.fbx` 直接放在该目录这一层，不叫 `fbx` 目录）
- `workspace.mel`：动画在 `P/03_Workflow/Shots/{E}/workspace.mel`；解算在 `P/03_Workflow/Shots/{E}/sim/workspace.mel`（Maya 插件查找/创建位置）。

### 自动灯光与 UE 内导入目录

- 自动灯光上传根：`自动灯光根 = P/03_Workflow/Shot/EP{e4}/{地编拼音}`
  - 动画产物：`自动灯光根/Content/Shot/ep{e4}/{D}/Import_DH`
  - 解算产物：`自动灯光根/Content/Shot/ep{e4}/{D}/Import_JS`
  - 注意这里是单数 `Shot`、大写 `EP{e4}`，与制作目录的复数 `Shots` + 集实体名 `E` 不同。
- 渲染工作机场景工程根 `R`（`D:/sy_magic/ue_projects/{项目缩写}/EP{e4}/{UE工程名}`）下的同结构目录：
  - 动画导入：`R/Content/Shot/ep{e4}/{D}/Import_DH`
  - 解算导入：`R/Content/Shot/ep{e4}/{D}/Import_JS`
- 渲染输出：
  - 图片序列：`R/Saved/MovieRenders/{U}/图片序列`
  - 视频：`R/Saved/MovieRenders/{U}.mp4`

### 解算文件命名

设 `F = {项目缩写}_{E}_{S}`（代码直接使用实体名 `episode_.name_`、`shot_.name_`、`project.code_` 拼接）：

- maya：`{F}.ma`
- 解算 `.abc`：`{F}_{引用名称空间}_{解算输出标记}_{开始帧}-{结束帧}.abc`
- 解算 `.fbx`：`{F}_{引用名称空间}_{开始帧}-{结束帧}.fbx`
- `{解算输出标记}` 形如 `_cloth`、`_hair`、`_hair_{毛发簇名称}`、`_cloth_hair`、`_cloth_hair_{毛发簇名称}`（具体见「名字里没有固定公式的部分」）。

### 解算资产位置

`A/CFX/(绑定文件名的 stem)_cloth.ma`

例：绑定文件 `Ch090A_rig_yyj.ma` → `A/CFX/Ch090A_rig_yyj_cloth.ma`。

### 解算输出的扫描、配对与 abc 导入模式

服务端只在**解算任务**上扫描解算输出目录 `P/03_Workflow/Shots/{E}/abc/{F}/`（注意是 `abc` 不是 `fbx`），只看扩展名为 `.abc` / `.fbx` 且文件名同时满足「以 `{F}` 开头」和「以 `_{开始帧}-{结束帧}` 结尾」的文件；含 `_camera_` 的文件跳过（相机只从动画输出目录认，见「名字里没有固定公式的部分」）。

- `.fbx` 作为**角色**条目；`.abc` 作为**几何体**条目，命中 `_hair` 标记时改为**毛发**（Groom）条目。因此解算目录里的 fbx 不会成为几何体，道具 / 场景的解算几何体只有 `.abc` 一种来源。
- 按文件名里的 `_cloth` / `_hair` / `_hair_(毛发簇名称)` / `_cloth_hair...` 标记置模拟类型（第 0 位布料、第 1 位毛发，见「填充规则」）；`hair_(毛发簇名称)` 这类带簇名的记为毛发（Groom），簇名就是标记后面那段。
- 带标记的条目去掉标记后得到的名字，与角色名相同就配成一对：角色拿到该模拟类型，角色皮肤由这一对的标记决定；配不上的条目独自成条。
- 扫描到的每一条最后都会剔除 `.abc`；`with_abc` 下 abc 仍会参与扫描与配对（只是不交给 UE），`without_abc` 下解算目录根本不扫描，`.abc` / `.fbx` 一条都不会产生。

**abc 导入模式**（`simulation_abc_import`，只对解算任务有意义，默认 `with_abc`）

| 模式 | 解算目录扫描 | 角色皮肤 | 道具 / 特效皮肤 | 场景皮肤 |
| --- | --- | --- | --- | --- |
| `with_abc` | 扫描，按上面的规则配对 | 解算皮肤 `{解算标记}` | 解算皮肤 `{解算标记}`；没有解算 `.abc` 可配对时落普通皮肤 | 解算皮肤 `{解算标记}`；没有解算 `.abc` 可配对时落普通皮肤 |
| `without_abc` | **不扫描** | 解算皮肤，一律按 `_cloth` | **普通皮肤**，不带标记 | **普通皮肤**，不带标记 |

`without_abc` 下解算目录里的 fbx 与 abc 都不会进装配列表：角色 fbx 与道具 / 场景几何体本应从解算目录扫出来，这个分支直接返回，一条都不产生。角色之所以仍回到 `_cloth`，是“不读 abc 的标记、按布料处理”的既有约定；**该标记只作用于角色**，只有角色条目会被置为布料位，道具 / 特效与场景的 `simulation_type_` 保持空，皮肤因此走普通分支。角色的 Groom 绑定路径同样取 `_cloth`。两种模式下 abc 都不交给 UE。

---

## 灯光特效文件

### 基本目录

- 本地同步 / AI 装配工程根：`L = {项目缩写}/{场景归档编号}/{UE工程名}`
- 渲染工作机场景工程根：`R = D:/sy_magic/ue_projects/{项目缩写}/EP{e4}/{UE工程名}`
- 服务器目录（都在 `P` 下，每集一份；同步时再拼 `/{UE工程名}/…`）：
  - 灯光：`P/9_LIGHT/Light_File/{E}/{UE工程名}/…`
  - 地编预调：`P/10_GROUND/File/{E}/{UE工程名}/…`
  - 特效：`P/8_VFX/Vfx_File/{E}/{UE工程名}/…`

工程内 `Content/Shot/` 下的公共目录结构（`ep{e4}` 为 4 位补零小写目录；`D` 为上文镜头目录 `{项目缩写}{e3}_sc{s3}`，`U` 为镜头标识 `{项目缩写}_EP{e3}_SC{s3}`）：

| 相对 `{工程根}/` 的路径 | 内容 |
| --- | --- |
| `Content/Shot/ep{e4}/map` | 本集的关卡 |
| `Content/Shot/ep{e4}/Vfx` | 本集的特效 |
| `Content/Shot/ep{e4}/{D}/{U}.uasset` | 镜头本体 |
| `Content/Shot/ep{e4}/{D}/{U}_Zong.umap` | 镜头总关卡 |
| `Content/Shot/ep{e4}/{D}/Import_Lig` | 灯光导入 |
| `Content/Shot/ep{e4}/{D}/Import_JS` | 解算导入 |
| `Content/Shot/ep{e4}/{D}/Import_DH` | 动画导入 |
| `Content/Shot/ep{e4}/{D}/Import_WB` | 地编预调导入 |
| `Content/Shot/ep{e4}/{D}/Import_Vfx` | 特效导入 |
| `Content/Shot/ep{e4}/{D}/files` | 导入的源文件 |

### 服务端同步（`GET /api/actions/tasks/{task_id}/sync`）

服务端给出「下载」与「上传」两组路径，路径都是「服务器侧 ↔ 本地工程」成对的。本地目标是 `L`（相对工作机工作根），服务器目标是 `P` 下的路径。

**公共下载**（所有走该接口的任务类型都先下发；目标为 `L` 下相同相对路径）

- 场景工程本体：`{场景UE根}/{UE工程名}.uproject`、`{场景UE根}/Content`、`{场景UE根}/Config`
- 角色：`{角色UE根}/Content`（整个角色工程的 `Content`）
- 道具 / 特效：`{道具UE根}/Content/Prop/a_PropPublicFiles` 与 `{道具UE根}/Content/Prop/{名称}`（拼音名称为空时跳过）
- 自动灯光产物：`自动灯光根/Content/Shot/ep{e4}/{D}/Import_DH`、`自动灯光根/Content/Shot/ep{e4}/{D}/Import_JS`

**任务专属列表**

| 任务类型 | 额外下载（必下） | 额外下载（可选：本地已存在则不覆盖） | 上传（本地 `L/...` → 服务器 `P/...`） |
| --- | --- | --- | --- |
| 灯光（`get_lighting_id`） | `P/8_VFX/Vfx_File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/Import_Vfx`；`P/8_VFX/Vfx_File/{E}/{UE工程名}/Content/Shot/ep{e4}/Vfx`；`P/10_GROUND/File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/Import_WB` | `P/10_GROUND/File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/{U}.uasset`；`P/10_GROUND/File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/{U}_Zong.umap` | `L/Content/Shot/ep{e4}/map` → `P/9_LIGHT/Light_File/{E}/{UE工程名}/Content/Shot/ep{e4}/map`；`L/Content/Shot/ep{e4}/{D}/Import_Lig` → `P/9_LIGHT/Light_File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/Import_Lig`；`L/Content/Shot/ep{e4}/{D}/{U}.uasset` 与 `{U}_Zong.umap` → `P/9_LIGHT/Light_File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/` 下同名文件 |
| 特效（`get_shot_effect_id`） | 无（只有上面的公共下载） | 无 | `L/Content/Shot/ep{e4}/{D}/Import_Vfx` → `P/8_VFX/Vfx_File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/Import_Vfx`；`L/Content/Shot/ep{e4}/Vfx` → `P/8_VFX/Vfx_File/{E}/{UE工程名}/Content/Shot/ep{e4}/Vfx` |
| 地编预调（`get_ground_pretreatment_id`） | 无（只有上面的公共下载） | 无 | `L/Content/Shot/ep{e4}/{D}/Import_WB`、`{U}.uasset`、`{U}_Zong.umap` → `P/10_GROUND/File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/` 下同名路径 |

### AI 灯光装配（`POST` 灯光会话）

`auto_task.cpp` 的 `shot_render_light_sync_only` / `build_assembly_files` 把服务器文件装配到本地工程根 `L`，保持相对 `L` 的路径不变。装配清单包含：

- 场景工程本体：`{场景UE根}/{UE工程名}.uproject`、`{场景UE根}/Content`、`{场景UE根}/Config`
- 角色：每个角色工程的 `{角色UE根}/Content`
- 道具 / 特效：`{道具UE根}/Content/Prop/a_PropPublicFiles` 与 `{道具UE根}/Content/Prop/{名称}`（拼音名称为空时跳过）
- 自动灯光产物：`自动灯光根/Content/Shot/ep{e4}/{D}/Import_DH` 与 `Import_JS`
- VFX：`P/8_VFX/Vfx_File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/Import_Vfx` 与 `P/8_VFX/Vfx_File/{E}/{UE工程名}/Content/Shot/ep{e4}/Vfx`
- 地编预调：`P/10_GROUND/File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/Import_WB`、`{U}.uasset`、`{U}_Zong.umap`

**地编预调命中时的覆盖规则**：若服务器 `P/10_GROUND/File/{E}/{UE工程名}/Content/Shot/ep{e4}/{D}/` 下 `Import_WB`、`{U}.uasset`、`{U}_Zong.umap` 以及 `Import_WB/{U}_WB.uasset` 齐全，则 `shot_pretreatment_probe` 把 `Import_WB`、`.uasset`、`_Zong.umap` 三项同步进渲染场景工程根 `R` 的 `Content/Shot/ep{e4}/{D}/`，并且：

- 基线关卡改用 `{U}_Zong.umap`（`original_map_` 指向转换后的 `{U}_Zong.umap` 游戏路径，而不是主场景 map）；
- 预调序列取 `Import_WB/{U}_WB.uasset`（`pretreatment_sequence_` 指向其转换后的游戏路径）。

未命中时默认基线关卡是主场景资产的 map（`Content/{名称}/Map/{名称}{版本段}.umap` 转换后的游戏路径）。

---

## 名字里没有固定公式的部分

下面这些都**不能**由规范推断，只能按实际文件/数据读取，不要给它们编公式：

- **相机文件**：在动画输出目录 `P/03_Workflow/Shots/{E}/fbx/{F}/` 里，文件名要同时满足：以 `{F}` 开头、以 `_{开始帧}-{结束帧}` 结尾、扩展名 `.fbx`，并且文件名里含 `_camera_`。`_camera_` 后面那段是自由文本。找不到相机文件，服务端直接报 400，不会渲染。
- **解算输出的绑定名**：解算 / 动画 fbx 里 `_camera_` 之前、去掉帧区间后的那一段是绑定名（例如 `Ch006A_rig_ch`）。配对时角色按**去掉 `_rig...` / `_Low` 后缀后的 key**（`Ch006A`）记账：解算条目去掉 `_cloth` / `_hair` / `_hair_{毛发簇名称}` 等标记后与某个角色 key 相同，就把该条目的模拟类型并给这个角色。配不上不报错，以动画 fbx 身份进装配列表，皮肤落在普通皮肤 `SK_Ch{编号}{版本段}.uasset`。
- **解算输出后面的模拟标记**：`_cloth`、`_hair`、`_hair_{毛发簇名称}`、`_cloth_hair`、`_cloth_hair_{毛发簇名称}`，其中的 `(毛发簇名称)` 是自由文本（只允许字母）。
- **材质名称、毛发（Groom）名称**：`Material/{材质名称}.uasset`、`Groom/{毛发名称}_…` 里的名字都是资产里自己起的，由美术填写。
- **`2-前期` 下的中文名称**：原画按中文名建目录，中文名不做拼音转换。
- **`{编号}` 本身是什么**：`Ch{编号}`、`BG{编号}` 里的 `{编号}` 直接取资产扩展的 `bian_hao_`（服务端原样拼进路径，不做解析和校验）。取不到就是空串，例如 `Ch/`、`BG024J/` 这类目录名完全由填的 `bian_hao_` 决定（生产库里存在 `BG024J` 与 `Ch090A` 两种写法，都合法）。
