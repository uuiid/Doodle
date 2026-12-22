# 前端对接说明：本地任务提交接口重构与图片合成视频字幕

本文档面向前端（`E:\source\kitsu`），说明本次后端两项变更以及前端需要同步修改的调用：

1. 原 `POST /api/doodle/task` 按任务类型拆分为 5 个独立 URL，请求体不再使用 `task_data` 嵌套结构。
2. `POST /api/doodle/task/image_to_move` 新增可选字段 `subtitle`，支持普通文字字幕和帧进度字幕两种互斥模式。

`GET /api/doodle/task`、`PATCH/DELETE /api/doodle/task/{id}`、检查 Maya、生成 uesk、更新 UE/视频/合成文件、导出动画等其它接口保持不变。

## 1. 本地任务提交接口变化

### 1.1 旧的提交方式

旧前端统一调用：

```text
POST /api/doodle/task
```

请求体把任务参数放在 `task_data` 中：

```json
{
  "name": "EP001_SC001.ma",
  "source_computer": "本机",
  "path": "D:/work/EP001_SC001.ma",
  "type": "export_fbx",
  "task_data": {
    "path": "D:/work/EP001_SC001.ma",
    "camera_film_aperture": 1.78,
    "image_size": { "width": 1920, "height": 1080 },
    "create_play_blast": true
  }
}
```

旧 `POST /api/doodle/task` 已移除，不能再调用。

### 1.2 新 URL 对照表

| 旧前端 `type` | 任务含义 | 新 URL | 后端参数结构 |
| --- | --- | --- | --- |
| `export_fbx` | 导出 FBX | `POST /api/doodle/task/export_fbx` | `export_fbx_arg` |
| `export_sim` | 解算（布料模拟） | `POST /api/doodle/task/cloth_sim` | `qcloth_arg` |
| `replace_maya_ref` | 替换 Maya 引用文件 | `POST /api/doodle/task/replace_file` | `maya_exe_ns::replace_file_arg` |
| `merge_video` | 图片合成视频 | `POST /api/doodle/task/image_to_move` | `doodle::detail::image_to_move` |
| `connect_video` | 连接视频 | `POST /api/doodle/task/connect_video` | `doodle::detail::connect_video_t` |

说明：

- 新接口都会在服务端预置对应的 `type`（分别为 `export_fbx`、`export_sim`、`replace_maya_ref`、`merge_video`、`connect_video`），前端可以继续传当前的 `type`，也可以不传。
- 除 `POST /api/doodle/task/image_to_move` 使用 `http_function`（不校验请求头）外，其余新接口继承 `local_http_fun`，请求头需要携带登录令牌（与其他本机任务接口一致）；未带令牌返回 `401`，响应体为 `{"error": "请先登录", "code": ...}`。
- 响应仍是任务对象 `server_task_info` 的 JSON，HTTP 状态码为 `201`；其中 `command` 是服务端整理后的参数结构 JSON。

### 1.3 请求结构体调整：去掉 `task_data`，字段平铺到顶层

新接口的请求体 = `server_task_info` 的字段 + 对应任务参数字段，二者**都放在请求体顶层**，不再有 `task_data` 这一层。

公共字段：

| 字段 | 说明 |
| --- | --- |
| `name` | 必填，任务名称 |
| `source_computer` | 必填，提交任务的计算机 |
| `status` | 可选，默认 `submitted` |
| `path` | 各任务参数结构使用的文件路径（见下方各任务示例） |
| `type` | 可选；服务端已按 URL 预置，前端保留当前值也不影响 |
| `submitter` / `run_computer_id` / `task_id` | 服务端会覆盖为 nil uuid（`export_fbx` 例外：顶层 `task_id` 会作为 Kitsu 任务 id 传给 `export_fbx_arg`） |

提示：`id` 等前端内部字段后端会忽略；不要因为请求里多了 `id` 就以为需要改后端。

#### export_fbx

```json
{
  "name": "EP001_SC001.ma",
  "source_computer": "本机",
  "type": "export_fbx",
  "path": "D:/work/EP001_SC001.ma",
  "camera_film_aperture": 1.78,
  "image_size": { "width": 1920, "height": 1080 },
  "create_play_blast": true
}
```

可选字段：`task_id`（Kitsu 任务 id）、`only_upload`、`frame_in`、`frame_out`、`out_path_file`，以及 `export_fbx_arg` 的其它字段。

#### export_sim（解算）

