# Maya 面部映射节点 `doodle_face_map_node`

本文件说明 `doodle_face_map_node` 的创建、接线与使用方式。

它属于 Maya 节点，不是 HTTP 接口，因此不并入 [openapi.yaml](openapi.yaml) 的 `paths:`，与 [maya_commands.md](maya_commands.md) 同为独立文档。

---

## 1. 它解决什么问题

同一个角色的两套面部绑定，控制方式不同：

| 绑定 | 驱动方式 | 自由度 |
| --- | --- | --- |
| 简单绑定（如 `Ch001G_rig_zsf.ma`） | 控制器（`ctrl*`）上的标量属性与位置 | 少而直观 |
| 面部捕捉绑定（如 `Ch001F_rig_zsf.ma`） | MetaHuman DNA 的 251 个输入通道 | 多且语义化 |

本节点把**简单绑定的控制器**换算成**面部捕捉绑定需要的 251 维 DNA 输入**，使得操作简单绑定的控制器，就能驱动面部捕捉绑定得到相近的效果。

换算关系是固定的线性组合，系数在插件编译期嵌入 dll，运行期不读取任何外部文件。

---

## 2. 加载插件

节点由 Maya 插件注册，必须先加载插件。需要同时设置两个环境变量：

```python
import os

build = r"E:\build\master\Ninja_RelWithDebInfo"
os.environ["MAYA_MODULE_PATH"] = build + r"\plug\maya"

import maya.cmds as cmds
cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)
```

- `MAYA_MODULE_PATH` 指向 `<build>/<分支>/Ninja_RelWithDebInfo/plug/maya`，用于找到 `doodle.mod` 与 `plug-ins` 目录。
- `PATH` 需要包含 `<build>/<分支>/Ninja_RelWithDebInfo/bin`，插件依赖的 DLL 在该目录。该变量必须在**启动 Maya 之前**设置好。
- 只设 `MAYA_MODULE_PATH` 而缺 `PATH` 时，`loadPlugin` 会静默失败，之后 `createNode` 报「未知节点类型」。

---

## 3. 创建节点

```python
node = cmds.createNode("doodle_face_map_node", name="doodle_face_map1")
```

节点是纯 `kDependNode`（无 DAG 变换），不显示在视口，仅用于数据换算。

---

## 4. 属性

节点「两输入一输出」，共三个属性：

| 属性 | 短名 | 类型 | 方向 | 说明 |
| --- | --- | --- | --- | --- |
| `g_ctrl` | `gct` | `double` 数组 | 输入 | 简单绑定的控制器分量，27 个 |
| `semantic` | `sem` | `double` 数组 | 输入 | 语义通道（音素 + 情绪），23 个 |
| `dna_out` | `dno` | `double` 数组 | 输出 | 面部捕捉绑定的 DNA 输入，251 个 |

两个输入数组**不要求预先设置大小**，未连接的数组元素按 `0` 参与计算。输出数组由节点在计算时生成，长度为 `251`。

---

## 5. 输入通道对照表

### 5.1 `g_ctrl`（27 个，索引 0–26）

索引即数组下标，顺序固定，不可调换：

| 索引 | 通道 | 参考量程 |
| --- | --- | --- |
| 0 | `ctrlBrow_L.outerUpDown` | 0 – 10 |
| 1 | `ctrlBrow_L.squeeze` | 0 – 10 |
| 2 | `ctrlBrow_R.outerUpDown` | 0 – 10 |
| 3 | `ctrlBrow_R.squeeze` | 0 – 10 |
| 4 | `ctrlCheek_L.translateX` | −2 – 2 |
| 5 | `ctrlCheek_L.translateY` | −2 – 2 |
| 6 | `ctrlCheek_R.translateX` | −2 – 2 |
| 7 | `ctrlCheek_R.translateY` | −2 – 2 |
| 8 | `ctrlEye_L.blink` | 0 – 10 |
| 9 | `ctrlEye_L.squint` | 0 – 10 |
| 10 | `ctrlEye_R.blink` | 0 – 10 |
| 11 | `ctrlEye_R.squint` | 0 – 10 |
| 12 | `ctrlMouth_M.jawForward` | −10 – 10 |
| 13 | `ctrlMouth_M.jawSide` | −10 – 10 |
| 14 | `ctrlMouth_M.lipSide` | −10 – 10 |
| 15 | `ctrlMouth_M.lowerPress` | −10 – 10 |
| 16 | `ctrlMouth_M.lowerPucker` | −10 – 10 |
| 17 | `ctrlMouth_M.lowerRoll` | −10 – 10 |
| 18 | `ctrlMouth_M.lowerSqueeze` | −10 – 10 |
| 19 | `ctrlMouth_M.upperPress` | −10 – 10 |
| 20 | `ctrlMouth_M.upperPucker` | −10 – 10 |
| 21 | `ctrlMouth_M.upperRoll` | −10 – 10 |
| 22 | `ctrlMouth_M.upperSqueeze` | −10 – 10 |
| 23 | `ctrlNose_L.translateX` | −2 – 2 |
| 24 | `ctrlNose_L.translateY` | −2 – 2 |
| 25 | `ctrlNose_R.translateX` | −2 – 2 |
| 26 | `ctrlNose_R.translateY` | −2 – 2 |

