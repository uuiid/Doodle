# Maya DNA 解算节点 `doodle_dna_calib_node`

本文件说明 `doodle_dna_calib_node` 的创建、接线与使用方式。

它属于 Maya 节点，不是 HTTP 接口，因此不并入 [openapi.yaml](openapi.yaml) 的 `paths:`，与 [maya_commands.md](maya_commands.md) 同为独立文档。

---

## 1. 它解决什么问题

面部捕捉绑定（如 `Ch001F_rig_zsf.ma`）原本由 Epic 官方节点 `MetaHumanDNACalib` 驱动骨架，该节点有 251 个数组输入与 7560 个数组输出。

官方节点每次求值都会遍历全部 251 个输入元素，在批量驱动时脏传播开销很大，拖动控制器会明显卡顿。

本节点把 DNA 解算搬到插件内部自己完成：

| 环节 | 官方节点 | 本节点 |
| --- | --- | --- |
| DNA 解算库 | 官方内置 | RigLogic（开源，编译期链接） |
| 输入存储 | 251 个 Maya 数组元素 | 内存中直接传递，只写 174 个 GUI 控制值 |
| 输出粒度 | 7560 个数组元素 | 7560 个数组元素（与官方索引对齐） |

它**完全替代**官方 `MetaHumanDNACalib`，解算结果与官方一致（中性姿态误差 0）。

---

## 2. 完整链路

```
控制器（ctrl*）
    │  g_ctrl[0..53] + semantic[0..14]
    ▼
doodle_dna_calib_node      系数矩阵换算成 174 个 DNA GUI 值，再经 RigLogic 解算
    │  output_join_transforms / rotations / scales
    ▼
FACIAL_* 关节 → skinCluster → 网格
```

系数矩阵默认编译在插件里（见 5.2–5.3 通道表），按控制器取值的正负分成两套；运行期可通过 `doodle_face_map_fit` 命令用样本覆盖，见第 12 节。

---

## 3. 加载插件

节点由 Maya 插件注册，必须先加载插件。需要同时设置两个环境变量：

```python
import os

build = r"E:\\build\\master\\Ninja_RelWithDebInfo"
os.environ["MAYA_MODULE_PATH"] = build + r"\\plug\\maya"

import maya.cmds as cmds
cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)
```

- `MAYA_MODULE_PATH` 指向 `<build>/<分支>/Ninja_RelWithDebInfo/plug/maya`，用于找到 `doodle.mod` 与 `plug-ins` 目录。
- `PATH` 需要包含 `<build>/<分支>/Ninja_RelWithDebInfo/bin`，插件依赖的 DLL 在该目录。该变量必须在**启动 Maya 之前**设置好。
- 只设 `MAYA_MODULE_PATH` 而缺 `PATH` 时，`loadPlugin` 会静默失败，之后 `createNode` 报「未知节点类型」。

---

## 4. 创建节点

```python
node = cmds.createNode("doodle_dna_calib_node", name="doodle_dna_calib1")
```

创建后**必须先设置 DNA 文件路径**，否则节点不产出任何数据：

```python
cmds.setAttr(node + ".dna_file_path", r"D:/dna/Ch2000A/head_06.dna", type="string")
```

节点是纯 `kDependNode`（无 DAG 变换），不显示在视口，仅用于数据换算。

> 文件路径**只能在创建后设置一次**。之后再改会直接报错，需要删除节点重新创建。

---

## 5. 属性

节点共 11 个业务属性：

| 属性 | 短名 | 类型 | 方向 | 说明 |
| --- | --- | --- | --- | --- |
| `dna_file_path` | `dna_p` | `string` | 输入 | DNA 文件路径，只读一次 |
| `gui_control_list` | `gui_cl` | `double` 数组 | 输入 | DNA GUI 控制值，174 个 |
| `g_ctrl` | `gct` | `double` 数组 | 输入 | 简单绑定控制器分量，**54** 个 |
| `semantic` | `sem` | `double` 数组 | 输入 | 音素通道，**15** 个 |
| `use_face_map` | `ufm` | `bool` | 输入 | `true` 走映射模式，`false` 直读 `gui_control_list` |
| `face_map_samples` | `fms` | 复合数组 | 输入 | 拟合样本，见第 12 节 |
| `face_map_coef` | `fmc` | `double` 数组 | 输入 | 覆盖用的系数矩阵，24012 个（正向 12006 + 负向 12006）；空则用编译期默认值 |
| `output_join_transforms` | `out_jt` | `double` 数组 | 输出 | 关节平移，7560 个 |
| `output_join_rotations` | `out_jr` | `angle` 数组 | 输出 | 关节旋转，7560 个 |
| `output_join_scales` | `out_js` | `double` 数组 | 输出 | 关节缩放，7560 个 |
| `output_blendshape_weights` | `out_bsw` | `float` 数组 | 输出 | 混合变形权重，782 个 |

### 5.1 两种输入模式

`gui_control_list` 与 `g_ctrl`/`semantic` 是**互斥**的两条输入通路，由布尔属性 `use_face_map` 显式切换：

| 模式 | `use_face_map` | 输入值来源 |
| --- | --- | --- |
| 映射模式（默认） | `true` | 用 `g_ctrl` + `semantic` 经系数矩阵换算成 174 个 GUI 值 |
| 直接模式 | `false` | 直接把 `gui_control_list` 的值当作 DNA GUI 控制值 |

```python
cmds.setAttr(node + ".use_face_map", False)   # 切到直接模式
```

**接控制器时用映射模式**（默认值，无需设置），通道定义见 5.2–5.3。直接模式留给外部已算出 174 个 GUI 值的场景。

直接模式下要给某个下标填值时，先用命令查出它对应哪个通道：

```python
cmds.select(node)
names = cmds.doodle_dna_gui_names()      # 174 个名称，下标与 gui_control_list 一一对应
print(names[0])                          # CTRL_L_brow_down.ty
```

命令说明见 [maya_commands.md](maya_commands.md) 的 `doodle_dna_gui_names`。

映射模式下想知道节点**实际下发**了哪 174 个值，用 `doodle_dna_gui_value`：

```python
cmds.select(node)
values = cmds.doodle_dna_gui_value()     # 174 个值，下标与 gui_control_list 一一对应
```

它返回的数值与节点 `compute` 内下发给 RigLogic 的完全相同（共用 `calc_gui_values()`），可直接与 `doodle_dna_gui_names` 的返回值按下标配对。命令说明见 [maya_commands.md](maya_commands.md) 的 `doodle_dna_gui_value`。

> **接线前先核对目标场景里是否存在同名属性。** 通道表里的控制器名来自 G（简单绑定源）。目标场景（如 `Ch001F_rig_zsf_ma`）若缺少某个属性，该通道静默失效——不会报错，但对应表情不会动。已知缺失见 5.6。

### 5.2 `g_ctrl` 通道对照表（54 个，索引 0–53）

索引即数组下标，顺序固定。误差列记录早期自动拟合结果，不代表当前绑定组校准后的误差。`—` 表示没有自动拟合数据。

| 索引 | 控制器 | 属性 | 拟合误差 | 索引 | 控制器 | 属性 | 拟合误差 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | `ctrlBrow_L` | `outerUpDown` | 0.687 | 26 | `ctrlEye_R` | `iris` | 0.764 |
| 1 | `ctrlBrow_L` | `squeeze` | 0.737 | 27 | `ctrlEye_R` | `pupil` | 0.850 |
| 2 | `ctrlBrow_L` | `translateX` | 0.714 | 28 | `ctrlEye_R` | `squint` | 0.720 |
| 3 | `ctrlBrow_L` | `translateY` | 0.578 | 29 | `ctrlEye_R` | `translateX` | 0.165 |
| 4 | `ctrlBrow_R` | `outerUpDown` | 0.700 | 30 | `ctrlEye_R` | `translateY` | 0.354 |
| 5 | `ctrlBrow_R` | `squeeze` | 0.733 | 31 | `ctrlMouthCorner_L` | `translateX` | 0.404 |
| 6 | `ctrlBrow_R` | `translateX` | 0.725 | 32 | `ctrlMouthCorner_L` | `translateY` | 0.354 |
| 7 | `ctrlBrow_R` | `translateY` | 0.588 | 33 | `ctrlMouthCorner_R` | `translateX` | 0.404 |
| 8 | `ctrlCheek_L` | `translateX` | 0.531 | 34 | `ctrlMouthCorner_R` | `translateY` | 0.349 |
| 9 | `ctrlCheek_L` | `translateY` | 0.445 | 35 | `ctrlMouth_M` | `jawForward` | 0.686 |
| 10 | `ctrlCheek_R` | `translateX` | 0.528 | 36 | `ctrlMouth_M` | `jawSide` | 0.534 |
| 11 | `ctrlCheek_R` | `translateY` | 0.464 | 37 | `ctrlMouth_M` | `lipSide` | 0.322 |
| 12 | `ctrlEmotions_M` | `angry` | 0.523 | 38 | `ctrlMouth_M` | `lowerPress` | 0.569 |
| 13 | `ctrlEmotions_M` | `contempt` | 0.395 | 39 | `ctrlMouth_M` | `lowerPucker` | 0.479 |
| 14 | `ctrlEmotions_M` | `disgust` | 0.480 | 40 | `ctrlMouth_M` | `lowerRoll` | 0.468 |
| 15 | `ctrlEmotions_M` | `fear` | 0.230 | 41 | `ctrlMouth_M` | `lowerSqueeze` | 0.518 |
| 16 | `ctrlEmotions_M` | `happy` | 0.374 | 42 | `ctrlMouth_M` | `upperPress` | 0.570 |
| 17 | `ctrlEmotions_M` | `sad` | 0.475 | 43 | `ctrlMouth_M` | `upperPucker` | 0.496 |
| 18 | `ctrlEmotions_M` | `surprise` | 0.214 | 44 | `ctrlMouth_M` | `upperRoll` | 0.500 |
| 19 | `ctrlEye_L` | `blink` | 0.493 | 45 | `ctrlMouth_M` | `upperSqueeze` | 0.605 |
| 20 | `ctrlEye_L` | `iris` | 0.773 | 46 | `ctrlMouth_M` | `translateX` | 0.405 |
| 21 | `ctrlEye_L` | `pupil` | 0.837 | 47 | `ctrlMouth_M` | `translateY` | 0.368 |
| 22 | `ctrlEye_L` | `squint` | 0.733 | 48 | `ctrlNose_L` | `translateX` | 0.958 |
| 23 | `ctrlEye_L` | `translateX` | 0.228 | 49 | `ctrlNose_L` | `translateY` | 0.578 |
| 24 | `ctrlEye_L` | `translateY` | 0.345 | 50 | `ctrlNose_R` | `translateX` | 0.946 |
| 25 | `ctrlEye_R` | `blink` | 0.501 | 51 | `ctrlNose_R` | `translateY` | 0.564 |
| 52 | `ctrlEye_L` | `wide` | — | 53 | `ctrlEye_R` | `wide` | — |

**瞪大眼**：将左右控制器的 `wide` 属性分别接到 `g_ctrl[52]` 和 `g_ctrl[53]`，源属性范围设为 `0–10`。节点不自动创建控制器或接线。

| 输入 | DNA GUI 目标 | 正向权重 | 负向权重 |
| --- | --- | --- | --- |
| `g_ctrl[52]` | `gui_control_list[10]`（`CTRL_L_eye_blink.ty`） | -0.1 | 0 |
| `g_ctrl[53]` | `gui_control_list[11]`（`CTRL_R_eye_blink.ty`） | -0.1 | 0 |

默认矩阵中，每个 `wide` 只影响同侧眼睛。单独输入 `0 / 5 / 10` 时，目标 GUI 值为 `0 / -0.5 / -1`。`blink` 的正向权重仍为 `+0.1`，两者与情绪等其他通道先相加，再截断到 `[-1, 1]`。例如同侧 `blink=5`、`wide=5` 且其他输入为零时，结果为 `0`。

### 5.3 `semantic` 通道对照表（15 个，索引 0–14）

音素仍连接 `semantic[0..14]`，在正、负两套矩阵中均对应第 54–68 行（从 0 起算）。