```json
{
  "name": "EP001_SC001.ma",
  "source_computer": "本机",
  "type": "export_sim",
  "path": "D:/work/EP001_SC001.ma",
  "camera_film_aperture": 1.78,
  "image_size": { "width": 1920, "height": 1080 },
  "replace_ref_file": true,
  "sim_file": true,
  "export_file": true,
  "create_play_blast": true,
  "project": {
    "code": "EP001",
    "path": "D:/projects/EP001",
    "asset_root_path": "assets"
  }
}
```

注意：`project.path` 与 `project.asset_root_path` 必须存在，服务端会拼接出 `sim_path = project.path / project.asset_root_path / "CFX"`。

#### replace_maya_ref

```json
{
  "name": "EP001_SC001.ma",
  "source_computer": "本机",
  "type": "replace_maya_ref",
  "path": "D:/work/EP001_SC001.ma",
  "file_list": [
    ["D:/work/old.ma", "D:/work/new.ma"]
  ]
}
```

#### merge_video（图片合成视频）

```json
{
  "name": "EP001_SC001",
  "source_computer": "本机",
  "type": "merge_video",
  "path": "D:/images/EP001_SC001",
  "out_path": "D:/out/EP001_SC001.mp4",
  "image_size": { "width": 1920, "height": 1080 },
  "subtitle": {
    "text": "字幕内容",
    "position": "bottom_center"
  }
}
```

`subtitle` 是可选字段，详细结构见第 2 节。

`shot`、`episodes`、`user_name` 已从 `image_to_move` 结构中删除，前端无需再发送；旧请求即使携带这三个字段，后端也会忽略。

#### connect_video

```json
{
  "name": "EP001_SC001.mp4-EP001_SC010.mp4",
  "source_computer": "本机",
  "type": "connect_video",
  "out_path": "D:/out/EP001_SC001-EP001_SC010",
  "paths": [
    "D:/work/EP001_SC001.mp4",
    "D:/work/EP001_SC010.mp4"
  ],
  "image_size": { "width": 1920, "height": 1080 }
}
```

#### 其余任务类型

`auto_light`、`auto_light_distributed`、`extract_caption`、`watermark` 不走这 5 个新接口：

- `watermark` 继续走 `/api/actions/tools/add-watermark`；
- `extract_caption` 仍是前端本地处理；
- 分布式自动灯光/导出继续走 `/api/actions/local/task/run` 等分布式接口。

## 2. `merge_video` 的字幕字段

`POST /api/doodle/task/image_to_move` 的请求体顶层新增可选字段 `subtitle`。两种字幕模式**互斥**，由 `subtitle.text` 的 JSON 类型决定：

| `subtitle.text` 的值 | 字幕类型 | 显示时机 |
| --- | --- | --- |
| 字符串（非空） | 普通文字字幕 | 整个视频全程显示 |
| 两个整数的数组 `[start_frame, end_frame]` | 帧进度字幕 | 每一帧都显示；`start_frame` / `end_frame` 是 Maya 等软件中动画排屏的起始/结束帧范围，只用于显示文本 |

`position` 两种模式都可选，取值是 6 个固定字符串：

| 值 | 位置 |
| --- | --- |
| `top_left` | 左上 |
| `top_center` | 中上 |
| `top_right` | 右上 |
| `bottom_left` | 左下 |
| `bottom_center` | 中下（缺省值） |
| `bottom_right` | 右下 |

### 2.1 普通文字字幕

```json
{
  "subtitle": {
    "text": "本镜头仅供内部审核",
    "position": "top_left"
  }
}
```

- 字幕内容完全由前端提供。
- 整个视频每一帧都会绘制。
- `text` 为空字符串会返回 `400`。

### 2.2 帧进度字幕

```json
{
  "subtitle": {
    "text": [1001, 1053],
    "position": "bottom_center"
  }
}
```

- 数组含义：`[start_frame, end_frame]`，服务端校验 `0 <= start_frame <= end_frame`。
- `start_frame` / `end_frame` 是 Maya 等软件中动画排屏（playblast）的起始/结束帧范围，**不是**视频帧过滤区间；帧进度字幕每一帧都显示，这两个值只参与拼接显示文本。
- 当前帧由服务端在视频逐帧渲染时计算，前端不传。
- 显示文本格式为：

```text
{start_frame}/{current_frame + start_frame}/{end_frame}
```

其中 `current_frame` 是视频渲染循环中从 `0` 开始的当前帧序号，每渲染一帧 +1。

示例：`start_frame = 1001`、`end_frame = 1053`，视频第 0 帧显示 `1001/1001/1053`，第 1 帧显示 `1001/1002/1053`，最后一帧（第 52 帧）显示 `1001/1053/1053`；即使前端传入的 `start_frame` 大于视频总帧数，字幕仍然每一帧都显示。