### 5.2 `semantic`（23 个，索引 0–22）

前 7 个为情绪，后 16 个为音素：

| 索引 | 通道 | 索引 | 通道 |
| --- | --- | --- | --- |
| 0 | `ctrlEmotions_M.angry` | 12 | `ctrlPhonemes_M.iee` |
| 1 | `ctrlEmotions_M.contempt` | 13 | `ctrlPhonemes_M.lntd` |
| 2 | `ctrlEmotions_M.disgust` | 14 | `ctrlPhonemes_M.mbp` |
| 3 | `ctrlEmotions_M.fear` | 15 | `ctrlPhonemes_M.ohh` |
| 4 | `ctrlEmotions_M.happy` | 16 | `ctrlPhonemes_M.rrr` |
| 5 | `ctrlEmotions_M.sad` | 17 | `ctrlPhonemes_M.schwa` |
| 6 | `ctrlEmotions_M.surprise` | 18 | `ctrlPhonemes_M.ssh` |
| 7 | `ctrlPhonemes_M.aaa` | 19 | `ctrlPhonemes_M.sss` |
| 8 | `ctrlPhonemes_M.ahh` | 20 | `ctrlPhonemes_M.tth` |
| 9 | `ctrlPhonemes_M.eh` | 21 | `ctrlPhonemes_M.uuu` |
| 10 | `ctrlPhonemes_M.fff` | 22 | `ctrlPhonemes_M.www` |
| 11 | `ctrlPhonemes_M.gk` | | |

全部通道量程 `0 – 10`：情绪 7 个（索引 0–6），音素 16 个（索引 7–22）。

### 5.3 输入值的含义

输入值是**控制器上的原始数值**，按原样乘入系数，不做归一化：

- 传 `0` 表示该控制器在中性位置。
- 传 `10` 表示满量程，`−10` 表示反方向满量程。
- 参考量程列（如 `0 – 10`、`−2 – 2`）是该通道在简单绑定里的有效范围，超出也能计算，但输出会被截断到 `[0, 1]`。

> 系数是在每个通道的一个参考值上求解的，正负号已包含在系数中。因此**接线时直接传控制器原值即可**，不要再用参考值做除法或取反。

---

## 6. 接线方式

`dna_out` 是输出数组，需要逐元素连到面部捕捉绑定的 DNA 节点输入上。Maya 不支持数组整体相连，**必须逐元素 `connectAttr`**。

### 6.1 目标节点

面部捕捉绑定里承载 DNA 计算的节点，其输入属性名为 `Input_Controls`（在 `.ma` 文本里写作 `i[]`），长度 251。

```python
DNA_NODE = "MetaHumanDNACalib"
IN_ATTR  = "Input_Controls"
```

### 6.2 先断开原有连接

该节点的每个输入默认由 `CTRL_expressions.<通道>` 驱动。直接连接会因目标插头已有来源而失败或产生冲突，**必须先断开**：

```python
for k in range(251):
    dst = "%s.%s[%d]" % (DNA_NODE, IN_ATTR, k)
    for src in cmds.listConnections(dst, source=True, destination=False, plugs=True) or []:
        cmds.disconnectAttr(src, dst)
```

### 6.3 逐元素连接

