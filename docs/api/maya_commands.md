# Maya 插件命令

本文件记录 Doodle Maya 插件（`doodle_maya_2024.mll` 等）注册的 MEL / Python 命令。

这些命令不是 HTTP 接口，因此不并入 [openapi.yaml](openapi.yaml) 的 `paths:`（那里只放 `/` 开头的 URL 路由），单独成文以免破坏 OpenAPI 规范语义。

## 通用约定

- 命令均由 `src/maya_plug_mll/main.cpp` 的 `initializePlugin` 经 `maya_register::register_command<T>` 注册，插件卸载（`uninitializePlugin`）时自动注销。
- 命令类统一继承 `doodle::TemplateAction<ActionClass, CommandName, CreateSyntaxFunction>`。
- 加载方式：`cmds.loadPlugin("doodle_maya_2024.mll")`，需要设置环境变量
  `MAYA_MODULE_PATH=<build>/<分支>/Ninja_RelWithDebInfo/plug/maya`，
  并把 `<build>/<分支>/Ninja_RelWithDebInfo/bin` 加入 `PATH`（插件依赖的 DLL 在该目录）。
  只设 `MAYA_MODULE_PATH` 时 `loadPlugin` 会静默失败，命令不会出现。

---

## `doodle_kitsu_supplement_info`

查询本机运行中的 `kitsu_supplement` 进程及其监听端口。

```python
import maya.cmds as cmds
result = cmds.doodle_kitsu_supplement_info()
```

### 用途

Maya 插件 / 脚本需要连本机 Doodle 服务时，不靠猜端口或解析配置文件，直接向运行中的服务询问实际端口。

### 数据来源

服务端（`src/doodle_lib/core/http/http_listener.cpp` 的 `run_http_listener`）在 `acceptor.listen()` 之后、进入 accept 循环之前，把内核分配的真实端口写入一块固定大小的 Windows 命名共享内存（`src/doodle_lib/core/http/http_listener_port_shm.cpp` 的 `publish_listener_port`）。因此 `--port 0`（随机端口）也能拿到真实值。

- 段名：`doodle_http_listener_port_<pid>`，每个进程独占一块，互不覆盖。
- 段布局（12 字节，小端）：

  | 字段 | 类型 | 值 |
  | --- | --- | --- |
  | `magic` | `uint32` | `0x444C5054`（"DLPT"） |
  | `version` | `uint32` | `1` |
  | `port` | `uint16` | 实际监听端口 |
  | `reserved` | `uint16` | 对齐填充 |

本命令在 Maya 侧用 Windows API 直接读取，**不链接 doodle_lib**：

1. `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS)` 枚举进程；
2. `OpenProcess` + `QueryFullProcessImageNameW` 取映像路径，按文件名过滤；
3. `OpenFileMappingW` + `MapViewOfFile` 打开段，校验 `magic` / `version` / `port != 0`。

实现见 `src/maya_plug/maya_comm/kitsu_supplement_info.cpp`。

### 参数

无参数，也不使用当前选择。

### 返回值

返回 `MStringArray`，**每个实例占连续 3 项**，按 pid 升序排列：

| 序号 | 名称 | 类型 | 说明 |
| --- | --- | --- | --- |
| 1 | `pid` | `string` | 进程 id，十进制 |
| 2 | `port` | `string` | 实际监听端口，十进制 |
| 3 | `exe_path` | `string` | 可执行文件完整路径（UTF-8） |

N 个实例返回 `3N` 项。多个实例（例如用户在两个目录各启动了一份服务）**全部返回**，不会只挑一个；调用方需自行按每 3 项一组解析。

### 过滤规则

只匹配映像文件名完全等于 `doodle_kitsu_supplement.exe` 的进程（大小写不敏感）。

`doodle_kitsu_supplement_test.exe`（测试 exe）**不匹配**，不会出现在结果里。

### 失败

| 条件 | 表现 |
| --- | --- |
| 没有任何匹配进程，或匹配到的进程都未发布端口 | 命令失败（`RuntimeError`，MEL 侧为错误），消息 `没有找到运行中的 kitsu_supplement 进程或其监听端口` |
| 枚举进程本身失败 | 命令失败，消息 `枚举 kitsu_supplement 进程失败: <原因>` |