### 2.3 校验与错误

以下情况后端返回 `400`（JSON 响应体带错误信息）：

- `subtitle` 不是对象；
- `subtitle` 缺少 `text`；
- `subtitle.text` 既不是字符串，也不是长度为 2 的整数数组；
- 字符串为空；
- 帧范围不是整数、`start_frame < 0` 或 `end_frame < start_frame`；
- `position` 不是上述 6 个字符串之一；
- `subtitle` 中出现 `text`、`position` 之外的字段（例如旧的 `type`、`start_frame`、`end_frame` 顶层字段）。

`subtitle` 省略时视频不绘制字幕。`subtitle` 为 `null` 也属于不合法（返回 `400`），如果暂时没有字幕配置请直接不要发送该字段。

## 3. 前端仓库需要做的修改

对应前端仓库为 `E:\source\kitsu`。需要修改两个文件：

1. `src/store/api/doodlework.js`
2. `src/store/modules/doodlework.js`

### 3.1 `src/store/api/doodlework.js`

把 `submitWorkTask` 改为根据 `task.type` 选择新 URL：

```js
  submitWorkTask(task, localPath = '', isVisitor = false, project_id = '') {
    if (isVisitor) {
      const path = `/api/actions/projects/${project_id}/export-anim-fbx`
      return client.ppost(path, task)
    }
    const taskPaths = {
      export_fbx: '/api/doodle/task/export_fbx',
      export_sim: '/api/doodle/task/cloth_sim',
      replace_maya_ref: '/api/doodle/task/replace_file',
      merge_video: '/api/doodle/task/image_to_move',
      connect_video: '/api/doodle/task/connect_video'
    }
    const path = taskPaths[task.type]
    if (!path) {
      return Promise.reject(new Error(`不支持的任务类型: ${task.type}`))
    }
    return client.ppost(localPath + path, task)
  },
```

### 3.2 `src/store/modules/doodlework.js`

把所有提交给本地任务接口的参数字段从 `data.task_data.xxx` 改为 `data.xxx`，即把原 `task_data` 内的字段平铺到任务对象顶层。

#### 基类 `DoodleWorkBase.formatData`

```js
  formatData(file) {
    const resolution = this.formatResolution(file)
    const data = {
      id: uuid(),
      name: file.name,
      status: 'assigned',
      path: file.path,
      camera_film_aperture: Number(this.getFilmAperture(file)),
      image_size: {
        width: resolution.width || 1920,
        height: resolution.height || 1080
      },
      source_computer: '本机',
      submitter:
        user.state.user?.id || 'CB3b915c-2F16-cE9d-c2cE-b45B5ebb583a',
      run_computer_id: 'CB3b915c-2F16-cE9d-c2cE-b45B5ebb583C',
      type: this.name
    }
    this.formatDataState(data)
    return data
  }
```

#### `DoodleWorkFbx`

```js
  formatDataState(data) {
    data.create_play_blast =
      this.task_data_filed.get('create_play_blast').checked
  }
```

#### `DoodleWorkReplaceMaya`

```js
  formatDataState(data) {
    data.file_list = [...this.replaceFiles.values()]
  }
```

#### `DoodleWorkAbc`

```js
  formatDataState(data) {
    data.create_play_blast =
      this.task_data_filed.get('create_play_blast').checked
    data.replace_ref_file =
      this.task_data_filed.get('replace_ref_file').checked
    data.sim_file = this.task_data_filed.get('sim_file').checked
    data.export_file = this.task_data_filed.get('export_file').checked
  }

  formatData(file) {
    const data = super.formatData(file)
    data.project = this.productions.filter(
      production => production.code === file.name.split('_')[0]
    )[0]
    return data
  }
```

#### `DoodleWorkAutoLight`

```js
  formatDataState(data) {
    data.is_sim = this.task_data_filed.get('is_sim').checked
    data.layering = this.task_data_filed.get('layering').checked
    data.bind_skin = this.task_data_filed.get('bind_skin').checked
  }
```

```js
  formatData(file) {
    const data = super.formatData(file)
    const shotData = this.formatShotName(file.name)
    data.episodes = shotData.episodes
    data.shot = {
      shot: shotData.shot,
      shot_enum: shotData.shot_enum
    }
    data.project = this.productions.filter(
      production => production.code === file.name.split('_')[0]
    )[0]
    return data
  }
```

#### `DoodleWorkMergeVideo`

去掉 `data.task_data.image_to_move = null`；`image_to_move` 只使用 `path`、`out_path`、`image_size` 和可选的 `subtitle`，父类 `DoodleWorkAutoLight` 额外带入的 `shot`、`episodes`、`project` 字段在后端不再使用，建议一并删除：