| 索引 | 控制器 | 属性 | 拟合误差 | 索引 | 控制器 | 属性 | 拟合误差 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | `ctrlPhonemes_M` | `aaa` | 0.063 | 8 | `ctrlPhonemes_M` | `ohh` | 0.290 |
| 1 | `ctrlPhonemes_M` | `ahh` | 0.204 | 9 | `ctrlPhonemes_M` | `rrr` | 0.222 |
| 2 | `ctrlPhonemes_M` | `eh` | 0.040 | 10 | `ctrlPhonemes_M` | `ssh` | 0.044 |
| 3 | `ctrlPhonemes_M` | `fff` | 0.135 | 11 | `ctrlPhonemes_M` | `sss` | 0.058 |
| 4 | `ctrlPhonemes_M` | `iee` | 0.372 | 12 | `ctrlPhonemes_M` | `tth` | 0.248 |
| 5 | `ctrlPhonemes_M` | `jaw` | — | 13 | `ctrlPhonemes_M` | `uuu` | 0.076 |
| 6 | `ctrlPhonemes_M` | `lip` | — | 14 | `ctrlPhonemes_M` | `www` | 0.085 |
| 7 | `ctrlPhonemes_M` | `mbp` | 0.255 |  |  |  |  |

### 5.4 不可映射的通道

以下通道在 G（简单绑定源）里没有形变，无法生成系数，连接后不产生效果：

| 通道 | 原因 |
| --- | --- |
| `ctrlPhonemes_M.jaw` | G 中置 1 时网格零位移，属于驱动参数而非形变源 |
| `ctrlPhonemes_M.lip` | 同上 |

### 5.5 输入数组不需要预先设置大小

`gui_control_list`、`g_ctrl`、`semantic` 都**不要求预先 `setAttr` 建满**。未连接的元素按 `0` 参与计算。

输出数组由节点在计算时生成，长度固定。

### 5.6 目标场景缺属性时的表现

通道表基于 G 的 `ctrlBox` 层级生成。接到另一个场景时，同名控制器可能缺属性，导致该通道**静默失效**（`connectAttr` 找不到目标属性）。实测 `Ch001F_rig_zsf_ma` 上：

| 通道 | 目标场景状况 | 影响 |
| --- | --- | --- |
| `ctrlEye_L/R.iris` | 无该属性 | 虹膜控制失效 |
| `ctrlEye_L/R.pupil` | 无该属性 | 瞳孔控制失效 |
| `ctrlPhonemes_M.jaw` | 无该属性，且 G 中零位移 | 无影响 |
| `ctrlPhonemes_M.lip` | 无该属性，且 G 中零位移 | 无影响 |

原场景曾接入 61 个通道。新增的两个 `wide` 需要单独接线；缺少某个通道时保留其下标，不要将后续输入前移。

> 反过来，目标场景可能有本映射**不认识**的控制器（如旧的 `ctrlPhonemes_M.gk` / `lntd` / `schwa`）。它们不在 69 个通道内，接了也不会被驱动。


---

## 6. 输出索引规则

三个输出数组（`transforms` / `rotations` / `scales`）**共享同一套索引**：

```
索引 = 关节序号 × 9 + 属性序号
```

属性序号固定为：

| 属性序号 | 含义 | 所在输出数组 |
| --- | --- | --- |
| 0 / 1 / 2 | 平移 X / Y / Z | `output_join_transforms` |
| 3 / 4 / 5 | 旋转 X / Y / Z | `output_join_rotations` |
| 6 / 7 / 8 | 缩放 X / Y / Z | `output_join_scales` |

例如 `FACIAL_C_NeckB` 是第 26 号关节时：

```python
FACIAL_C_NeckB.translateX  ← output_join_transforms[234]   # 26*9 + 0
FACIAL_C_NeckB.translateY  ← output_join_transforms[235]   # 26*9 + 1
FACIAL_C_NeckB.translateZ  ← output_join_transforms[236]   # 26*9 + 2
FACIAL_C_NeckB.rotateX     ← output_join_rotations[237]    # 26*9 + 3
FACIAL_C_NeckB.rotateY     ← output_join_rotations[238]    # 26*9 + 4
FACIAL_C_NeckB.rotateZ     ← output_join_rotations[239]    # 26*9 + 5
FACIAL_C_NeckB.scaleX      ← output_join_scales[240]       # 26*9 + 6
FACIAL_C_NeckB.scaleY      ← output_join_scales[241]       # 26*9 + 7
FACIAL_C_NeckB.scaleZ      ← output_join_scales[242]       # 26*9 + 8
```

> **重要**：节点输出的关节顺序与 DNA 文件里的关节顺序一致（共 870 个），**不是**场景里 `FACIAL_*` 骨骼的排列顺序。接线前必须先建立「DNA 关节序号 → 场景关节」的对应表，见第 7 节。

旋转输出是 `angle` 类型，Maya 内部按弧度处理，**直接连到关节的 `rotateX/Y/Z` 即可，不要再乘 `π/180`**。

---

## 7. 接线方式

### 7.1 我们的索引与官方 `Output_Joints` 的对应关系

**两边的索引体系不同，不能直接用官方索引。**

| 项目 | 官方 `MetaHumanDNACalib.Output_Joints` | 本节点 `output_join_*` |
| --- | --- | --- |
| 数组长度 | 7560（= 840 关节 × 9） | 各 2610（= 870 关节 × 3） |
| 序号 0 对应 | `FACIAL_C_NeckB` | `spine_04`（身体骨骼，不接线） |
| 有效关节范围 | 0 – 839 | 26 – 869 |
| 排序依据 | 场景里 `FACIAL_*` 骨骼的排列 | DNA 文件里的关节顺序 |

两者是**严格单调的一一映射**，主体为恒定偏移：

```
官方序号 = DNA 序号 - 26
```

实测有 **2 处断裂**，因为 DNA 里有 4 个关节在场景中不存在：

| DNA 序号 | 官方序号 | 说明 |
| --- | --- | --- |
| 0 – 25 | —— | `spine_04`、`upperarm_l` 等身体骨骼，不映射 |
| 51 → 54 | 25 → 26 | DNA 的 52、53 被跳过 |
| 83 → 86 | 55 → 56 | DNA 的 84、85 被跳过 |
| 其余 | 连续 | —— |

合计跳过 30 个 DNA 关节（26 个身体骨骼 + 4 个中间跳过），剩 840 个与官方一致。

> **结论**：接线后两边驱动的场景关节完全相同（实测 840/840 一致，中性姿态顶点差 `0.000000`），只是编号体系不同。**不要用官方索引去查我们的输出**，必须按下面的映射走。