某个进程刚好在枚举期间退出属于正常情况，会被直接跳过，不计为失败。

### 权限

只能看到当前用户有权访问的进程。以非管理员身份运行的 Maya **看不到**以管理员身份启动的服务进程，此时表现为「没有找到运行中的进程」。这是 Windows 的权限边界，调用方应据此提示用户以相同权限级别运行。

### 调用示例

```python
import maya.cmds as cmds

result = cmds.doodle_kitsu_supplement_info()
instances = [
    {"pid": int(result[i]), "port": int(result[i + 1]), "exe_path": result[i + 2]}
    for i in range(0, len(result), 3)
]
for item in instances:
    print(item["pid"], item["port"], item["exe_path"])
```

单个实例的实际返回：

```python
['45464', '50137', 'E:\\build\\master\\Ninja_debug\\bin\\doodle_kitsu_supplement.exe']
```

两个实例：

```python
['4288', '50131', 'E:\\build\\master\\Ninja_debug\\bin\\doodle_kitsu_supplement.exe',
 '51832', '50132', 'E:\\build\\master\\Ninja_debug\\bin\\doodle_kitsu_supplement.exe']
```

MEL 侧：

```mel
string $result[] = `doodle_kitsu_supplement_info`;
```

### 备注

- 端口为 `0` 的段视为无效（未成功监听），该进程会被跳过并打印警告
  （`kitsu_supplement 进程 <pid> 尚未发布监听端口, 已跳过`）。
- Windows API 失败以 wil 异常（`wil::ResultException`）上报，在命令边界处统一转成 Maya 错误。

---

## `doodle_face_map_fit`

用节点上的「单通道样本」修正面部映射矩阵，覆盖编译期的默认系数。

```python
import maya.cmds as cmds
cmds.select("doodle_dna_calib1")
cmds.doodle_face_map_fit()
```

### 用途

`doodle_dna_calib_node` 把 54 + 15 个控制器通道换算成 174 个 DNA GUI 值，系数矩阵默认编译在插件里，改一次就要重编译。

本命令让绑定人员在不重新编译的前提下修正某几条通道：给出「这条通道单独取某个值时，期望的 174 个 GUI 值是什么」，命令反解出对应方向的系数行并写进节点的 `face_map_coef` 属性。

每套矩阵有 69 行、174 列。每次拟合以默认矩阵为基础，只有提供了样本的通道及方向会被重算。

实现见 `src/maya_plug/command/face_map_fit_command.cpp`。

### 参数

不使用命令行标志，**只读当前选择**。

命令语法声明了 `setObjectType(kSelectionList, 1)` 与 `useSelectionAsDefault(true)`，因此必须先在 Maya 里选中一个 `doodle_dna_calib_node` 再调用：

```python
cmds.select("doodle_dna_calib1")
cmds.doodle_face_map_fit()
```

### 数据来源

样本从节点的复合属性 `face_map_samples` 读取，每个元素三个子属性：

| 子属性 | 短名 | 类型 | 含义 |
| --- | --- | --- | --- |
| `face_map_sample_channel` | `fmsch` | `string` | 通道名，必须与 `face_map_data.h` 的 `k_channel_names` 完全一致 |
| `face_map_sample_value` | `fmsv` | `double` | 该通道的取值；**符号决定写入哪一组系数** |
| `face_map_sample_gui` | `fmsg` | `double` 数组 | 该通道单独取此值时的 174 个 GUI 值 |

样本的语义是**严格的单通道**：`gui` 必须是「只有这一条通道非零、其余全 0」时的结果。命令按 `gui / |value|` 反解系数；同一通道有多条样本时按最小二乘拟合（见「计算规则」）。

### 计算规则

输入的正负决定使用哪套矩阵，两套矩阵都允许负权重。`ctrlEye_L.wide` 和 `ctrlEye_R.wide` 的默认正向权重都是 `-0.1`，负向权重为零。

```
gui[i] = clamp( Σ_c ( coef_pos[c][i] · max(ctrl[c], 0) + coef_neg[c][i] · max(-ctrl[c], 0) ), -1, 1 )
```

拟合步骤：

