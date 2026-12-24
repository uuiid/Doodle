# Maya 视口题头节点 `doodle_viewport_title`

本文件说明 `doodle_viewport_title` 节点的创建、接线与绘制行为。

该节点属于 Maya 插件节点，不是 HTTP 接口，不并入 [openapi.yaml](openapi.yaml) 的 `paths:`，与 [maya_commands.md](maya_commands.md) 同为独立文档。

---

## 1. 用途

在 Maya 视口固定位置显示一组题头信息，包括文件名、制作人、相机名称、焦距、时间轴帧信息和当天日期。

节点本身是 locator 形状节点，不绘制 3D 几何，只通过 Viewport 2.0 draw override 使用 `MHWRender::MUIDrawManager` 叠加文字。

---

## 2. 加载与创建

节点随 Maya 插件注册，需先加载插件：

```python
import os

build = r"E:\\build\\master\\Ninja_RelWithDebInfo"
os.environ["MAYA_MODULE_PATH"] = build + r"\\plug\\maya"

import maya.cmds as cmds
cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)
```

节点类型名为 `doodle_viewport_title`，节点类为 `MPxLocatorNode`（`MPxNode::kLocatorNode`），类型 ID 为 `0x00000004`。

```python
node = cmds.createNode("doodle_viewport_title", name="viewportTitleShape")
```

节点是 DAG 形状节点，需要存在于场景中才会在视口绘制。

### 接线示例

将相机形状节点的 `focalLength` 连接到节点的 `camera_focal_length`：

```python
cmds.connectAttr("perspShape.focalLength", node + ".camera_focal_length", force=True)
```

连接后：

- 焦距实时读取自所连接相机的 `focalLength`；
- 相机名称取自该连接源属性所属节点的父变换节点名称（例如连接 `perspShape.focalLength` 时显示 `persp`）。

覆盖文件名和制作人：

```python
cmds.setAttr(node + ".file_name_override", "shot_010.ma", type="string")
cmds.setAttr(node + ".producer", "张三", type="string")
```

---

## 3. 属性

节点只暴露以下三个业务属性：

| 属性 | 短名 | 类型 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `file_name_override` | `fno` | `string` | 空 | 非空时覆盖默认文件名；为空时显示当前 Maya 场景文件名 |
| `producer` | `prd` | `string` | `未知` | 制作人；为空时也显示 `未知` |
| `camera_focal_length` | `cfl` | `double` | `0` | 相机焦距输入，可连接相机形状节点的 `focalLength`；同时用于获取相机名称 |

三个属性均支持存储、读写和关键帧，`camera_focal_length` 可连接。

以下内容不设节点属性，均在绘制前实时获取：

- 开始帧、结束帧、当前帧
- 帧速率
- 当天日期
- 相机名称（从 `camera_focal_length` 的连接源获取）

---

## 4. 显示内容与取值规则

六个字段分别显示在视口边缘的六个位置（两行三列）：

| 位置 | 显示内容 | 内容来源 | 未设置 / 无效时的显示 |
| --- | --- | --- | --- |
| 左上 | `文件名: ...` | `file_name_override`；为空时取 `MFileIO::currentFile()` 的文件名（去掉目录，保留扩展名） | 当前场景未保存、文件名为空时显示 `untitled` |
| 中上 | `制作人: ...` | `producer` | 属性为空时显示 `未知` |
| 右上 | `相机名称: ...` | `camera_focal_length` 连接源 `MPlug::source()` 所属节点的父变换节点名称 | 未连接或取不到时显示 `未知` |
| 左下 | `焦距: ...` | `camera_focal_length` 的数值 | 数值为 `0`（绝对值小于 `1e-9`）时显示 `未知`；不显示单位 |
| 中下 | `帧: <开始> - <结束>   当前: <当前>   帧速率: <帧率>` | 开始帧、结束帧、当前帧由 `MAnimControl::minTime()` / `maxTime()` / `currentTime()` 按 Maya 当前时间单位实时读取；帧速率由 `MTime::uiUnit()` 枚举直接转换 | 无法识别的帧率单位显示 `未知` |
| 右下 | `日期: YYYY/MM/DD` | 本机当前日期（`std::chrono::system_clock` + 本地时间） | 无 |

### 4.1 相机名称与焦距

`camera_focal_length` 连接后：

1. 通过 `MPlug::asDouble()` 读取焦距数值；
2. 通过 `MPlug::source()` 取连接源属性；
3. 取连接源属性所属节点的父变换节点；
4. 通过父变换节点的 `MFnDependencyNode::name()` 获取相机名称。

只连接焦距属性即可，不需要额外的相机名称属性。未连接时焦距按属性自身值显示（默认 `0` 显示 `未知`），相机名称显示 `未知`。若手动设置非零焦距但没有连接，焦距显示该数值，相机名称仍为 `未知`。

### 4.2 帧速率枚举映射

帧速率直接按 `MTime::uiUnit()` 的枚举值映射为字符串，不做数值除法：

- 整数帧率直接显示对应数字，例如 `k24FPS` → `24`、`k30FPS` → `30`。
- 非整数帧率显示：`k23_976FPS` → `23.976`、`k29_97FPS` / `k29_97DF` → `29.97`、`k47_952FPS` → `47.952`、`k59_94FPS` → `59.94`、`k119_88FPS` → `119.88`。
- `k90FPS` 与 `k119_88FPS` 按 Maya 版本条件编译，其他非帧率单位或 `kUserDef` 显示 `未知`。

---

## 5. 绘制行为

绘制由 `viewport_title_draw_override`（继承 `MHWRender::MPxDrawOverride`）完成，使用 `MHWRender::MUIDrawManager::text2d()` 绘制屏幕空间文字。

- **刷新**：构造 draw override 时设置 `isAlwaysDirty = true`，每次视口刷新都会调用 `prepareForDraw()` 重新读取节点属性和场景状态。
- **显示范围**：不按相机筛选，所有视口都会绘制。
- **位置**：六个字段分两行三列固定在视口边缘。左列 x = `24`、中列 x = `viewportWidth / 2`、右列 x = `viewportWidth - 24`；上排背景框底部 y = `viewportHeight - 24 - 28`、下排背景框底部 y = `24`。左列使用 `kLeft`、中列使用 `kCenter`、右列使用 `kRight` 对齐。
- **样式**：字号 `20` 像素，字体 `Microsoft YaHei`，黄色不透明文字，不可选择（`kNonSelectable`）。
- **背景**：每段文字下方绘制一个半透明黑色矩形并设置 `kFlat` 填充，背景高度 `28` 像素，宽度按 GDI 对 `Microsoft YaHei` 20 像素文字的实际测量宽度加左右各 `10` 像素内边距；文字位置 y = 背景框底部 y + `1` 像素，使 20 像素字形在 28 像素背景框内上下各留约 `4` 像素；先绘制背景矩形、再绘制文字，确保背景在文字下层。
- **几何**：节点 `isBounded()` 返回 `false`，绘制适配器 `isBounded()` 返回 `false`，不参与视锥裁剪，也不显示 3D 几何。
- **图形 API**：`supportedDrawAPIs()` 返回 `MHWRender::kAllDevices`，`hasUIDrawables()` 返回 `true`。

样式和位置常量位于 `src/maya_plug/node/viewport_title_draw_override.cpp`。

---

## 6. 相关源码

- `src/maya_plug/node/viewport_title_node.h` / `.cpp`：节点属性与注册
- `src/maya_plug/node/viewport_title_draw_override.h` / `.cpp`：视口绘制、数据读取与格式化
- `src/maya_plug_mll/main.cpp`：节点和 draw override 的注册入口