```js
  formatData(file) {
    const data = super.formatData(file)
    const path = require('path')
    delete data.camera_film_aperture
    delete data.project
    delete data.episodes
    delete data.shot
    data.out_path = path.join(
      doodleWorkStore().state.outPath,
      file.name + '.mp4'
    )
    return data
  }
```

#### `DoodleWorkConnectVideo`

去掉 `data.task_data.connect_video = null` 和原有的 `task_data` 删除语句；`connect_video` 只使用 `out_path`、`paths` 和 `image_size`，在父类已删除其它字段的基础上再删除 `path`：

```js
  formatData(file) {
    const data = super.formatData(file)
    delete data.path
    return data
  }
```

`DoodleWorkWatermark` 覆盖了自己的 `formatData`，仍走 `addWatermark` 接口，不受影响。

### 3.3 其它前端文件

- `src/components/modals/AddDoodleWork.vue` 中 `work[1].task_data?.path || work[1].path` 仍可正常工作，因为新结构保留了顶层 `path`；如需更干净可以简化为 `work[1].path`。
- `task_data_filed` 只是前端 UI 状态 Map 的名字，与请求体字段无关，不需要重命名。
- `TableList.vue` 的 `work.task_data[key]` 只在 `type === 'boolean'` 的列使用；目前 DoodleWork 列表没有该类型列，本次不强制修改。

## 4. 修改后的完整请求示例

### 4.1 导出 FBX

```js
const task = {
  id: 'frontend-local-id',
  name: 'EP001_SC001.ma',
  status: 'assigned',
  path: 'D:/work/EP001_SC001.ma',
  camera_film_aperture: 1.78,
  image_size: { width: 1920, height: 1080 },
  create_play_blast: true,
  source_computer: '本机',
  submitter: 'CB3b915c-2F16-cE9d-c2cE-b45B5ebb583a',
  run_computer_id: 'CB3b915c-2F16-cE9d-c2cE-b45B5ebb583C',
  type: 'export_fbx'
}

await doodlework.submitWorkTask(task, localHttpPath)
// -> POST {localHttpPath}/api/doodle/task/export_fbx
```

### 4.2 图片合成视频（带帧进度字幕）

```js
const task = {
  id: 'frontend-local-id',
  name: 'EP001_SC001',
  status: 'assigned',
  path: 'D:/images/EP001_SC001',
  image_size: { width: 1920, height: 1080 },
  out_path: 'D:/out/EP001_SC001.mp4',
  source_computer: '本机',
  submitter: 'CB3b915c-2F16-cE9d-c2cE-b45B5ebb583a',
  run_computer_id: 'CB3b915c-2F16-cE9d-c2cE-b45B5ebb583C',
  type: 'merge_video',
  subtitle: {
    text: [0, 150],
    position: 'bottom_center'
  }
}

await doodlework.submitWorkTask(task, localHttpPath)
// -> POST {localHttpPath}/api/doodle/task/image_to_move
```

如果暂时不做字幕 UI，直接不传 `subtitle` 即可；后续要做字幕 UI 时，在 `DoodleWorkMergeVideo.formatData` 里根据用户输入给 `data.subtitle` 赋值即可，例如：

```js
// 普通文字字幕
data.subtitle = { text: '字幕内容', position: 'top_left' }

// 帧进度字幕
data.subtitle = { text: [0, 150], position: 'bottom_center' }
```

## 5. 联调检查清单

- [ ] 确认不再向 `/api/doodle/task` 发 `POST`。
- [ ] 五个任务类型分别命中第 1.2 节的新 URL。
- [ ] 请求体顶层不再有 `task_data`；所有参数平铺到顶层。
- [ ] `export_sim`（`cloth_sim`）请求体包含 `project.path` 与 `project.asset_root_path`。
- [ ] `export_fbx` 如需回传 Kitsu，顶层携带 `task_id`。
- [ ] `merge_video` 字幕字段符合第 2 节两种互斥结构之一；不配置时省略 `subtitle`。
- [ ] `GET /api/doodle/task`、`PATCH/DELETE /api/doodle/task/{id}` 等其它接口的调用保持不变。
- [ ] 除 `image_to_move` 外的新接口请求携带登录令牌；401 时检查本机接口鉴权头/cookie。

## 6. 前端仓库补丁

由于本会话的工作区仅包含后端仓库，前端仓库 `E:\source\kitsu` 需要由有写权限的一方应用以下改动。两个文件修改后的完整对比见第 3 节；最小改动可直接按 3.1、3.2 的代码块替换对应方法。