1. 以编译期默认矩阵 `k_channel_coef_pos` / `k_channel_coef_neg` 为初始值
2. 逐条样本定位通道在 `k_channel_names` 里的下标 `c`，并按 `value` 的符号分到正、负两组
3. 每组内按 `c` 再分组，每个分量独立求解：`coef = Σ(gui_i · |value_i|) / Σ(value_i²)`
4. 正向结果写入 `face_map_coef[0..12005]`，负向写入 `face_map_coef[12006..24011]`

第 3 步是**过原点的线性回归**：

- 只有一条样本时退化为 `gui / |value|`
- 多条样本且数据严格线性（如 `0.5/0.2` 与 `1.0/0.4`）时，结果仍为 `0.4`
- 多条样本但数据非线性（如 `0.5/0.2` 与 `1.0/0.6`）时取折中 `0.56`，而不是丢弃其中一条

采样值的绝对值越大权重越高（`value²`），因为满量程样本更能代表该通道的期望表现。

节点在 `compute` 时若发现 `face_map_coef` 的元素数 ≥ 24012，改用该覆盖矩阵；否则使用编译期默认值。

### 返回值

无返回值。执行成功后在脚本编辑器的「输出窗口」看到一条信息：

```
已用 3 个样本拟合 doodle_dna_calib1 的映射矩阵
```

没有样本时**不报错**，只打印警告，矩阵保持原样：

```
节点上没有拟合样本, 未修改矩阵
```

### 失败

| 条件 | 表现 |
| --- | --- |
| 没有选中任何对象 | 命令失败（`RuntimeError`），消息 `未选择 doodle_dna_calib_node` |
| 选中的不是 `doodle_dna_calib_node` | 命令失败，消息 `节点 <名> 不是 doodle_dna_calib_node` |
| 某个样本的 `value` 为 0 | 命令失败，消息 `样本 <通道> 的值为 0, 无法反解系数` |
| 某个样本的 `gui` 元素数不等于 174 | 命令失败，消息 `样本 <通道> 的 gui 分量数为 N, 应为 174` |
| 通道名不在映射表中 | 命令失败，消息 `样本通道 <通道> 不在映射表中` |
| 分组拟合得到的系数超出 `[-1, 1]`（容差 `1e-9`） | 命令失败，消息 `通道 <通道> 第 i 个分量拟合结果为 X, 超出 [-1, 1]` |

**失败时不会写入任何系数**，`face_map_coef` 保持调用前的状态。

### 调用示例

```python
import maya.cmds as cmds

node = "doodle_dna_calib1"
base = node + ".face_map_samples[0]"

cmds.setAttr(base + ".face_map_sample_channel", "ctrlMouth_M.lowerPress", type="string")
cmds.setAttr(base + ".face_map_sample_value", 1.0)

for i, v in enumerate(gui_values):
    cmds.setAttr("%s.face_map_sample_gui[%d]" % (base, i), v)

cmds.select(node)
cmds.doodle_face_map_fit()
```

`gui_values` 必须是长度 174 的序列。例如拟合 `ctrlEye_L.wide` 时，可设 `value=10`、`gui_values[10]=-1`，其余分量为零，得到正向系数 `-0.1`。右眼使用 `ctrlEye_R.wide` 和 `gui_values[11]`。

### 备注

- 多个样本可以一次写入（`face_map_samples[0]`、`[1]`、`[2]`…），命令一次处理全部
- 同一通道、同一方向出现多次时，该组样本**一起参与最小二乘**，与样本顺序无关
- 正负两组互不影响：只给正向样本时，负向仍用编译期默认值
- `ctrlCheek_L/R.translateY`、`ctrlNose_L/R.translateY` 在简单绑定里负方向没有形变，负向系数全 0
- 结果写入 `face_map_coef` 后会存进 `.ma`，重开场景依然有效
- 恢复默认：对 `face_map_coef[0..24011]` 逐个 `removeMultiInstance(..., b=True)`，元素数不足 24012 时节点自动退回编译期矩阵
- 样本属性本身不会被命令清除，可反复调用 `doodle_face_map_fit` 重新拟合

### 相关文档

节点属性、通道对照表、关节接线方式见 [maya_dna_calib_node.md](maya_dna_calib_node.md)。

---

## `doodle_xgen_abc_export`

