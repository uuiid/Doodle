# Maya DNA 解算节点 `doodle_dna_calib_node`

本文件说明 `doodle_dna_calib_node` 的创建、接线与使用方式。

它属于 Maya 节点，不是 HTTP 接口，因此不并入 [openapi.yaml](openapi.yaml) 的 `paths:`，与 [maya_commands.md](maya_commands.md)、[maya_face_map_node.md](maya_face_map_node.md) 同为独立文档。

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

## 2. 与 `doodle_face_map_node` 的关系

两者串联使用，不是替代关系：

```
控制器（ctrl*）
    │
    ▼
doodle_face_map_node       把 50 个控制器通道换算成 174 个 DNA GUI 控制值
    │  dna_out[0..173]
    ▼
doodle_dna_calib_node      RigLogic 解算 → 840 个 FACIAL 关节的位移/旋转/缩放
    │  output_join_transforms / rotations / scales
    ▼
FACIAL_* 关节 → skinCluster → 网格
```

`doodle_face_map_node` 的说明见 [maya_face_map_node.md](maya_face_map_node.md)。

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

节点共 8 个业务属性：

| 属性 | 短名 | 类型 | 方向 | 说明 |
| --- | --- | --- | --- | --- |
| `dna_file_path` | `dna_p` | `string` | 输入 | DNA 文件路径，只读一次 |
| `gui_control_list` | `gui_cl` | `double` 数组 | 输入 | DNA GUI 控制值，174 个 |
| `g_ctrl` | `gct` | `double` 数组 | 输入 | 简单绑定控制器分量，27 个 |
| `semantic` | `sem` | `double` 数组 | 输入 | 语义通道（音素 + 情绪），23 个 |
| `output_join_transforms` | `out_jt` | `double` 数组 | 输出 | 关节平移，7560 个 |
| `output_join_rotations` | `out_jr` | `angle` 数组 | 输出 | 关节旋转，7560 个 |
| `output_join_scales` | `out_js` | `double` 数组 | 输出 | 关节缩放，7560 个 |
| `output_blendshape_weights` | `out_bsw` | `float` 数组 | 输出 | 混合变形权重，782 个 |

### 5.1 两种输入模式

`gui_control_list` 与 `g_ctrl`/`semantic` 是**互斥**的两条输入通路：

| 模式 | 触发的条件 | 输入值来源 |
| --- | --- | --- |
| 直接模式 | `gui_control_list` 至少有一个元素 | 直接把该数组的值当作 DNA GUI 控制值 |
| 映射模式 | `gui_control_list` 为空 | 用 `g_ctrl` + `semantic` 经系数矩阵换算成 174 个 GUI 值 |

**接 `doodle_face_map_node` 时用直接模式**：把 `face_map_node.dna_out[0..173]` 连到 `gui_control_list[0..173]`。

`g_ctrl`/`semantic` 两个属性保留给不接 `face_map_node`、想直接给通道值的场景。通道对照表与 `doodle_face_map_node` 完全相同，见 [maya_face_map_node.md](maya_face_map_node.md) 第 5 节。

### 5.2 输入数组不需要预先设置大小

`gui_control_list`、`g_ctrl`、`semantic` 都**不要求预先 `setAttr` 建满**。未连接的元素按 `0` 参与计算。

输出数组由节点在计算时生成，长度固定。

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

### 7.1 建立「DNA 关节序号 → 场景关节」映射

DNA 有 870 个关节，场景里 `FACIAL_*` 骨骼有 840 个，且顺序不同（DNA 前 24 个是 `spine_04`、`upperarm_l` 等身体骨骼，场景不驱动它们）。

映射按**关节名字**匹配得到。RDF 文件（`definition.rdf`）里保存了 DNA 的关节名表，与 DNA 顺序一致：

```python
# definition.rdf 是一个二进制文件，关节表从 spine_04 的偏移处开始，
# 每条记录 = 名字串 + 20 字节尾部数据（4 字节对齐）
```

实际接线时更稳妥的做法是**从现有场景反推**：官方 `MetaHumanDNACalib` 已经把 840 个 `FACIAL_*` 关节接好了，先读出它的 `Output_Joints` 每个元素连到哪个关节，再与 DNA 关节名表对齐。