本仓库的完整映射表见 [附录 A](#附录-adna-关节名表870-个)，其中「场景序号」列就是官方 `Output_Joints` 的索引。

### 7.2 建立「DNA 关节序号 → 场景关节」映射

DNA 有 870 个关节，场景里 `FACIAL_*` 骨骼有 840 个。映射按**关节名字**匹配得到。

最省事的做法是**查附录 A 的表**。若要在运行时生成，可从现有场景反推——官方 `MetaHumanDNACalib` 已经把 840 个 `FACIAL_*` 关节接好了：

```python
official = "MetaHumanDNACalib"

# 1) 读官方输出：取每个关节的 translateX 输出连到了哪些关节
official_joint_names = []
for k in range(0, 7560, 9):
    src = cmds.listConnections("%s.Output_Joints[%d]" % (official, k),
                               source=False, destination=True, plugs=True) or []
    official_joint_names.append(src[0].split(".")[0].split("|")[-1] if src else None)

# 2) dna_names 为 DNA 关节名表（870 个，顺序与 DNA 一致，见附录 A 的「关节名」列）
dna_to_scene = {}
for dna_i, nm in enumerate(dna_names):
    if nm in official_joint_names:
        dna_to_scene[dna_i] = official_joint_names.index(nm)
```

得到 `dna_to_scene` 后即可逐关节接线。注意 `official_joint_names` 只存了短名（`|` 之后的部分），实际接线要用完整的 DAG 路径，见 7.4。

### 7.3 先断开官方节点的连接

场景里原有连接来自 `MetaHumanDNACalib.Output_Joints`，**必须先断开**，否则目标插头已有来源，`connectAttr` 会失败或冲突。

要注意旋转类输出**不是直连关节**，而是经 `unitConversion` 中转：

```
Output_Joints[3] → unitConversion2640.input → (×π/180) → FACIAL_C_NeckB.rotateX
```

所以断开时要分辨两种连接：

```python
for k in range(7560):
    dst = cmds.listConnections("%s.Output_Joints[%d]" % (official, k),
                               source=False, destination=True, plugs=True) or []
    for d in dst:
        if cmds.nodeType(d.split(".")[0]) == "unitConversion":
            # 旋转中转：断它下游那个真正的关节插头
            conv = d.split(".")[0]
            joint_plug = cmds.listConnections(conv + ".output",
                                              source=False, destination=True, plugs=True)[0]
            cmds.disconnectAttr(conv + ".output", joint_plug)
        else:
            # 平移/缩放：直接断
            src = cmds.listConnections(d, source=True, destination=False, plugs=True)[0]
            cmds.disconnectAttr(src, d)
```

### 7.4 逐关节连接

平移与缩放直接连关节的 `translate*` / `scale*`。

**旋转要特殊处理**：官方是「度 → `unitConversion`（×π/180）→ 关节（弧度）」，而我们的 `output_join_rotations` 是 `angle` 类型、已经是正确单位，因此**必须绕过 `unitConversion`，直接连到它下游的关节插头**。若连到 `unitConversion.input` 就会被再乘一次 π/180，旋转缩小 57 倍。

```python
for dna_j, official_idx in dna_to_scene.items():
    base = dna_j * 9                      # 我们的索引 = DNA 关节序号 × 9 + 属性序号
    joints = official_groups[official_idx]  # 该关节 9 个属性各自的插头

    for a, axis in ((0, "X"), (1, "Y"), (2, "Z")):
        cmds.connectAttr("%s.output_join_transforms[%d]" % (node, base + a),
                         joints[a], force=True)
    for a, axis in ((3, "X"), (4, "Y"), (5, "Z")):
        cmds.connectAttr("%s.output_join_rotations[%d]" % (node, base + a),
                         joints[a], force=True)      # 已跳过 unitConversion 的关节插头
    for a, axis in ((6, "X"), (7, "Y"), (8, "Z")):
        cmds.connectAttr("%s.output_join_scales[%d]" % (node, base + a),
                         joints[a], force=True)
```

其中 `joints[a]` 是该关节第 `a` 个属性真正要连的那个插头：

- 属性 0/1/2、6/7/8（平移、缩放）→ 关节本身的 `translateX/Y/Z`、`scaleX/Y/Z`
- 属性 3/4/5（旋转）→ `unitConversion.output` 的下游（即关节的 `rotateX/Y/Z`）

接线完成后应得到 **7560 条连接**（840 关节 × 9 属性）。

### 7.5 混合变形（可选）

`output_blendshape_weights` 输出 782 个权重。若场景使用 `blendShape` 节点驱动表情，可连到对应的 `weight[0..781]`。不接也不影响关节驱动。

### 7.6 完整接线函数

把 7.1–7.4 合成一个可直接调用的函数。它在内部完成「读官方关节名 → 建映射 → 断开官方连接 → 逐关节接线」全过程：

```python
def connect_dna_calib(node, official="MetaHumanDNACalib", dna_names=None):
    """把 dna_calib_node 的输出接到场景的 FACIAL_* 关节上。

    node       : doodle_dna_calib_node 节点名
    official   : 场景里原有的官方 MetaHumanDNACalib 节点名
    dna_names  : DNA 关节名表（870 个，顺序与 DNA 一致），来自附录 A「关节名」列；
                 传 None 时只用「官方序号 = DNA 序号 - 26」的近似规则，会漏掉 4 个跳过项
    """
    import maya.cmds as cmds

    # --- 1) 读官方每个关节的 9 个下游插头，并记录短名 ---
    groups = {}      # 官方关节序号 -> {属性序号: 该属性最终要连的插头}
    names = {}       # 官方关节序号 -> 关节短名
    n_conv = 0

    for k in range(7560):
        g, a = divmod(k, 9)
        dst = cmds.listConnections("%s.Output_Joints[%d]" % (official, k),
                                   source=False, destination=True, plugs=True) or []
        if not dst:
            continue
        d = dst[0]
        if cmds.nodeType(d.split(".")[0]) == "unitConversion":
            conv = d.split(".")[0]
            joint_plug = (cmds.listConnections(conv + ".output", source=False,
                                               destination=True, plugs=True) or [None])[0]
            if not joint_plug:
                continue
            groups.setdefault(g, {})[a] = joint_plug
            if a == 3:
                names[g] = joint_plug.split(".")[0].split("|")[-1]
            n_conv += 1
        else:
            groups.setdefault(g, {})[a] = d
            if a == 0:
                names[g] = d.split(".")[0].split("|")[-1]

    # --- 2) 建 DNA 关节序号 -> 官方关节序号 映射 ---
    by_name = {}
    for g, nm in names.items():
        by_name.setdefault(nm, g)

    dna_to_official = {}
    if dna_names is not None:
        for dna_j, nm in enumerate(dna_names):
            if nm in by_name:
                dna_to_official[dna_j] = by_name[nm]
    else:
        # 无名字表时的近似：官方序号 = DNA 序号 - 26
        for dna_j in range(26, 26 + len(groups)):
            if (dna_j - 26) in groups:
                dna_to_official[dna_j] = dna_j - 26

    # --- 3) 断开官方输出 ---
    for k in range(7560):
        for d in cmds.listConnections("%s.Output_Joints[%d]" % (official, k),
                                      source=False, destination=True, plugs=True) or []:
            if cmds.nodeType(d.split(".")[0]) == "unitConversion":
                conv = d.split(".")[0]
                for jp in cmds.listConnections(conv + ".output", source=False,
                                               destination=True, plugs=True) or []:
                    cmds.disconnectAttr(conv + ".output", jp)
            else:
                src = cmds.listConnections(d, source=True, destination=False, plugs=True) or []
                if src:
                    cmds.disconnectAttr(src[0], d)

    # --- 4) 逐关节接线 ---
    ATTRS = {0: "output_join_transforms", 1: "output_join_transforms", 2: "output_join_transforms",
             3: "output_join_rotations",  4: "output_join_rotations",  5: "output_join_rotations",
             6: "output_join_scales",     7: "output_join_scales",     8: "output_join_scales"}

    n_ok = n_fail = 0
    for dna_j, off_g in dna_to_official.items():
        base = dna_j * 9
        plugs = groups.get(off_g) or {}
        for a in range(9):
            jp = plugs.get(a)
            if not jp:
                continue
            try:
                cmds.connectAttr("%s.%s[%d]" % (node, ATTRS[a], base + a), jp, force=True)
                n_ok += 1
            except Exception:
                n_fail += 1

    return {"mapped_joints": len(dna_to_official), "connected": n_ok, "failed": n_fail}
```

调用：

```python
# dna_names 从附录 A 抄出（870 个关节名），或运行时从 RDF 解析
result = connect_dna_calib(dc, dna_names=dna_names)
print(result)   # {'mapped_joints': 840, 'connected': 7560, 'failed': 0}
```

**预期结果**：`mapped_joints=840`、`connected=7560`、`failed=0`。

接线后必须做一次中性自检：把 `gui_control_list` / `g_ctrl` / `semantic` 全部置 0，网格应与场景原始姿态**完全一致**（实测顶点最大差 `0.000000`）。不一致说明映射错位。

---

## 8. 完整流程

```python
import maya.cmds as cmds

cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)

dc = cmds.createNode("doodle_dna_calib_node", name="doodle_dna_calib1")
cmds.setAttr(dc + ".dna_file_path", r"D:/dna/Ch2000A/head_06.dna", type="string")

# 1) 控制器 → dna_calib_node（54 + 15 个输入，见 5.2–5.3 通道表）
for i, (ctrl, attr) in enumerate(g_ctrl_sources):
    cmds.connectAttr("%s.%s" % (ctrl, attr), "%s.g_ctrl[%d]" % (dc, i), force=True)
for i, (ctrl, attr) in enumerate(semantic_sources):
    cmds.connectAttr("%s.%s" % (ctrl, attr), "%s.semantic[%d]" % (dc, i), force=True)

# 2) dna_calib_node → 关节（见第 7 节）
```

---

## 9. 节点不会自动触发求值

Maya 的依赖图只计算**被下游请求**的属性。如果三个输出一个都没接，节点从不执行，读到的全是 0。

至少接一路输出，例如：

```python
cmds.connectAttr("%s.output_join_transforms[0]" % dc, "someNode.someAttr")
```

接满 7560 路后自然每帧都求值，无需额外处理。

---

## 10. 与官方节点的差异

| 项目 | 说明 |
| --- | --- |
| 解算结果 | 与官方一致。中性姿态在四个网格（头 / 牙 / 左眼 / 右眼）上的顶点最大差为 `0.000000` |
| 输入通道 | 官方 251 个 FACS 语义输入；本节点 174 个 DNA GUI 控制值，或 69 个控制器通道（54 + 15）经系数矩阵映射 |
| FACS 面板 | 依赖官方节点，本节点不支持 |
| 关节顺序 | 与 DNA 一致（870 个），需要按名字映射到场景的 840 个 `FACIAL_*` 关节 |

---

## 11. 常见问题

**`createNode` 报「未知节点类型」**
插件没加载成功。检查第 3 节的两个环境变量；`PATH` 尤其容易漏。

**输出全是 0**
按顺序排查：
1. `dna_file_path` 是否已设、路径是否存在；
2. 三个输出是否至少接了一路（见第 9 节）；
3. 输入是否全为 0。

**改了 `dna_file_path` 报错**
路径只能设置一次。删除节点重建。

**接了输入但网格不动**
关节接线漏了，或映射表算错了关节序号。先用中性姿态验证：把输入全置 0，网格应与场景原始姿态完全一致，若不一致说明映射错位。

**关节数值对但方向不对**
旋转输出是 `angle` 类型，直接连关节即可。若中途经过了 `unitConversion`，会被二次换算（`π/180`）导致旋转缩小 57 倍。

---

## 12. 用样本修正映射矩阵

系数矩阵默认编译在插件里。若某条通道的实际效果不满意，可以用「单通道样本」重算该通道对应方向的系数行，不需要重新编译。

### 12.1 原理

两套矩阵各有 69 行、174 列。输入的符号决定使用哪套矩阵，权重本身可以是负值。例如 `wide` 输入为正，取正向矩阵中的 `-0.1`。

```
gui[i] = clamp( Σ_c ( coef_pos[c][i] · max(ctrl[c], 0) + coef_neg[c][i] · max(-ctrl[c], 0) ), -1, 1 )
```

- `ctrl ≥ 0` 走 `coef_pos`
- `ctrl < 0` 走 `coef_neg`（作用在 `|ctrl|` 上）
- 两者互斥，不会同时累加

正负方向的形变在简单绑定里通常是**两套完全不同的表情**（例如嘴角上提 vs 下垂），而不是镜像。实测 `ctrlCheek_L.translateX` 正负两组顶点位移的差范数达 22.4，因此必须分开拟合。

### 12.2 样本属性 `face_map_samples`

复合属性数组，每个元素三个子属性：

| 子属性 | 短名 | 类型 | 含义 |
| --- | --- | --- | --- |
| `face_map_sample_channel` | `fmsch` | `string` | 通道名，必须是 5.2–5.3 表里的名字 |
| `face_map_sample_value` | `fmsv` | `double` | 该通道的取值（**不能为 0**；正负决定写入哪一组系数） |
| `face_map_sample_gui` | `fmsg` | `double` 数组 | 该通道单独取此值时的 174 个 GUI 值 |

**样本语义是严格的单通道**：填入的 `gui` 必须是「只有这一条通道非零、其余全 0」时的结果。命令会按 `gui / |value|` 反解系数并校验落在 `[-1, 1]` 内，越界直接报错。同一通道有多条样本时按最小二乘拟合，见 [maya_commands.md](maya_commands.md) 的「计算规则」。

```python
base = node + ".face_map_samples[0]"
cmds.setAttr(base + ".face_map_sample_channel", "ctrlMouth_M.lowerPress", type="string")
cmds.setAttr(base + ".face_map_sample_value", 1.0)
for k in range(174):
    cmds.setAttr("%s.face_map_sample_gui[%d]" % (base, k), gui_values[k])
```

`face_map_sample_value` 的符号决定写入哪一组：正值写 `coef_pos`，负值写 `coef_neg`。

### 12.3 执行拟合

选中节点后调用：

```python
cmds.select(node)
cmds.doodle_face_map_fit()
```

命令做的事：

1. 读 `face_map_samples` 的全部样本
2. 逐条校验：值为 0 报错；`gui` 分量数 ≠ 174 报错；通道名不在表里报错
3. 按 `value` 的符号把样本分到正、负两组
4. 每组以对应的编译期默认矩阵为基础，按通道分组做最小二乘 `coef = Σ(gui·|value|) / Σ(value²)`
5. 校验结果落在 `[-1, 1]` 内，越界报错
6. 写入 `face_map_coef[0..24011]`：`[0..12005]` 是正向，`[12006..24011]` 是负向

`face_map_coef` 随场景保存。旧版覆盖矩阵不迁移，元素数不足 24012 时使用默认权重。如需保留手工调整，请用原样本重新拟合。

验证拟合结果可以读节点实际下发的值：

```python
cmds.select(node)
values = cmds.doodle_dna_gui_value()     # 174 个值
```

它走的是与 `compute` 完全相同的 `calc_gui_values()`，也自动考虑 `face_map_coef` 覆盖，因此能直接看出新矩阵生效后的效果。

### 12.4 恢复默认

清空 `face_map_coef`：

```python
for i in range(24012):
    cmds.removeMultiInstance(node + ".face_map_coef[%d]" % i, b=True)
```

元素数少于 24012 时节点自动退回编译期默认矩阵。

### 12.5 注意

- 每次拟合从默认矩阵开始，未提供样本的通道及方向采用默认权重
- 正负两组互不影响：只给正向样本时，负向仍用编译期默认值
- 恢复默认后样本属性仍在，可再次调用 `doodle_face_map_fit`
- 原始矩阵与各通道的拟合误差见 5.2–5.3 的误差列，优先修正误差大的通道（如 `ctrlNose_L/R.translateX` 0.95、`ctrlEye_L/R.pupil` 0.85）
- 部分通道在负方向上没有形变（`ctrlCheek_L/R.translateY`、`ctrlNose_L/R.translateY`），它们的负向系数全 0，属正常

---

## 附录 A：DNA 关节名表（870 个）

本表逐行对应 DNA 文件里的关节顺序，**行号即关节序号**，可直接用于第 7.1 节建立映射。

第 4 列为该关节在场景 `FACIAL_*` 骨骼中的位置；`—` 表示该关节在场景里不存在（身体骨骼，本场景不驱动），无需接线。

| 序号 | 关节名 | 场景序号 | 序号 | 关节名 | 场景序号 |
| --- | --- | --- | --- | --- | --- |
| 0 | `spine_04` | — | 435 | `FACIAL_R_12IPV_NoseUpper2` | 405 |
| 1 | `spine_05` | — | 436 | `FACIAL_L_12IPV_NoseUpper3` | 406 |
| 2 | `clavicle_pec_l` | — | 437 | `FACIAL_R_12IPV_NoseUpper3` | 407 |
| 3 | `clavicle_pec_r` | — | 438 | `FACIAL_L_12IPV_NoseUpper4` | 408 |
| 4 | `spine_04_latissimus_l` | — | 439 | `FACIAL_R_12IPV_NoseUpper4` | 409 |
| 5 | `spine_04_latissimus_r` | — | 440 | `FACIAL_L_12IPV_NoseUpper5` | 410 |
| 6 | `clavicle_l` | — | 441 | `FACIAL_R_12IPV_NoseUpper5` | 411 |
| 7 | `clavicle_out_l` | — | 442 | `FACIAL_L_12IPV_NoseUpper6` | 412 |
| 8 | `clavicle_scap_l` | — | 443 | `FACIAL_R_12IPV_NoseUpper6` | 413 |
| 9 | `upperarm_l` | — | 444 | `FACIAL_L_NasolabialBulge1` | 414 |
| 10 | `upperarm_correctiveRoot_l` | — | 445 | `FACIAL_R_NasolabialBulge1` | 415 |
| 11 | `upperarm_out_l` | — | 446 | `FACIAL_L_12IPV_NasolabialB13` | 416 |
| 12 | `upperarm_fwd_l` | — | 447 | `FACIAL_R_12IPV_NasolabialB13` | 417 |
| 13 | `upperarm_in_l` | — | 448 | `FACIAL_L_12IPV_NasolabialB14` | 418 |
| 14 | `upperarm_bck_l` | — | 449 | `FACIAL_R_12IPV_NasolabialB14` | 419 |
| 15 | `clavicle_r` | — | 450 | `FACIAL_L_12IPV_NasolabialB15` | 420 |
| 16 | `clavicle_out_r` | — | 451 | `FACIAL_R_12IPV_NasolabialB15` | 421 |
| 17 | `clavicle_scap_r` | — | 452 | `FACIAL_L_NasolabialBulge` | 422 |
| 18 | `upperarm_r` | — | 453 | `FACIAL_L_NasolabialBulge2` | 423 |
| 19 | `upperarm_correctiveRoot_r` | — | 454 | `FACIAL_L_NasolabialBulge3` | 424 |
| 20 | `upperarm_out_r` | — | 455 | `FACIAL_L_12IPV_NasolabialB1` | 425 |
| 21 | `upperarm_fwd_r` | — | 456 | `FACIAL_L_12IPV_NasolabialB2` | 426 |
| 22 | `upperarm_in_r` | — | 457 | `FACIAL_L_12IPV_NasolabialB3` | 427 |
| 23 | `upperarm_bck_r` | — | 458 | `FACIAL_L_12IPV_NasolabialB4` | 428 |
| 24 | `neck_01` | — | 459 | `FACIAL_L_12IPV_NasolabialB5` | 429 |
| 25 | `FACIAL_C_Neck1Root` | — | 460 | `FACIAL_L_12IPV_NasolabialB6` | 430 |
| 26 | `FACIAL_C_NeckB` | 0 | 461 | `FACIAL_L_12IPV_NasolabialB7` | 431 |
| 27 | `FACIAL_L_NeckB1` | 1 | 462 | `FACIAL_L_12IPV_NasolabialB8` | 432 |
| 28 | `FACIAL_R_NeckB1` | 2 | 463 | `FACIAL_L_12IPV_NasolabialB9` | 433 |
| 29 | `FACIAL_L_NeckB2` | 3 | 464 | `FACIAL_L_12IPV_NasolabialB10` | 434 |
| 30 | `FACIAL_R_NeckB2` | 4 | 465 | `FACIAL_L_12IPV_NasolabialB11` | 435 |
| 31 | `FACIAL_C_12IPV_NeckB1` | 5 | 466 | `FACIAL_L_12IPV_NasolabialB12` | 436 |
| 32 | `FACIAL_C_12IPV_NeckB2` | 6 | 467 | `FACIAL_R_NasolabialBulge` | 437 |
| 33 | `FACIAL_L_12IPV_NeckB3` | 7 | 468 | `FACIAL_R_NasolabialBulge2` | 438 |
| 34 | `FACIAL_R_12IPV_NeckB3` | 8 | 469 | `FACIAL_R_NasolabialBulge3` | 439 |
| 35 | `FACIAL_L_12IPV_NeckB4` | 9 | 470 | `FACIAL_R_12IPV_NasolabialB1` | 440 |
| 36 | `FACIAL_R_12IPV_NeckB4` | 10 | 471 | `FACIAL_R_12IPV_NasolabialB2` | 441 |
| 37 | `FACIAL_L_12IPV_NeckB5` | 11 | 472 | `FACIAL_R_12IPV_NasolabialB3` | 442 |
| 38 | `FACIAL_R_12IPV_NeckB5` | 12 | 473 | `FACIAL_R_12IPV_NasolabialB4` | 443 |
| 39 | `FACIAL_L_12IPV_NeckB6` | 13 | 474 | `FACIAL_R_12IPV_NasolabialB5` | 444 |
| 40 | `FACIAL_R_12IPV_NeckB6` | 14 | 475 | `FACIAL_R_12IPV_NasolabialB6` | 445 |
| 41 | `FACIAL_L_12IPV_NeckB7` | 15 | 476 | `FACIAL_R_12IPV_NasolabialB7` | 446 |
| 42 | `FACIAL_R_12IPV_NeckB7` | 16 | 477 | `FACIAL_R_12IPV_NasolabialB8` | 447 |
| 43 | `FACIAL_C_NeckBackB` | 17 | 478 | `FACIAL_R_12IPV_NasolabialB9` | 448 |
| 44 | `FACIAL_L_NeckBackB` | 18 | 479 | `FACIAL_R_12IPV_NasolabialB10` | 449 |
| 45 | `FACIAL_R_NeckBackB` | 19 | 480 | `FACIAL_R_12IPV_NasolabialB11` | 450 |
| 46 | `FACIAL_C_12IPV_NeckBackB1` | 20 | 481 | `FACIAL_R_12IPV_NasolabialB12` | 451 |
| 47 | `FACIAL_C_12IPV_NeckBackB2` | 21 | 482 | `FACIAL_L_NasolabialFurrow` | 452 |
| 48 | `FACIAL_L_12IPV_NeckBackB1` | 22 | 483 | `FACIAL_R_NasolabialFurrow` | 453 |
| 49 | `FACIAL_R_12IPV_NeckBackB1` | 23 | 484 | `FACIAL_L_12IPV_NasolabialF1` | 454 |
| 50 | `FACIAL_L_12IPV_NeckBackB2` | 24 | 485 | `FACIAL_R_12IPV_NasolabialF1` | 455 |
| 51 | `FACIAL_R_12IPV_NeckBackB2` | 25 | 486 | `FACIAL_L_12IPV_NasolabialF2` | 456 |
| 52 | `neck_02` | — | 487 | `FACIAL_R_12IPV_NasolabialF2` | 457 |
| 53 | `FACIAL_C_Neck2Root` | — | 488 | `FACIAL_L_12IPV_NasolabialF3` | 458 |
| 54 | `FACIAL_C_AdamsApple` | 26 | 489 | `FACIAL_R_12IPV_NasolabialF3` | 459 |
| 55 | `FACIAL_C_12IPV_AdamsA1` | 27 | 490 | `FACIAL_L_12IPV_NasolabialF4` | 460 |
| 56 | `FACIAL_C_12IPV_AdamsA2` | 28 | 491 | `FACIAL_R_12IPV_NasolabialF4` | 461 |
| 57 | `FACIAL_L_NeckA1` | 29 | 492 | `FACIAL_L_12IPV_NasolabialF5` | 462 |
| 58 | `FACIAL_R_NeckA1` | 30 | 493 | `FACIAL_R_12IPV_NasolabialF5` | 463 |
| 59 | `FACIAL_L_NeckA2` | 31 | 494 | `FACIAL_L_12IPV_NasolabialF6` | 464 |
| 60 | `FACIAL_R_NeckA2` | 32 | 495 | `FACIAL_R_12IPV_NasolabialF6` | 465 |
| 61 | `FACIAL_L_NeckA3` | 33 | 496 | `FACIAL_L_12IPV_NasolabialF7` | 466 |
| 62 | `FACIAL_R_NeckA3` | 34 | 497 | `FACIAL_R_12IPV_NasolabialF7` | 467 |
| 63 | `FACIAL_L_12IPV_NeckA1` | 35 | 498 | `FACIAL_L_12IPV_NasolabialF8` | 468 |
| 64 | `FACIAL_R_12IPV_NeckA1` | 36 | 499 | `FACIAL_R_12IPV_NasolabialF8` | 469 |
| 65 | `FACIAL_L_12IPV_NeckA2` | 37 | 500 | `FACIAL_L_12IPV_NasolabialF9` | 470 |
| 66 | `FACIAL_R_12IPV_NeckA2` | 38 | 501 | `FACIAL_R_12IPV_NasolabialF9` | 471 |
| 67 | `FACIAL_L_12IPV_NeckA3` | 39 | 502 | `FACIAL_L_CheekLower` | 472 |
| 68 | `FACIAL_R_12IPV_NeckA3` | 40 | 503 | `FACIAL_L_CheekLower1` | 473 |
| 69 | `FACIAL_L_12IPV_NeckA4` | 41 | 504 | `FACIAL_L_CheekLower2` | 474 |
| 70 | `FACIAL_R_12IPV_NeckA4` | 42 | 505 | `FACIAL_L_12IPV_CheekL1` | 475 |
| 71 | `FACIAL_L_12IPV_NeckA5` | 43 | 506 | `FACIAL_L_12IPV_CheekL2` | 476 |
| 72 | `FACIAL_R_12IPV_NeckA5` | 44 | 507 | `FACIAL_L_12IPV_CheekL3` | 477 |
| 73 | `FACIAL_L_12IPV_NeckA6` | 45 | 508 | `FACIAL_L_12IPV_CheekL4` | 478 |
| 74 | `FACIAL_R_12IPV_NeckA6` | 46 | 509 | `FACIAL_R_CheekLower` | 479 |
| 75 | `FACIAL_C_NeckBackA` | 47 | 510 | `FACIAL_R_CheekLower1` | 480 |
| 76 | `FACIAL_L_NeckBackA` | 48 | 511 | `FACIAL_R_CheekLower2` | 481 |
| 77 | `FACIAL_R_NeckBackA` | 49 | 512 | `FACIAL_R_12IPV_CheekL1` | 482 |
| 78 | `FACIAL_C_12IPV_NeckBackA1` | 50 | 513 | `FACIAL_R_12IPV_CheekL2` | 483 |
| 79 | `FACIAL_C_12IPV_NeckBackA2` | 51 | 514 | `FACIAL_R_12IPV_CheekL3` | 484 |
| 80 | `FACIAL_L_12IPV_NeckBackA1` | 52 | 515 | `FACIAL_R_12IPV_CheekL4` | 485 |
| 81 | `FACIAL_R_12IPV_NeckBackA1` | 53 | 516 | `FACIAL_L_Ear` | 486 |
| 82 | `FACIAL_L_12IPV_NeckBackA2` | 54 | 517 | `FACIAL_L_Ear1` | 487 |
| 83 | `FACIAL_R_12IPV_NeckBackA2` | 55 | 518 | `FACIAL_L_Ear2` | 488 |
| 84 | `head` | — | 519 | `FACIAL_L_Ear3` | 489 |
| 85 | `FACIAL_C_FacialRoot` | — | 520 | `FACIAL_L_Ear4` | 490 |
| 86 | `FACIAL_C_Hair1` | 56 | 521 | `FACIAL_R_Ear` | 491 |
| 87 | `FACIAL_L_12IPV_Hair1` | 57 | 522 | `FACIAL_R_Ear1` | 492 |
| 88 | `FACIAL_R_12IPV_Hair1` | 58 | 523 | `FACIAL_R_Ear2` | 493 |
| 89 | `FACIAL_C_Hair2` | 59 | 524 | `FACIAL_R_Ear3` | 494 |
| 90 | `FACIAL_C_Hair3` | 60 | 525 | `FACIAL_R_Ear4` | 495 |
| 91 | `FACIAL_C_Hair4` | 61 | 526 | `FACIAL_C_Nose` | 496 |
| 92 | `FACIAL_C_Hair5` | 62 | 527 | `FACIAL_C_NoseLower` | 497 |
| 93 | `FACIAL_C_Hair6` | 63 | 528 | `FACIAL_L_NostrilThickness3` | 498 |
| 94 | `FACIAL_L_HairA1` | 64 | 529 | `FACIAL_R_NostrilThickness3` | 499 |
| 95 | `FACIAL_R_HairA1` | 65 | 530 | `FACIAL_C_12IPV_NoseL1` | 500 |
| 96 | `FACIAL_L_HairA2` | 66 | 531 | `FACIAL_C_12IPV_NoseL2` | 501 |
| 97 | `FACIAL_R_HairA2` | 67 | 532 | `FACIAL_C_NoseTip` | 502 |
| 98 | `FACIAL_L_HairA3` | 68 | 533 | `FACIAL_C_12IPV_NoseTip1` | 503 |
| 99 | `FACIAL_R_HairA3` | 69 | 534 | `FACIAL_C_12IPV_NoseTip2` | 504 |
| 100 | `FACIAL_L_HairA4` | 70 | 535 | `FACIAL_C_12IPV_NoseTip3` | 505 |
| 101 | `FACIAL_R_HairA4` | 71 | 536 | `FACIAL_L_12IPV_NoseTip1` | 506 |
| 102 | `FACIAL_L_HairA5` | 72 | 537 | `FACIAL_R_12IPV_NoseTip1` | 507 |
| 103 | `FACIAL_R_HairA5` | 73 | 538 | `FACIAL_L_12IPV_NoseTip2` | 508 |
| 104 | `FACIAL_L_HairA6` | 74 | 539 | `FACIAL_R_12IPV_NoseTip2` | 509 |
| 105 | `FACIAL_R_HairA6` | 75 | 540 | `FACIAL_L_12IPV_NoseTip3` | 510 |
| 106 | `FACIAL_L_HairB1` | 76 | 541 | `FACIAL_R_12IPV_NoseTip3` | 511 |
| 107 | `FACIAL_R_HairB1` | 77 | 542 | `FACIAL_L_Nostril` | 512 |
| 108 | `FACIAL_L_HairB2` | 78 | 543 | `FACIAL_L_NostrilThickness1` | 513 |
| 109 | `FACIAL_R_HairB2` | 79 | 544 | `FACIAL_L_NostrilThickness2` | 514 |
| 110 | `FACIAL_L_HairB3` | 80 | 545 | `FACIAL_L_12IPV_Nostril1` | 515 |
| 111 | `FACIAL_R_HairB3` | 81 | 546 | `FACIAL_L_12IPV_Nostril2` | 516 |
| 112 | `FACIAL_L_HairB4` | 82 | 547 | `FACIAL_L_12IPV_Nostril3` | 517 |
| 113 | `FACIAL_R_HairB4` | 83 | 548 | `FACIAL_L_12IPV_Nostril4` | 518 |
| 114 | `FACIAL_L_HairB5` | 84 | 549 | `FACIAL_L_12IPV_Nostril5` | 519 |
| 115 | `FACIAL_R_HairB5` | 85 | 550 | `FACIAL_L_12IPV_Nostril6` | 520 |
| 116 | `FACIAL_L_Temple` | 86 | 551 | `FACIAL_L_12IPV_Nostril7` | 521 |
| 117 | `FACIAL_R_Temple` | 87 | 552 | `FACIAL_L_12IPV_Nostril8` | 522 |
| 118 | `FACIAL_L_12IPV_Temple1` | 88 | 553 | `FACIAL_L_12IPV_Nostril9` | 523 |
| 119 | `FACIAL_R_12IPV_Temple1` | 89 | 554 | `FACIAL_L_12IPV_Nostril10` | 524 |
| 120 | `FACIAL_L_12IPV_Temple2` | 90 | 555 | `FACIAL_L_12IPV_Nostril11` | 525 |
| 121 | `FACIAL_R_12IPV_Temple2` | 91 | 556 | `FACIAL_L_12IPV_Nostril12` | 526 |
| 122 | `FACIAL_L_12IPV_Temple3` | 92 | 557 | `FACIAL_L_12IPV_Nostril13` | 527 |
| 123 | `FACIAL_R_12IPV_Temple3` | 93 | 558 | `FACIAL_L_12IPV_Nostril14` | 528 |
| 124 | `FACIAL_L_12IPV_Temple4` | 94 | 559 | `FACIAL_R_Nostril` | 529 |
| 125 | `FACIAL_R_12IPV_Temple4` | 95 | 560 | `FACIAL_R_NostrilThickness1` | 530 |
| 126 | `FACIAL_L_HairC1` | 96 | 561 | `FACIAL_R_NostrilThickness2` | 531 |
| 127 | `FACIAL_R_HairC1` | 97 | 562 | `FACIAL_R_12IPV_Nostril1` | 532 |
| 128 | `FACIAL_L_HairC2` | 98 | 563 | `FACIAL_R_12IPV_Nostril2` | 533 |
| 129 | `FACIAL_R_HairC2` | 99 | 564 | `FACIAL_R_12IPV_Nostril3` | 534 |
| 130 | `FACIAL_L_HairC3` | 100 | 565 | `FACIAL_R_12IPV_Nostril4` | 535 |
| 131 | `FACIAL_R_HairC3` | 101 | 566 | `FACIAL_R_12IPV_Nostril5` | 536 |
| 132 | `FACIAL_L_HairC4` | 102 | 567 | `FACIAL_R_12IPV_Nostril6` | 537 |
| 133 | `FACIAL_R_HairC4` | 103 | 568 | `FACIAL_R_12IPV_Nostril7` | 538 |
| 134 | `FACIAL_L_Sideburn1` | 104 | 569 | `FACIAL_R_12IPV_Nostril8` | 539 |
| 135 | `FACIAL_R_Sideburn1` | 105 | 570 | `FACIAL_R_12IPV_Nostril9` | 540 |
| 136 | `FACIAL_L_Sideburn2` | 106 | 571 | `FACIAL_R_12IPV_Nostril10` | 541 |
| 137 | `FACIAL_R_Sideburn2` | 107 | 572 | `FACIAL_R_12IPV_Nostril11` | 542 |
| 138 | `FACIAL_L_Sideburn3` | 108 | 573 | `FACIAL_R_12IPV_Nostril12` | 543 |
| 139 | `FACIAL_R_Sideburn3` | 109 | 574 | `FACIAL_R_12IPV_Nostril13` | 544 |
| 140 | `FACIAL_L_Sideburn4` | 110 | 575 | `FACIAL_R_12IPV_Nostril14` | 545 |
| 141 | `FACIAL_R_Sideburn4` | 111 | 576 | `FACIAL_C_LipUpperSkin` | 546 |
| 142 | `FACIAL_L_Sideburn5` | 112 | 577 | `FACIAL_L_LipUpperSkin` | 547 |
| 143 | `FACIAL_R_Sideburn5` | 113 | 578 | `FACIAL_R_LipUpperSkin` | 548 |
| 144 | `FACIAL_L_Sideburn6` | 114 | 579 | `FACIAL_L_LipUpperOuterSkin` | 549 |
| 145 | `FACIAL_R_Sideburn6` | 115 | 580 | `FACIAL_R_LipUpperOuterSkin` | 550 |
| 146 | `FACIAL_C_ForeheadSkin` | 116 | 581 | `FACIAL_C_12IPV_LipUpperSkin1` | 551 |
| 147 | `FACIAL_L_ForeheadInSkin` | 117 | 582 | `FACIAL_C_12IPV_LipUpperSkin2` | 552 |
| 148 | `FACIAL_R_ForeheadInSkin` | 118 | 583 | `FACIAL_L_12IPV_LipUpperSkin` | 553 |
| 149 | `FACIAL_L_12IPV_ForeheadSkin1` | 119 | 584 | `FACIAL_R_12IPV_LipUpperSkin` | 554 |
| 150 | `FACIAL_R_12IPV_ForeheadSkin1` | 120 | 585 | `FACIAL_L_12IPV_LipUpperOuterSkin1` | 555 |
| 151 | `FACIAL_L_12IPV_ForeheadSkin2` | 121 | 586 | `FACIAL_R_12IPV_LipUpperOuterSkin1` | 556 |
| 152 | `FACIAL_R_12IPV_ForeheadSkin2` | 122 | 587 | `FACIAL_L_12IPV_LipUpperOuterSkin2` | 557 |
| 153 | `FACIAL_L_12IPV_ForeheadSkin3` | 123 | 588 | `FACIAL_R_12IPV_LipUpperOuterSkin2` | 558 |
| 154 | `FACIAL_R_12IPV_ForeheadSkin3` | 124 | 589 | `FACIAL_L_12IPV_MouthInteriorUpper1` | 559 |
| 155 | `FACIAL_L_12IPV_ForeheadSkin4` | 125 | 590 | `FACIAL_R_12IPV_MouthInteriorUpper1` | 560 |
| 156 | `FACIAL_R_12IPV_ForeheadSkin4` | 126 | 591 | `FACIAL_L_12IPV_MouthInteriorUpper2` | 561 |
| 157 | `FACIAL_L_12IPV_ForeheadSkin5` | 127 | 592 | `FACIAL_R_12IPV_MouthInteriorUpper2` | 562 |
| 158 | `FACIAL_R_12IPV_ForeheadSkin5` | 128 | 593 | `FACIAL_C_MouthUpper` | 563 |
| 159 | `FACIAL_L_12IPV_ForeheadSkin6` | 129 | 594 | `FACIAL_C_LipUpper` | 564 |
| 160 | `FACIAL_R_12IPV_ForeheadSkin6` | 130 | 595 | `FACIAL_C_LipUpper1` | 565 |
| 161 | `FACIAL_L_ForeheadMidSkin` | 131 | 596 | `FACIAL_C_LipUpper2` | 566 |
| 162 | `FACIAL_R_ForeheadMidSkin` | 132 | 597 | `FACIAL_C_LipUpper3` | 567 |
| 163 | `FACIAL_L_ForeheadOutSkin` | 133 | 598 | `FACIAL_L_12IPV_LipUpper1` | 568 |
| 164 | `FACIAL_R_ForeheadOutSkin` | 134 | 599 | `FACIAL_R_12IPV_LipUpper1` | 569 |
| 165 | `FACIAL_C_Skull` | 135 | 600 | `FACIAL_L_12IPV_LipUpper2` | 570 |
| 166 | `FACIAL_C_Forehead` | 136 | 601 | `FACIAL_R_12IPV_LipUpper2` | 571 |
| 167 | `FACIAL_C_Forehead1` | 137 | 602 | `FACIAL_L_12IPV_LipUpper3` | 572 |
| 168 | `FACIAL_L_Forehead1` | 138 | 603 | `FACIAL_R_12IPV_LipUpper3` | 573 |
| 169 | `FACIAL_R_Forehead1` | 139 | 604 | `FACIAL_L_12IPV_LipUpper4` | 574 |
| 170 | `FACIAL_C_Forehead2` | 140 | 605 | `FACIAL_R_12IPV_LipUpper4` | 575 |
| 171 | `FACIAL_L_Forehead2` | 141 | 606 | `FACIAL_L_12IPV_LipUpper5` | 576 |
| 172 | `FACIAL_R_Forehead2` | 142 | 607 | `FACIAL_R_12IPV_LipUpper5` | 577 |
| 173 | `FACIAL_C_Forehead3` | 143 | 608 | `FACIAL_L_LipUpper` | 578 |
| 174 | `FACIAL_L_Forehead3` | 144 | 609 | `FACIAL_L_LipUpper1` | 579 |
| 175 | `FACIAL_R_Forehead3` | 145 | 610 | `FACIAL_L_LipUpper2` | 580 |
| 176 | `FACIAL_C_12IPV_Forehead1` | 146 | 611 | `FACIAL_L_LipUpper3` | 581 |
| 177 | `FACIAL_L_12IPV_Forehead1` | 147 | 612 | `FACIAL_L_12IPV_LipUpper6` | 582 |
| 178 | `FACIAL_R_12IPV_Forehead1` | 148 | 613 | `FACIAL_L_12IPV_LipUpper7` | 583 |
| 179 | `FACIAL_C_12IPV_Forehead2` | 149 | 614 | `FACIAL_L_12IPV_LipUpper8` | 584 |
| 180 | `FACIAL_L_12IPV_Forehead2` | 150 | 615 | `FACIAL_L_12IPV_LipUpper9` | 585 |
| 181 | `FACIAL_R_12IPV_Forehead2` | 151 | 616 | `FACIAL_L_12IPV_LipUpper10` | 586 |
| 182 | `FACIAL_C_12IPV_Forehead3` | 152 | 617 | `FACIAL_L_12IPV_LipUpper11` | 587 |
| 183 | `FACIAL_L_12IPV_Forehead3` | 153 | 618 | `FACIAL_L_12IPV_LipUpper12` | 588 |
| 184 | `FACIAL_R_12IPV_Forehead3` | 154 | 619 | `FACIAL_L_12IPV_LipUpper13` | 589 |
| 185 | `FACIAL_C_12IPV_Forehead4` | 155 | 620 | `FACIAL_L_12IPV_LipUpper14` | 590 |
| 186 | `FACIAL_L_12IPV_Forehead4` | 156 | 621 | `FACIAL_L_12IPV_LipUpper15` | 591 |
| 187 | `FACIAL_R_12IPV_Forehead4` | 157 | 622 | `FACIAL_R_LipUpper` | 592 |
| 188 | `FACIAL_C_12IPV_Forehead5` | 158 | 623 | `FACIAL_R_LipUpper1` | 593 |
| 189 | `FACIAL_L_12IPV_Forehead5` | 159 | 624 | `FACIAL_R_LipUpper2` | 594 |
| 190 | `FACIAL_R_12IPV_Forehead5` | 160 | 625 | `FACIAL_R_LipUpper3` | 595 |
| 191 | `FACIAL_C_12IPV_Forehead6` | 161 | 626 | `FACIAL_R_12IPV_LipUpper6` | 596 |
| 192 | `FACIAL_L_12IPV_Forehead6` | 162 | 627 | `FACIAL_R_12IPV_LipUpper7` | 597 |
| 193 | `FACIAL_R_12IPV_Forehead6` | 163 | 628 | `FACIAL_R_12IPV_LipUpper8` | 598 |
| 194 | `FACIAL_L_ForeheadIn` | 164 | 629 | `FACIAL_R_12IPV_LipUpper9` | 599 |
| 195 | `FACIAL_L_ForeheadInA1` | 165 | 630 | `FACIAL_R_12IPV_LipUpper10` | 600 |
| 196 | `FACIAL_L_ForeheadInA2` | 166 | 631 | `FACIAL_R_12IPV_LipUpper11` | 601 |
| 197 | `FACIAL_L_ForeheadInA3` | 167 | 632 | `FACIAL_R_12IPV_LipUpper12` | 602 |
| 198 | `FACIAL_L_ForeheadInB1` | 168 | 633 | `FACIAL_R_12IPV_LipUpper13` | 603 |
| 199 | `FACIAL_L_ForeheadInB2` | 169 | 634 | `FACIAL_R_12IPV_LipUpper14` | 604 |
| 200 | `FACIAL_L_12IPV_ForeheadIn1` | 170 | 635 | `FACIAL_R_12IPV_LipUpper15` | 605 |
| 201 | `FACIAL_L_12IPV_ForeheadIn2` | 171 | 636 | `FACIAL_L_LipUpperOuter` | 606 |
| 202 | `FACIAL_L_12IPV_ForeheadIn3` | 172 | 637 | `FACIAL_L_LipUpperOuter1` | 607 |
| 203 | `FACIAL_L_12IPV_ForeheadIn4` | 173 | 638 | `FACIAL_L_LipUpperOuter2` | 608 |
| 204 | `FACIAL_L_12IPV_ForeheadIn5` | 174 | 639 | `FACIAL_L_LipUpperOuter3` | 609 |
| 205 | `FACIAL_L_12IPV_ForeheadIn6` | 175 | 640 | `FACIAL_L_12IPV_LipUpper16` | 610 |
| 206 | `FACIAL_L_12IPV_ForeheadIn7` | 176 | 641 | `FACIAL_L_12IPV_LipUpper17` | 611 |
| 207 | `FACIAL_L_12IPV_ForeheadIn8` | 177 | 642 | `FACIAL_L_12IPV_LipUpper18` | 612 |
| 208 | `FACIAL_L_12IPV_ForeheadIn9` | 178 | 643 | `FACIAL_L_12IPV_LipUpper19` | 613 |
| 209 | `FACIAL_L_12IPV_ForeheadIn10` | 179 | 644 | `FACIAL_L_12IPV_LipUpper20` | 614 |
| 210 | `FACIAL_L_12IPV_ForeheadIn11` | 180 | 645 | `FACIAL_L_12IPV_LipUpper21` | 615 |
| 211 | `FACIAL_L_12IPV_ForeheadIn12` | 181 | 646 | `FACIAL_L_12IPV_LipUpper22` | 616 |
| 212 | `FACIAL_L_12IPV_ForeheadIn13` | 182 | 647 | `FACIAL_L_12IPV_LipUpper23` | 617 |
| 213 | `FACIAL_L_12IPV_ForeheadIn14` | 183 | 648 | `FACIAL_L_12IPV_LipUpper24` | 618 |
| 214 | `FACIAL_R_ForeheadIn` | 184 | 649 | `FACIAL_R_LipUpperOuter` | 619 |
| 215 | `FACIAL_R_ForeheadInA1` | 185 | 650 | `FACIAL_R_LipUpperOuter1` | 620 |
| 216 | `FACIAL_R_ForeheadInA2` | 186 | 651 | `FACIAL_R_LipUpperOuter2` | 621 |
| 217 | `FACIAL_R_ForeheadInA3` | 187 | 652 | `FACIAL_R_LipUpperOuter3` | 622 |
| 218 | `FACIAL_R_ForeheadInB1` | 188 | 653 | `FACIAL_R_12IPV_LipUpper16` | 623 |
| 219 | `FACIAL_R_ForeheadInB2` | 189 | 654 | `FACIAL_R_12IPV_LipUpper17` | 624 |
| 220 | `FACIAL_R_12IPV_ForeheadIn1` | 190 | 655 | `FACIAL_R_12IPV_LipUpper18` | 625 |
| 221 | `FACIAL_R_12IPV_ForeheadIn2` | 191 | 656 | `FACIAL_R_12IPV_LipUpper19` | 626 |
| 222 | `FACIAL_R_12IPV_ForeheadIn3` | 192 | 657 | `FACIAL_R_12IPV_LipUpper20` | 627 |
| 223 | `FACIAL_R_12IPV_ForeheadIn5` | 193 | 658 | `FACIAL_R_12IPV_LipUpper21` | 628 |
| 224 | `FACIAL_R_12IPV_ForeheadIn4` | 194 | 659 | `FACIAL_R_12IPV_LipUpper22` | 629 |
| 225 | `FACIAL_R_12IPV_ForeheadIn6` | 195 | 660 | `FACIAL_R_12IPV_LipUpper23` | 630 |
| 226 | `FACIAL_R_12IPV_ForeheadIn7` | 196 | 661 | `FACIAL_R_12IPV_LipUpper24` | 631 |
| 227 | `FACIAL_R_12IPV_ForeheadIn8` | 197 | 662 | `FACIAL_L_LipCorner` | 632 |
| 228 | `FACIAL_R_12IPV_ForeheadIn9` | 198 | 663 | `FACIAL_L_LipCorner1` | 633 |
| 229 | `FACIAL_R_12IPV_ForeheadIn10` | 199 | 664 | `FACIAL_L_LipCorner2` | 634 |
| 230 | `FACIAL_R_12IPV_ForeheadIn12` | 200 | 665 | `FACIAL_L_LipCorner3` | 635 |
| 231 | `FACIAL_R_12IPV_ForeheadIn11` | 201 | 666 | `FACIAL_L_12IPV_LipCorner1` | 636 |
| 232 | `FACIAL_R_12IPV_ForeheadIn13` | 202 | 667 | `FACIAL_L_12IPV_LipCorner2` | 637 |
| 233 | `FACIAL_R_12IPV_ForeheadIn14` | 203 | 668 | `FACIAL_L_12IPV_LipCorner3` | 638 |
| 234 | `FACIAL_L_ForeheadMid` | 204 | 669 | `FACIAL_R_LipCorner` | 639 |
| 235 | `FACIAL_L_ForeheadMid1` | 205 | 670 | `FACIAL_R_LipCorner1` | 640 |
| 236 | `FACIAL_L_ForeheadMid2` | 206 | 671 | `FACIAL_R_LipCorner2` | 641 |
| 237 | `FACIAL_L_12IPV_ForeheadMid15` | 207 | 672 | `FACIAL_R_LipCorner3` | 642 |
| 238 | `FACIAL_L_12IPV_ForeheadMid16` | 208 | 673 | `FACIAL_R_12IPV_LipCorner1` | 643 |
| 239 | `FACIAL_L_12IPV_ForeheadMid17` | 209 | 674 | `FACIAL_R_12IPV_LipCorner2` | 644 |
| 240 | `FACIAL_L_12IPV_ForeheadMid18` | 210 | 675 | `FACIAL_R_12IPV_LipCorner3` | 645 |
| 241 | `FACIAL_L_12IPV_ForeheadMid19` | 211 | 676 | `FACIAL_L_JawBulge` | 646 |
| 242 | `FACIAL_L_12IPV_ForeheadMid20` | 212 | 677 | `FACIAL_R_JawBulge` | 647 |
| 243 | `FACIAL_L_12IPV_ForeheadMid21` | 213 | 678 | `FACIAL_L_JawRecess` | 648 |
| 244 | `FACIAL_L_12IPV_ForeheadMid22` | 214 | 679 | `FACIAL_R_JawRecess` | 649 |
| 245 | `FACIAL_R_ForeheadMid` | 215 | 680 | `FACIAL_L_Masseter` | 650 |
| 246 | `FACIAL_R_ForeheadMid1` | 216 | 681 | `FACIAL_R_Masseter` | 651 |
| 247 | `FACIAL_R_ForeheadMid2` | 217 | 682 | `FACIAL_C_UnderChin` | 652 |
| 248 | `FACIAL_R_12IPV_ForeheadMid15` | 218 | 683 | `FACIAL_L_12IPV_UnderChin1` | 653 |
| 249 | `FACIAL_R_12IPV_ForeheadMid16` | 219 | 684 | `FACIAL_R_12IPV_UnderChin1` | 654 |
| 250 | `FACIAL_R_12IPV_ForeheadMid17` | 220 | 685 | `FACIAL_L_12IPV_UnderChin2` | 655 |
| 251 | `FACIAL_R_12IPV_ForeheadMid18` | 221 | 686 | `FACIAL_R_12IPV_UnderChin2` | 656 |
| 252 | `FACIAL_R_12IPV_ForeheadMid19` | 222 | 687 | `FACIAL_L_UnderChin` | 657 |
| 253 | `FACIAL_R_12IPV_ForeheadMid20` | 223 | 688 | `FACIAL_R_UnderChin` | 658 |
| 254 | `FACIAL_R_12IPV_ForeheadMid21` | 224 | 689 | `FACIAL_L_12IPV_UnderChin3` | 659 |
| 255 | `FACIAL_R_12IPV_ForeheadMid22` | 225 | 690 | `FACIAL_R_12IPV_UnderChin3` | 660 |
| 256 | `FACIAL_L_ForeheadOut` | 226 | 691 | `FACIAL_L_12IPV_UnderChin4` | 661 |
| 257 | `FACIAL_L_ForeheadOutA1` | 227 | 692 | `FACIAL_R_12IPV_UnderChin4` | 662 |
| 258 | `FACIAL_L_ForeheadOutA2` | 228 | 693 | `FACIAL_L_12IPV_UnderChin5` | 663 |
| 259 | `FACIAL_L_ForeheadOutB1` | 229 | 694 | `FACIAL_R_12IPV_UnderChin5` | 664 |
| 260 | `FACIAL_L_ForeheadOutB2` | 230 | 695 | `FACIAL_L_12IPV_UnderChin6` | 665 |
| 261 | `FACIAL_L_12IPV_ForeheadOut23` | 231 | 696 | `FACIAL_R_12IPV_UnderChin6` | 666 |
| 262 | `FACIAL_L_12IPV_ForeheadOut24` | 232 | 697 | `FACIAL_C_TeethUpper` | 667 |
| 263 | `FACIAL_L_12IPV_ForeheadOut25` | 233 | 698 | `FACIAL_C_LowerLipRotation` | 668 |
| 264 | `FACIAL_L_12IPV_ForeheadOut26` | 234 | 699 | `FACIAL_C_LipLowerSkin` | 669 |
| 265 | `FACIAL_L_12IPV_ForeheadOut27` | 235 | 700 | `FACIAL_L_LipLowerSkin` | 670 |
| 266 | `FACIAL_L_12IPV_ForeheadOut28` | 236 | 701 | `FACIAL_R_LipLowerSkin` | 671 |
| 267 | `FACIAL_L_12IPV_ForeheadOut29` | 237 | 702 | `FACIAL_L_LipLowerOuterSkin` | 672 |
| 268 | `FACIAL_L_12IPV_ForeheadOut30` | 238 | 703 | `FACIAL_R_LipLowerOuterSkin` | 673 |
| 269 | `FACIAL_L_12IPV_ForeheadOut31` | 239 | 704 | `FACIAL_C_12IPV_LipLowerSkin1` | 674 |
| 270 | `FACIAL_L_12IPV_ForeheadOut32` | 240 | 705 | `FACIAL_C_12IPV_LipLowerSkin2` | 675 |
| 271 | `FACIAL_R_ForeheadOut` | 241 | 706 | `FACIAL_L_12IPV_LipLowerSkin` | 676 |
| 272 | `FACIAL_R_ForeheadOutA1` | 242 | 707 | `FACIAL_R_12IPV_LipLowerSkin` | 677 |
| 273 | `FACIAL_R_ForeheadOutA2` | 243 | 708 | `FACIAL_L_12IPV_LipLowerOuterSkin1` | 678 |
| 274 | `FACIAL_R_ForeheadOutB1` | 244 | 709 | `FACIAL_R_12IPV_LipLowerOuterSkin1` | 679 |
| 275 | `FACIAL_R_ForeheadOutB2` | 245 | 710 | `FACIAL_L_12IPV_LipLowerOuterSkin2` | 680 |
| 276 | `FACIAL_R_12IPV_ForeheadOut23` | 246 | 711 | `FACIAL_R_12IPV_LipLowerOuterSkin2` | 681 |
| 277 | `FACIAL_R_12IPV_ForeheadOut24` | 247 | 712 | `FACIAL_L_12IPV_LipLowerOuterSkin3` | 682 |
| 278 | `FACIAL_R_12IPV_ForeheadOut25` | 248 | 713 | `FACIAL_R_12IPV_LipLowerOuterSkin3` | 683 |
| 279 | `FACIAL_R_12IPV_ForeheadOut26` | 249 | 714 | `FACIAL_L_12IPV_MouthInteriorLower1` | 684 |
| 280 | `FACIAL_R_12IPV_ForeheadOut27` | 250 | 715 | `FACIAL_R_12IPV_MouthInteriorLower1` | 685 |
| 281 | `FACIAL_R_12IPV_ForeheadOut28` | 251 | 716 | `FACIAL_L_12IPV_MouthInteriorLower2` | 686 |
| 282 | `FACIAL_R_12IPV_ForeheadOut29` | 252 | 717 | `FACIAL_R_12IPV_MouthInteriorLower2` | 687 |
| 283 | `FACIAL_R_12IPV_ForeheadOut30` | 253 | 718 | `FACIAL_C_MouthLower` | 688 |
| 284 | `FACIAL_R_12IPV_ForeheadOut31` | 254 | 719 | `FACIAL_C_LipLower` | 689 |
| 285 | `FACIAL_R_12IPV_ForeheadOut32` | 255 | 720 | `FACIAL_C_LipLower1` | 690 |
| 286 | `FACIAL_L_12IPV_EyesackU0` | 256 | 721 | `FACIAL_C_LipLower2` | 691 |
| 287 | `FACIAL_R_12IPV_EyesackU0` | 257 | 722 | `FACIAL_C_LipLower3` | 692 |
| 288 | `FACIAL_L_EyesackUpper` | 258 | 723 | `FACIAL_L_12IPV_LipLower1` | 693 |
| 289 | `FACIAL_L_EyesackUpper1` | 259 | 724 | `FACIAL_R_12IPV_LipLower1` | 694 |
| 290 | `FACIAL_L_EyesackUpper2` | 260 | 725 | `FACIAL_L_12IPV_LipLower2` | 695 |
| 291 | `FACIAL_L_EyesackUpper3` | 261 | 726 | `FACIAL_R_12IPV_LipLower2` | 696 |
| 292 | `FACIAL_R_EyesackUpper` | 262 | 727 | `FACIAL_L_12IPV_LipLower3` | 697 |
| 293 | `FACIAL_R_EyesackUpper1` | 263 | 728 | `FACIAL_R_12IPV_LipLower3` | 698 |
| 294 | `FACIAL_R_EyesackUpper2` | 264 | 729 | `FACIAL_L_12IPV_LipLower4` | 699 |
| 295 | `FACIAL_R_EyesackUpper3` | 265 | 730 | `FACIAL_R_12IPV_LipLower4` | 700 |
| 296 | `FACIAL_L_EyesackUpper4` | 266 | 731 | `FACIAL_L_12IPV_LipLower5` | 701 |
| 297 | `FACIAL_R_EyesackUpper4` | 267 | 732 | `FACIAL_R_12IPV_LipLower5` | 702 |
| 298 | `FACIAL_L_EyelidUpperFurrow` | 268 | 733 | `FACIAL_L_LipLower` | 703 |
| 299 | `FACIAL_L_EyelidUpperFurrow1` | 269 | 734 | `FACIAL_L_LipLower1` | 704 |
| 300 | `FACIAL_L_EyelidUpperFurrow2` | 270 | 735 | `FACIAL_L_LipLower2` | 705 |
| 301 | `FACIAL_L_EyelidUpperFurrow3` | 271 | 736 | `FACIAL_L_LipLower3` | 706 |
| 302 | `FACIAL_R_EyelidUpperFurrow` | 272 | 737 | `FACIAL_L_12IPV_LipLower6` | 707 |
| 303 | `FACIAL_R_EyelidUpperFurrow1` | 273 | 738 | `FACIAL_L_12IPV_LipLower7` | 708 |
| 304 | `FACIAL_R_EyelidUpperFurrow2` | 274 | 739 | `FACIAL_L_12IPV_LipLower8` | 709 |
| 305 | `FACIAL_R_EyelidUpperFurrow3` | 275 | 740 | `FACIAL_L_12IPV_LipLower9` | 710 |
| 306 | `FACIAL_L_EyelidUpperB` | 276 | 741 | `FACIAL_L_12IPV_LipLower10` | 711 |
| 307 | `FACIAL_L_EyelidUpperB1` | 277 | 742 | `FACIAL_L_12IPV_LipLower11` | 712 |
| 308 | `FACIAL_L_EyelidUpperB2` | 278 | 743 | `FACIAL_L_12IPV_LipLower12` | 713 |
| 309 | `FACIAL_L_EyelidUpperB3` | 279 | 744 | `FACIAL_L_12IPV_LipLower13` | 714 |
| 310 | `FACIAL_R_EyelidUpperB` | 280 | 745 | `FACIAL_L_12IPV_LipLower14` | 715 |
| 311 | `FACIAL_R_EyelidUpperB1` | 281 | 746 | `FACIAL_L_12IPV_LipLower15` | 716 |
| 312 | `FACIAL_R_EyelidUpperB2` | 282 | 747 | `FACIAL_R_LipLower` | 717 |
| 313 | `FACIAL_R_EyelidUpperB3` | 283 | 748 | `FACIAL_R_LipLower1` | 718 |
| 314 | `FACIAL_L_EyelidUpperA` | 284 | 749 | `FACIAL_R_LipLower2` | 719 |
| 315 | `FACIAL_L_EyelidUpperA1` | 285 | 750 | `FACIAL_R_LipLower3` | 720 |
| 316 | `FACIAL_L_EyelashesUpperA1` | 286 | 751 | `FACIAL_R_12IPV_LipLower6` | 721 |
| 317 | `FACIAL_L_EyelidUpperA2` | 287 | 752 | `FACIAL_R_12IPV_LipLower7` | 722 |
| 318 | `FACIAL_L_EyelashesUpperA2` | 288 | 753 | `FACIAL_R_12IPV_LipLower8` | 723 |
| 319 | `FACIAL_L_EyelidUpperA3` | 289 | 754 | `FACIAL_R_12IPV_LipLower9` | 724 |
| 320 | `FACIAL_L_EyelashesUpperA3` | 290 | 755 | `FACIAL_R_12IPV_LipLower10` | 725 |
| 321 | `FACIAL_R_EyelidUpperA` | 291 | 756 | `FACIAL_R_12IPV_LipLower11` | 726 |
| 322 | `FACIAL_R_EyelidUpperA1` | 292 | 757 | `FACIAL_R_12IPV_LipLower12` | 727 |
| 323 | `FACIAL_R_EyelashesUpperA1` | 293 | 758 | `FACIAL_R_12IPV_LipLower13` | 728 |
| 324 | `FACIAL_R_EyelidUpperA2` | 294 | 759 | `FACIAL_R_12IPV_LipLower14` | 729 |
| 325 | `FACIAL_R_EyelashesUpperA2` | 295 | 760 | `FACIAL_R_12IPV_LipLower15` | 730 |
| 326 | `FACIAL_R_EyelidUpperA3` | 296 | 761 | `FACIAL_L_LipLowerOuter` | 731 |
| 327 | `FACIAL_R_EyelashesUpperA3` | 297 | 762 | `FACIAL_L_LipLowerOuter1` | 732 |
| 328 | `FACIAL_L_Eye` | 298 | 763 | `FACIAL_L_LipLowerOuter2` | 733 |
| 329 | `FACIAL_L_EyeParallel` | 299 | 764 | `FACIAL_L_LipLowerOuter3` | 734 |
| 330 | `FACIAL_L_Pupil` | 300 | 765 | `FACIAL_L_12IPV_LipLower16` | 735 |
| 331 | `FACIAL_R_Eye` | 301 | 766 | `FACIAL_L_12IPV_LipLower17` | 736 |
| 332 | `FACIAL_R_EyeParallel` | 302 | 767 | `FACIAL_L_12IPV_LipLower18` | 737 |
| 333 | `FACIAL_R_Pupil` | 303 | 768 | `FACIAL_L_12IPV_LipLower19` | 738 |
| 334 | `FACIAL_L_EyelidLowerA` | 304 | 769 | `FACIAL_L_12IPV_LipLower20` | 739 |
| 335 | `FACIAL_L_EyelidLowerA1` | 305 | 770 | `FACIAL_L_12IPV_LipLower21` | 740 |
| 336 | `FACIAL_L_EyelidLowerA2` | 306 | 771 | `FACIAL_L_12IPV_LipLower22` | 741 |
| 337 | `FACIAL_L_EyelidLowerA3` | 307 | 772 | `FACIAL_L_12IPV_LipLower23` | 742 |
| 338 | `FACIAL_R_EyelidLowerA` | 308 | 773 | `FACIAL_L_12IPV_LipLower24` | 743 |
| 339 | `FACIAL_R_EyelidLowerA1` | 309 | 774 | `FACIAL_R_LipLowerOuter` | 744 |
| 340 | `FACIAL_R_EyelidLowerA2` | 310 | 775 | `FACIAL_R_LipLowerOuter1` | 745 |
| 341 | `FACIAL_R_EyelidLowerA3` | 311 | 776 | `FACIAL_R_LipLowerOuter2` | 746 |
| 342 | `FACIAL_L_EyelidLowerB` | 312 | 777 | `FACIAL_R_LipLowerOuter3` | 747 |
| 343 | `FACIAL_L_EyelidLowerB1` | 313 | 778 | `FACIAL_R_12IPV_LipLower16` | 748 |
| 344 | `FACIAL_L_EyelidLowerB2` | 314 | 779 | `FACIAL_R_12IPV_LipLower17` | 749 |
| 345 | `FACIAL_L_EyelidLowerB3` | 315 | 780 | `FACIAL_R_12IPV_LipLower18` | 750 |
| 346 | `FACIAL_R_EyelidLowerB` | 316 | 781 | `FACIAL_R_12IPV_LipLower19` | 751 |
| 347 | `FACIAL_R_EyelidLowerB1` | 317 | 782 | `FACIAL_R_12IPV_LipLower20` | 752 |
| 348 | `FACIAL_R_EyelidLowerB2` | 318 | 783 | `FACIAL_R_12IPV_LipLower21` | 753 |
| 349 | `FACIAL_R_EyelidLowerB3` | 319 | 784 | `FACIAL_R_12IPV_LipLower22` | 754 |
| 350 | `FACIAL_L_EyeCornerInner` | 320 | 785 | `FACIAL_R_12IPV_LipLower23` | 755 |
| 351 | `FACIAL_L_EyeCornerInner1` | 321 | 786 | `FACIAL_R_12IPV_LipLower24` | 756 |
| 352 | `FACIAL_L_EyeCornerInner2` | 322 | 787 | `FACIAL_C_TeethLower` | 757 |
| 353 | `FACIAL_R_EyeCornerInner` | 323 | 788 | `FACIAL_C_Tongue1` | 758 |
| 354 | `FACIAL_R_EyeCornerInner1` | 324 | 789 | `FACIAL_C_TongueUpper1` | 759 |
| 355 | `FACIAL_R_EyeCornerInner2` | 325 | 790 | `FACIAL_L_TongueSide1` | 760 |
| 356 | `FACIAL_L_EyeCornerOuter` | 326 | 791 | `FACIAL_R_TongueSide1` | 761 |
| 357 | `FACIAL_L_EyeCornerOuter1` | 327 | 792 | `FACIAL_C_Tongue2` | 762 |
| 358 | `FACIAL_L_EyelashesCornerOuter1` | 328 | 793 | `FACIAL_C_TongueUpper2` | 763 |
| 359 | `FACIAL_L_EyeCornerOuter2` | 329 | 794 | `FACIAL_L_TongueSide2` | 764 |
| 360 | `FACIAL_R_EyeCornerOuter` | 330 | 795 | `FACIAL_R_TongueSide2` | 765 |
| 361 | `FACIAL_R_EyeCornerOuter1` | 331 | 796 | `FACIAL_C_Tongue3` | 766 |
| 362 | `FACIAL_R_EyelashesCornerOuter1` | 332 | 797 | `FACIAL_C_TongueUpper3` | 767 |
| 363 | `FACIAL_R_EyeCornerOuter2` | 333 | 798 | `FACIAL_C_TongueLower3` | 768 |
| 364 | `FACIAL_L_12IPV_EyeCornerO1` | 334 | 799 | `FACIAL_L_TongueSide3` | 769 |
| 365 | `FACIAL_R_12IPV_EyeCornerO1` | 335 | 800 | `FACIAL_R_TongueSide3` | 770 |
| 366 | `FACIAL_L_12IPV_EyeCornerO2` | 336 | 801 | `FACIAL_C_Tongue4` | 771 |
| 367 | `FACIAL_R_12IPV_EyeCornerO2` | 337 | 802 | `FACIAL_L_TongueSide4` | 772 |
| 368 | `FACIAL_L_EyesackLower` | 338 | 803 | `FACIAL_R_TongueSide4` | 773 |
| 369 | `FACIAL_L_EyesackLower1` | 339 | 804 | `FACIAL_C_Jaw` | 774 |
| 370 | `FACIAL_L_EyesackLower2` | 340 | 805 | `FACIAL_C_Jawline` | 775 |
| 371 | `FACIAL_L_12IPV_EyesackL1` | 341 | 806 | `FACIAL_L_12IPV_Jawline1` | 776 |
| 372 | `FACIAL_L_12IPV_EyesackL2` | 342 | 807 | `FACIAL_R_12IPV_Jawline1` | 777 |
| 373 | `FACIAL_L_12IPV_EyesackL3` | 343 | 808 | `FACIAL_L_12IPV_Jawline2` | 778 |
| 374 | `FACIAL_L_12IPV_EyesackL4` | 344 | 809 | `FACIAL_R_12IPV_Jawline2` | 779 |
| 375 | `FACIAL_L_12IPV_EyesackL5` | 345 | 810 | `FACIAL_L_Jawline` | 780 |
| 376 | `FACIAL_L_12IPV_EyesackL6` | 346 | 811 | `FACIAL_L_Jawline1` | 781 |
| 377 | `FACIAL_L_12IPV_EyesackL7` | 347 | 812 | `FACIAL_L_Jawline2` | 782 |
| 378 | `FACIAL_L_12IPV_EyesackL8` | 348 | 813 | `FACIAL_L_12IPV_Jawline3` | 783 |
| 379 | `FACIAL_R_EyesackLower` | 349 | 814 | `FACIAL_L_12IPV_Jawline4` | 784 |
| 380 | `FACIAL_R_EyesackLower1` | 350 | 815 | `FACIAL_L_12IPV_Jawline5` | 785 |
| 381 | `FACIAL_R_EyesackLower2` | 351 | 816 | `FACIAL_L_12IPV_Jawline6` | 786 |
| 382 | `FACIAL_R_12IPV_EyesackL1` | 352 | 817 | `FACIAL_R_Jawline` | 787 |
| 383 | `FACIAL_R_12IPV_EyesackL2` | 353 | 818 | `FACIAL_R_Jawline1` | 788 |
| 384 | `FACIAL_R_12IPV_EyesackL3` | 354 | 819 | `FACIAL_R_Jawline2` | 789 |
| 385 | `FACIAL_R_12IPV_EyesackL4` | 355 | 820 | `FACIAL_R_12IPV_Jawline3` | 790 |
| 386 | `FACIAL_R_12IPV_EyesackL5` | 356 | 821 | `FACIAL_R_12IPV_Jawline4` | 791 |
| 387 | `FACIAL_R_12IPV_EyesackL6` | 357 | 822 | `FACIAL_R_12IPV_Jawline5` | 792 |
| 388 | `FACIAL_R_12IPV_EyesackL7` | 358 | 823 | `FACIAL_R_12IPV_Jawline6` | 793 |
| 389 | `FACIAL_R_12IPV_EyesackL8` | 359 | 824 | `FACIAL_L_ChinSide` | 794 |
| 390 | `FACIAL_L_CheekInner` | 360 | 825 | `FACIAL_R_ChinSide` | 795 |
| 391 | `FACIAL_L_CheekInner1` | 361 | 826 | `FACIAL_L_12IPV_ChinS1` | 796 |
| 392 | `FACIAL_L_CheekInner2` | 362 | 827 | `FACIAL_R_12IPV_ChinS1` | 797 |
| 393 | `FACIAL_L_CheekInner3` | 363 | 828 | `FACIAL_L_12IPV_ChinS2` | 798 |
| 394 | `FACIAL_L_CheekInner4` | 364 | 829 | `FACIAL_R_12IPV_ChinS2` | 799 |
| 395 | `FACIAL_R_CheekInner` | 365 | 830 | `FACIAL_L_12IPV_ChinS3` | 800 |
| 396 | `FACIAL_R_CheekInner1` | 366 | 831 | `FACIAL_R_12IPV_ChinS3` | 801 |
| 397 | `FACIAL_R_CheekInner2` | 367 | 832 | `FACIAL_L_12IPV_ChinS4` | 802 |
| 398 | `FACIAL_R_CheekInner3` | 368 | 833 | `FACIAL_R_12IPV_ChinS4` | 803 |
| 399 | `FACIAL_R_CheekInner4` | 369 | 834 | `FACIAL_C_Chin1` | 804 |
| 400 | `FACIAL_L_CheekOuter` | 370 | 835 | `FACIAL_L_Chin1` | 805 |
| 401 | `FACIAL_L_CheekOuter1` | 371 | 836 | `FACIAL_R_Chin1` | 806 |
| 402 | `FACIAL_L_CheekOuter2` | 372 | 837 | `FACIAL_C_Chin2` | 807 |
| 403 | `FACIAL_L_CheekOuter3` | 373 | 838 | `FACIAL_L_Chin2` | 808 |
| 404 | `FACIAL_R_CheekOuter` | 374 | 839 | `FACIAL_R_Chin2` | 809 |
| 405 | `FACIAL_R_CheekOuter1` | 375 | 840 | `FACIAL_C_Chin3` | 810 |
| 406 | `FACIAL_R_CheekOuter2` | 376 | 841 | `FACIAL_L_Chin3` | 811 |
| 407 | `FACIAL_R_CheekOuter3` | 377 | 842 | `FACIAL_R_Chin3` | 812 |
| 408 | `FACIAL_L_CheekOuter4` | 378 | 843 | `FACIAL_L_12IPV_Chin1` | 813 |
| 409 | `FACIAL_R_CheekOuter4` | 379 | 844 | `FACIAL_R_12IPV_Chin1` | 814 |
| 410 | `FACIAL_L_12IPV_CheekOuter1` | 380 | 845 | `FACIAL_L_12IPV_Chin2` | 815 |
| 411 | `FACIAL_R_12IPV_CheekOuter1` | 381 | 846 | `FACIAL_R_12IPV_Chin2` | 816 |
| 412 | `FACIAL_L_12IPV_CheekOuter2` | 382 | 847 | `FACIAL_C_12IPV_Chin3` | 817 |
| 413 | `FACIAL_R_12IPV_CheekOuter2` | 383 | 848 | `FACIAL_C_12IPV_Chin4` | 818 |
| 414 | `FACIAL_L_12IPV_CheekOuter3` | 384 | 849 | `FACIAL_L_12IPV_Chin5` | 819 |
| 415 | `FACIAL_R_12IPV_CheekOuter3` | 385 | 850 | `FACIAL_R_12IPV_Chin5` | 820 |
| 416 | `FACIAL_L_12IPV_CheekOuter4` | 386 | 851 | `FACIAL_L_12IPV_Chin6` | 821 |
| 417 | `FACIAL_R_12IPV_CheekOuter4` | 387 | 852 | `FACIAL_R_12IPV_Chin6` | 822 |
| 418 | `FACIAL_C_NoseBridge` | 388 | 853 | `FACIAL_L_12IPV_Chin7` | 823 |
| 419 | `FACIAL_C_12IPV_NoseBridge1` | 389 | 854 | `FACIAL_R_12IPV_Chin7` | 824 |
| 420 | `FACIAL_L_12IPV_NoseBridge1` | 390 | 855 | `FACIAL_L_12IPV_Chin8` | 825 |
| 421 | `FACIAL_R_12IPV_NoseBridge1` | 391 | 856 | `FACIAL_R_12IPV_Chin8` | 826 |
| 422 | `FACIAL_C_12IPV_NoseBridge2` | 392 | 857 | `FACIAL_L_12IPV_Chin9` | 827 |
| 423 | `FACIAL_L_12IPV_NoseBridge2` | 393 | 858 | `FACIAL_R_12IPV_Chin9` | 828 |
| 424 | `FACIAL_R_12IPV_NoseBridge2` | 394 | 859 | `FACIAL_L_12IPV_Chin10` | 829 |
| 425 | `FACIAL_L_NoseBridge` | 395 | 860 | `FACIAL_R_12IPV_Chin10` | 830 |
| 426 | `FACIAL_R_NoseBridge` | 396 | 861 | `FACIAL_L_12IPV_Chin11` | 831 |
| 427 | `FACIAL_C_NoseUpper` | 397 | 862 | `FACIAL_R_12IPV_Chin11` | 832 |
| 428 | `FACIAL_L_NoseUpper` | 398 | 863 | `FACIAL_L_12IPV_Chin12` | 833 |
| 429 | `FACIAL_R_NoseUpper` | 399 | 864 | `FACIAL_R_12IPV_Chin12` | 834 |
| 430 | `FACIAL_C_12IPV_NoseUpper1` | 400 | 865 | `FACIAL_L_12IPV_Chin13` | 835 |
| 431 | `FACIAL_C_12IPV_NoseUpper2` | 401 | 866 | `FACIAL_R_12IPV_Chin13` | 836 |
| 432 | `FACIAL_L_12IPV_NoseUpper1` | 402 | 867 | `FACIAL_L_12IPV_Chin14` | 837 |
| 433 | `FACIAL_R_12IPV_NoseUpper1` | 403 | 868 | `FACIAL_R_12IPV_Chin14` | 838 |
| 434 | `FACIAL_L_12IPV_NoseUpper2` | 404 | 869 | `FACIAL_C_Chin` | 839 |

> 合计 870 个 DNA 关节，其中 840 个在场景中存在并需要接线，30 个为身体骨骼（`spine_04`、`upperarm_l` 等）不接线。