把选中的 XGen 描述导出为 Alembic 曲线，或只测量其渲染曲线长度而不导出。

```python
import maya.cmds as cmds
cmds.select("mLcwf")
cmds.doodle_xgen_abc_export()
```

### 用途

两种模式，由 `-ml` / `measure_length` 切换：

| 模式 | 触发方式 | 行为 |
| --- | --- | --- |
| **导出**（默认） | 不传 `-ml` | 为每个选中描述写出一份 `groom/<场景名>/<描述名>.abc`，含渲染曲线与引导曲线 |
| **测量** | 传 `-ml` | **不写任何文件**，只计算每个描述的渲染曲线最大长度并返回 |

测量模式是给美术用的长度参考工具：先量出当前毛发最长有多长，再决定 `-rs` 上该给多长的一段。

实现见 `src/maya_plug_mll/comm/export_xgen_abc.cpp`。

### 参数

| 长标志 | 短标志 | 类型 | 默认 | 含义 |
| --- | --- | --- | --- | --- |
| `-resample_step` | `-rs` | `double` | `0`（不重采样） | 导出时按弧长重新分布采样点的步长，单位与场景单位一致；`0` 表示保留 XGen 原始采样 |
| `-measure_length` | `-ml` | 无值 | 关 | 只测量长度、不导出 |

命令语法声明了 `setObjectType(kSelectionList)` 与 `useSelectionAsDefault(true)`，**必须先在 Maya 里选中描述节点**再调用：

```python
cmds.select("mLcwf", replace=True)
cmds.doodle_xgen_abc_export(measure_length=True)
```

选中的对象名会作为描述名与 `XgPalette` 里的描述逐一比对（`get_node_name`），命中才参与导出或测量。

### 测量模式的计算规则

先读 `XGenRenderAPI::PrimitiveCache` 里的原始采样点，再对每条曲线累加相邻点的三维距离：

```
len = Σ |P[i+1] - P[i]|,  i 取 [起点+1, 起点+1+(顶点数-2))
```

- **测的是重采样之前的长度**：`-rs` 不影响测量值，量到的就是美术在 XGen 里看到的原始长度
- 每条曲线跳过首尾各一个隐藏 CV（与导出取点窗口一致），点数 `≤ 2` 的曲线跳过
- 一个描述可能关联多个 patch，取其中**所有渲染曲线里最长的那条**

### 返回值

**导出模式**无返回值。

**测量模式**返回 `MStringArray`，**每个描述占连续 2 项**（描述名、长度），按描述名升序：

```
["mLcwf", "178.234", "mHcwsf", "42.701"]
```

脚本侧解析：

```python
res = cmds.doodle_xgen_abc_export(measure_length=True)
data = dict(zip(res[::2], map(float, res[1::2])))
```

同时在脚本编辑器的「输出窗口」逐条打印：

```
描述 mLcwf 渲染曲线最大长度 178.234
```

### 失败

| 条件 | 表现 |
| --- | --- |
| 没有选中任何对象 | **不测量、不导出**，静默返回成功，`setResult` 为空 |
| 选中的描述在 `XgPalette` 里找不到 | 该描述被跳过；若一个都没命中则返回成功、无输出 |
| 某个 patch 为空（未刷新 XGen 预览） | 该 patch 被跳过，其余 patch 照常处理 |
| `XGenRenderAPI::PatchRenderer` / `ParallelRenderer` 初始化失败 | 该 patch 被跳过 |

导出模式下若一个描述都没能建立渲染器，命令返回 `kFailure`。

### 调用示例

先量长度，再按需要导出：

```python
import maya.cmds as cmds

cmds.select("mLcwf", replace=True)
res = cmds.doodle_xgen_abc_export(measure_length=True)
longest = max(float(v) for v in res[1::2])
print("最长渲染曲线 %.3f" % longest)

# 确认长度合理后再导出，按 0.5 单位重采样
cmds.doodle_xgen_abc_export(measure_length=False, resample_step=0.5)
```

### 备注

- 测量模式**完全不创建** `xgen_alembic_out`，因此不会生成 `.abc`、也不会创建 `groom/` 目录
- 测量模式仍然要跑 XGen 的 `PatchRenderer` → `ParallelRenderer`（`PrimitiveCache` 的唯一来源），耗时主要在这段几何采样
- 导出模式的曲线基函数、节点向量与宽度处理不受测量功能影响