```python
official = "MetaHumanDNACalib"

# 1) 读官方输出：每个关节取它对 translateX 的输出索引
official_joint_names = []
for k in range(0, 7560, 9):
    src = cmds.listConnections("%s.Output_Joints[%d]" % (official, k),
                               source=False, destination=True, plugs=True) or []
    official_joint_names.append(src[0].split(".")[0].split("|")[-1] if src else None)

# 2) dna_names 为 DNA 关节名表（870 个，顺序与 DNA 一致）
dna_to_scene = {}
for dna_i, nm in enumerate(dna_names):
    if nm in official_joint_names:
        dna_to_scene[dna_i] = official_joint_names.index(nm)
```

得到 `dna_to_scene` 后即可逐关节接线。

### 7.2 先断开官方节点的连接

场景里原有连接来自 `MetaHumanDNACalib.Output_Joints`，**必须先断开**，否则目标插头已有来源，`connectAttr` 会失败或冲突：

```python
for k in range(7560):
    dst = cmds.listConnections("%s.Output_Joints[%d]" % (official, k),
                               source=False, destination=True, plugs=True) or []
    for d in dst:
        # 旋转类输出经 unitConversion 中转，要先找到它下游的真正关节插头
        if cmds.nodeType(d.split(".")[0]) == "unitConversion":
            conv = d.split(".")[0]
            joint_plug = cmds.listConnections(conv + ".output",
                                              source=False, destination=True, plugs=True)[0]
            cmds.disconnectAttr(conv + ".output", joint_plug)
        else:
            src = cmds.listConnections(d, source=True, destination=False, plugs=True)[0]
            cmds.disconnectAttr(src, d)
```

### 7.3 逐关节连接

```python
for dna_j, scene_j in dna_to_scene.items():
    base = dna_j * 9
    joint = joint_paths[scene_j]          # 形如 "|rig|...|FACIAL_C_NeckB"

    for a, axis in ((0, "X"), (1, "Y"), (2, "Z")):
        cmds.connectAttr("%s.output_join_transforms[%d]" % (node, base + a),
                         "%s.translate%s" % (joint, axis), force=True)
    for a, axis in ((3, "X"), (4, "Y"), (5, "Z")):
        cmds.connectAttr("%s.output_join_rotations[%d]" % (node, base + a),
                         "%s.rotate%s" % (joint, axis), force=True)
    for a, axis in ((6, "X"), (7, "Y"), (8, "Z")):
        cmds.connectAttr("%s.output_join_scales[%d]" % (node, base + a),
                         "%s.scale%s" % (joint, axis), force=True)
```

### 7.4 混合变形（可选）

`output_blendshape_weights` 输出 782 个权重。若场景使用 `blendShape` 节点驱动表情，可连到对应的 `weight[0..781]`。不接也不影响关节驱动。

---

## 8. 完整流程

```python
import maya.cmds as cmds

cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)

fm = cmds.createNode("doodle_face_map_node", name="doodle_face_map1")
dc = cmds.createNode("doodle_dna_calib_node", name="doodle_dna_calib1")
cmds.setAttr(dc + ".dna_file_path", r"D:/dna/Ch2000A/head_06.dna", type="string")

# 1) 控制器 → face_map_node（27 + 23 个输入，见 maya_face_map_node.md 第 5 节）
for i, (ctrl, attr) in enumerate(g_ctrl_sources):
    cmds.connectAttr("%s.%s" % (ctrl, attr), "%s.g_ctrl[%d]" % (fm, i), force=True)
for i, (ctrl, attr) in enumerate(semantic_sources):
    cmds.connectAttr("%s.%s" % (ctrl, attr), "%s.semantic[%d]" % (fm, i), force=True)

# 2) face_map_node → dna_calib_node（174 个）
for k in range(174):
    cmds.connectAttr("%s.dna_out[%d]" % (fm, k),
                     "%s.gui_control_list[%d]" % (dc, k), force=True)

# 3) dna_calib_node → 关节（见第 7 节）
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
| 输入通道 | 官方 251 个 FACS 语义输入；本节点 174 个 DNA GUI 控制值 |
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
