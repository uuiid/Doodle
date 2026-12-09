# face_map 解算流水线

把简单绑定（G）的控制器映射到面部捕捉绑定（F）的 MetaHuman DNA 输入。

产物：`src/maya_plug/data/face_map_data.h`，编译进 `doodle_maya_2024.mll` 的 `doodle_face_map_node`。

## 环境

- **采集脚本**（step1/2/7）需用 `mayapy.exe` 运行，Maya 2024
- **求解脚本**（step3/4/5/6）用普通 Python，需 `numpy`，QP 求解额外需 `scipy`
- 中间数据落在 `E:\Doodle\build\maya\_scan\`

## 快速开始

```bash
cd E:\Doodle\script\maya\face_map

# 完整重跑（采集 + 求解 + 生成头文件）
python run_all.py

# 用 QP 求解器
python run_all.py --solver qp

# 已有采集数据，只重算求解和头文件
python run_all.py --skip-maya
```

生成头文件后需重新编译插件：

```
cmake_build debug_maya
```

然后验证：

```bash
python run_all.py --skip-maya --only verify
```

## 步骤说明

| 脚本 | 运行环境 | 输入 | 输出 | 说明 |
| --- | --- | --- | --- | --- |
| `step1_probe_f.py` | mayapy | F 场景 | `probe4_verts.json` | 断开 DNA 输入，逐个置 1，记录四网格顶点位移 |
| `step2_sample_g.py` | mayapy | G 场景 | `G4_verts.json` | 扫控制器各档位，记录四网格顶点位移 |
| `step3_teeth_nn.py` | python | 上面两份 | `teeth_nn.npz` | F 牙齿(4246) → G 牙齿(3831) 最近点匹配 |
| `step4_solve.py` | python | 上面三份 | `map_dna.json` | A+B 串联求解映射系数 |
| `step5_gen_cpp.py` | python | `map_dna.json` | `face_map_data.h/.cpp` | 生成 C++ 常量数组 |
| `step6_error_map.py` | python | `map_dna.json` | 终端输出 | 按通道 × 区域扫描误差 |
| `step7_verify.py` | mayapy | 已编译插件 | 终端输出 | 端到端实测唇内/唇外位移 |

## 关键参数（`config.py`）

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `MESHES` | head / teeth / eyeL / eyeR | F 侧参与评估的网格 |
| `G_MESHES` | 上述 + 上牙/下牙 | G 侧；牙齿是拆开的两块 |
| `INNER_LIP_WEIGHT` | 6.0 | 唇内侧加权，压塌陷/翻边 |
| `RIDGE` | 1e-6 | 岭回归正则 |

## 求解原理

```
目标: 找到 DNA 输入 x，使 F 的顶点位移 ≈ G 的顶点位移
约束: 0 ≤ x ≤ 1（CTRL_expressions 的 252 个属性都是 [0,1]）

A: 无约束最小二乘，给初值 x*
B: 带边界约束重解 —— coord（坐标下降）或 qp（scipy lsq_linear）
```

**A 单用不可行**：无约束解范围可达 −111~+57，整体缩放也救不回来（误差反而升到 0.96）。B 的边界约束是必需的。

坐标下降与 QP 结果几乎相同（0.4236 vs 0.4233），**说明已到边界约束下的最优解**，换求解器无收益。

## 当前精度

平均相对误差 **0.42**，按区域：

| 区域 | 平均误差 | 备注 |
| --- | --- | --- |
| 额头 / 下巴 | 0.04–0.06 | 好 |
| 唇内 / 眉 | 0.12–0.17 | 可接受 |
| 眼周 / 颊 / 鼻 | 0.24–0.29 | 有可见偏差 |
| 唇外 | 0.38 | 偏差明显 |

误差最大的通道：`ctrlMouth_M.jawForward`（1.49，唇内）。

误差来源是**两套绑定的形变模式不同**，不是求解器不够好：DNA 的 FACS 通道无法表达 G 的「刚性平移」（如 `jawForward`）和「内唇独立运动」这类动作。

## 已知限制

1. `G_MESHES` 的牙齿是 `Shangya_m` + `XiaYa_m` 拼接（3831 顶点），F 是合并的 `teeth_lod0_mesh`（4246 顶点），靠最近点匹配；89.8% 顶点距离为 0，其余 415 个 F 顶点无对应。
2. `ctrlMouthCorner_L/R` 的属性在 G 里被内部节点锁定，无法驱动，未纳入。
3. 通道顺序以 `face_map_data.h` 现有的 `k_channel_names` 为准，新增通道只能追加到末尾。