---

## `doodle_dna_gui_names`

返回 `doodle_dna_calib_node` 所用 DNA 文件里全部 GUI control 的名称。

```python
import maya.cmds as cmds
cmds.select("doodle_dna_calib1")
names = cmds.doodle_dna_gui_names()
```

### 用途

节点的 `gui_control_list` 是 `double` 数组，只存数值，看不到每个下标代表哪个表情通道。本命令把 DNA 里的名称按同一顺序取出来，用于对账、写配置、排查某个索引该给什么值。

名称来自 DNA 文件本身（`getGUIControlName(index)`），下标与 `gui_control_list` **一一对应**。

实现见 `src/maya_plug/command/dna_gui_names_command.cpp`。

### 参数

不使用命令行标志，**只读当前选择**。

命令语法声明了 `setObjectType(kSelectionList, 1)` 与 `useSelectionAsDefault(true)`，因此必须先在 Maya 里选中一个节点再调用：

```python
cmds.select("doodle_dna_calib1")
names = cmds.doodle_dna_gui_names()
```

### 数据来源

命令通过 `MFnDependencyNode::userNode()` 取到 `dna_calib_node` 指针，直接复用其 `impl()` 中已打开的 DNA reader：

- 节点尚未加载过 DNA 时，命令会调用 `open_dna_file()` 打开 `dna_file_path` 指向的文件
- 已加载过则直接读，不重复打开文件

因此 `gui_control_list` 的顺序与本命令返回的顺序天然一致，不存在两套编号。

### 返回值

`MStringArray`，长度等于 DNA 的 `getGUIControlCount()`（`head_06.dna` 为 **174**）。

```
['CTRL_L_brow_down.ty', 'CTRL_R_brow_down.ty', 'CTRL_L_brow_lateral.ty', ...,
 'CTRL_C_teethD.ty', 'CTRL_C_teethD.tx', 'CTRL_C_teeth_fwdBackD.ty']
```

| 下标 | 名称 |
| --- | --- |
| 0 | `CTRL_L_brow_down.ty` |
| 1 | `CTRL_R_brow_down.ty` |
| 2 | `CTRL_L_brow_lateral.ty` |
| … | … |
| 173 | `CTRL_C_teeth_fwdBackD.ty` |

### 失败

| 条件 | 表现 |
| --- | --- |
| 没有选中任何对象 | 命令失败（`RuntimeError`），消息 `此命令要求至少指定或选择 1 个参数` |
| 选中的不是 `doodle_dna_calib_node` | 命令失败，消息 `节点 <名> 不是 doodle_dna_calib_node` |
| `dna_file_path` 为空或文件不存在 | 命令失败，消息来自 `open_dna_file()`（如 `dna文件不存在: <路径>`） |

### 调用示例

```python
import maya.cmds as cmds

node = "doodle_dna_calib1"
cmds.select(node)
names = cmds.doodle_dna_gui_names()

for i, name in enumerate(names):
    print("%3d  %s" % (i, name))
```

按名称反查下标：

```python
idx = names.index("CTRL_C_jaw.ty")
print(cmds.getAttr("%s.gui_control_list[%d]" % (node, idx)))
```

MEL 侧：

```mel
select doodle_dna_calib1;
string $names[] = `doodle_dna_gui_names`;
```

### 备注

- 返回数量由 DNA 决定，不同 DNA 文件可能不是 174
- 这是 **GUI control** 名称，不是官方 `MetaHumanDNACalib.Input_Controls` 的编号体系，两者不可按下标互相套用，见 [maya_dna_calib_node.md](maya_dna_calib_node.md) 的 5.2–5.3 通道表
- 命令只读，不修改节点属性

### 相关文档

节点属性、通道对照表、关节接线方式见 [maya_dna_calib_node.md](maya_dna_calib_node.md)。

---

## `doodle_dna_gui_value`

返回节点当前生效的 **174 个 GUI 控制值**，顺序与 `gui_control_list` 完全一致。

```python
import maya.cmds as cmds
cmds.select("doodle_dna_calib1")
values = cmds.doodle_dna_gui_value()
```