```python
for k in range(251):
    cmds.connectAttr(
        "%s.dna_out[%d]" % (node, k),
        "%s.%s[%d]" % (DNA_NODE, IN_ATTR, k),
        force=True,
    )
```

251 条连接全部建立后，改动 `g_ctrl` / `semantic` 的元素值即可驱动面部。

### 6.4 完整流程

```python
import maya.cmds as cmds

node     = cmds.createNode("doodle_face_map_node", name="doodle_face_map1")
DNA_NODE = "MetaHumanDNACalib"
IN_ATTR  = "Input_Controls"

for k in range(251):
    dst = "%s.%s[%d]" % (DNA_NODE, IN_ATTR, k)
    for src in cmds.listConnections(dst, source=True, destination=False, plugs=True) or []:
        cmds.disconnectAttr(src, dst)
    cmds.connectAttr("%s.dna_out[%d]" % (node, k), dst, force=True)

cmds.setAttr(node + ".semantic[7]", 10.0)
```

### 6.5 恢复原有控制

要退回 `CTRL_expressions` 驱动，断开本节点并重新连接：

```python
for k in range(251):
    dst = "%s.%s[%d]" % (DNA_NODE, IN_ATTR, k)
    for src in cmds.listConnections(dst, source=True, destination=False, plugs=True) or []:
        cmds.disconnectAttr(src, dst)
```

断开后面部回到中性；`CTRL_expressions` 的驱动需要按其原本的通道映射重新接回。

---

## 7. 输出语义

`dna_out[0..250]` 对应 DNA 节点的 `Input_Controls[0..250]`，**下标一一对应，顺序由 DNA 文件决定，调用方不需要了解每个下标的含义**。

节点内的计算：

```
dna_out[i] = clamp( Σ_c  coef[c][i] × value[c] , 0, 1 )
```

其中 `c` 遍历全部 50 个输入通道（27 + 23），`coef` 是编译期固定的系数表，`clamp` 把结果截断到 `[0, 1]`——与 DNA 输入的有效范围一致。

`coef` 中约 196 个 DNA 输入有非零贡献；其余输入在该角色上无影响（它们驱动牙齿、舌头等其它网格）。

---

## 8. 精度说明

映射是通过「在同一网格的顶点空间上做最小二乘拟合」得到的。同源网格上中性姿态 100% 重合，因此中性状态无偏差。

不同类别的形变精度差异明显：

| 类别 | 平均相对误差 | 说明 |
| --- | --- | --- |
| 音素 / 情绪 | 0.18 | 效果良好 |
| 眉 / 眼 / 嘴（标量） | 0.38 | 有可见偏差 |
| 颊 / 鼻（位置） | 0.39 | 有可见偏差 |

误差来源是**两套绑定的形变模式本身不同**，不是换算精度不足：DNA 的 251 个 FACS 通道无法完全表达简单绑定中「眉毛挤压」这类特定形变（实测该子空间只有约 50% 可被表达）。口型类形变因幅度大、模式接近，可表达度约 92%，因此误差小。

---

## 9. 注意事项

- **通道顺序是接口契约**。`g_ctrl` 与 `semantic` 的索引顺序由插件内的 `face_map_data.h` 固定，改动会破坏已有的接线与动画。新增通道只能追加到数组末尾。
- **系数表编译期嵌入**。更换角色或重新拟合后必须重新编译插件，不支持运行期更换映射。
- **`semantic` 不可为空数组**。即使只用 `g_ctrl`，也建议把 `semantic` 全部置 `0`，避免残留旧值参与计算。
- **输入 50 维、输出 251 维，维度不同是正常的**。输入侧是 27 + 23 = 50 个通道，输出侧是 251 个 DNA 通道；一个输入通道对全部 251 个输出都有贡献，不是一一对应。

---

## 10. 参数来源

| 项 | 值 |
| --- | --- |
| 节点类型 | `doodle_face_map_node` |
| TypeId | `0x00000002` |
| 实现 | `src/maya_plug/node/face_map_node.cpp` |
| 系数表 | `src/maya_plug/data/face_map_data.h`（50 × 251 = 12550 个系数） |
| 注册 | `src/maya_plug_mll/main.cpp` 的 `register_node<doodle_face_map_node>` |