### 用途

节点的 `gui_control_list` 只在**直接模式**下才是真实输入；**映射模式**下它被 `g_ctrl` + `semantic` 经系数矩阵算出的结果取代，用户在场景里看不到节点最终下发了什么值。

本命令把节点实际会发给 RigLogic 的 174 个值取出来，用于对账、调映射、排查某个表情为什么不对。

### 参数

不使用命令行标志，**只读当前选择**。

命令语法声明了 `setObjectType(kSelectionList, 1)` 与 `useSelectionAsDefault(true)`，因此必须先在 Maya 里选中一个节点再调用。

### 数据来源

按 `use_face_map` 分两种：

| `use_face_map` | 返回值 |
| --- | --- |
| `true`（映射模式，默认） | `g_ctrl`（54）+ `semantic`（15）经系数矩阵算出的 174 个 GUI 值 |
| `false`（直接模式） | 原样返回 `gui_control_list` 的值 |

映射模式下的计算**与节点 `compute` 走的完全是同一份代码**：两者都调用 `dna_calib_node::calc_gui_values()`，因此命令返回的数值就是节点实际下发给 RigLogic 的数值，不存在“命令算一套、节点算另一套”的偏差。

系数来源：

- 节点上有 `face_map_coef`（元素数 ≥ 24012）时用它
- 否则用编译期默认的 `k_channel_coef_pos` / `k_channel_coef_neg`

计算规则（与节点一致）：

```
gui[i] = clamp( Σ_c ( coef_pos[c][i] · max(ctrl[c], 0) + coef_neg[c][i] · max(-ctrl[c], 0) ), -1, 1 )
```

通道定义见 [maya_dna_calib_node.md](maya_dna_calib_node.md) 的 5.2–5.3。

### 返回值

`MDoubleArray`，固定 **174** 项，下标与 `gui_control_list` 一一对应。

例如使用默认矩阵且只有 `g_ctrl[52] = 5` 时，返回的 `values[10]` 为 `-0.5`，其余分量为 `0`。

未赋值/未连线的元素按 `0` 返回。

### 失败

| 条件 | 表现 |
| --- | --- |
| 没有选中任何对象 | 命令失败（`RuntimeError`），消息 `此命令要求至少指定或选择 1 个参数` |
| 选中的不是 `doodle_dna_calib_node` | 命令失败，消息 `节点 <名> 不是 doodle_dna_calib_node` |

命令**不会**触发节点加载 DNA 文件，只读属性值，因此 DNA 文件缺失也不影响返回值。

### 调用示例

```python
import maya.cmds as cmds

node = "doodle_dna_calib1"
cmds.select(node)

values = cmds.doodle_dna_gui_value()

# 与通道名对照，找出哪些通道有值
names = cmds.doodle_dna_gui_names()
for i, (name, v) in enumerate(zip(names, values)):
    if abs(v) > 1e-9:
        print("%3d  %-32s %.5f" % (i, name, v))
```

对比映射模式与直接模式：

```python
cmds.setAttr(node + ".use_face_map", True)
mapped = cmds.doodle_dna_gui_value()

cmds.setAttr(node + ".use_face_map", False)
for i, v in enumerate(mapped):
    cmds.setAttr("%s.gui_control_list[%d]" % (node, i), v)
direct = cmds.doodle_dna_gui_value()

print("一致:", all(abs(a - b) < 1e-12 for a, b in zip(mapped, direct)))
```

MEL 侧：

```mel
select doodle_dna_calib1;
float $values[] = `doodle_dna_gui_value`;
```

### 备注

- 映射模式下返回 `clamp(-1, 1)` 后的结果；直接模式原样返回输入值
- 直接模式下若元素不存在于 `gui_control_list`，对应位置返回 `0`
- 命令只读，不修改节点属性，也不会因为读取而创建数组元素
- 与 `doodle_dna_gui_names` 配合使用：一个给值、一个给名称，下标对齐

### 相关文档

节点属性、通道对照表、映射矩阵与拟合命令见 [maya_dna_calib_node.md](maya_dna_calib_node.md) 与本文的 [`doodle_face_map_fit`](#doodle_face_map_fit)。
