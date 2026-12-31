# test_js — Doodle HTTP / WebSocket 契约测试

基于 **Playwright Test** 的接口契约测试。除个别 WebSocket 用例外，全部通过 Playwright 的
`request` fixture 直接打 HTTP 接口，**不启动浏览器**——Playwright 在这里只作为 test runner
使用，提供并行执行、HTML 报告、trace 与 `--ui` 调试界面。

## 运行

```powershell
cd E:\Doodle\test_js

# 需要先启动 Doodle 服务端（默认 http://localhost:50025）
npx playwright test                    # 跑全部
npx playwright test seedance2.js       # 跑单个文件
npx playwright test -g "创建子项目"      # 按标题过滤
npx playwright test --list             # 只列出用例，不执行
npx playwright test --ui               # 交互式调试
npx playwright show-report             # 打开上次的 HTML 报告
```

对应的 npm 脚本：`npm test`、`npm run test:list`、`npm run test:ui`、`npm run test:report`。

面部捕捉用例需要 `--local` 服务端与样本视频，见下文「面部捕捉」一节（`npm run test:face_capture`）。

## 配置

`playwright.config.js` 里 `baseURL` 取自环境变量 `DOODLE_BASE_URL`，默认
`http://localhost:50025`（即 Doodle 本地服务端）。测试文件内的 URL 来自
`test/config.js` 导出的 `URL`，同样读该环境变量。

单 worker 串行执行是刻意的：这些用例会真实建/删业务数据，串行可避免相互踩踏。

## 环境变量

| 变量 | 默认值 | 作用 |
| --- | --- | --- |
| `DOODLE_BASE_URL` | `http://localhost:50025` | 被测服务端地址 |
| `AI_GATEWAY_ENTITY_ID` | `019e8267-2505-70d6-8050-430e4565ad8e` | AI 推理网关用例的归属实体 id；需存在且 JWT 人员有项目权限、存在可用 AI 工作室密钥 |
| `MULTIPART_TEST_FILE` | `E:/cache/down/sadsadasd.mp4` | multipart 上传用例的源文件 |
| `MULTIPART_TASK_ID` | 内置 uuid | multipart 用例关联的任务 id |
| `APIPY_REFERENCE_FILE` | `D:\\tets.png` | apipy_image 后端参考图源文件 |
| `SEEDANCE2_REFERENCE_FILE` | `D:\\无标题(1).jpg` | 实体参考图上传源文件 |
| `SEEDANCE2_DEPTH_FILE` | `D:\\test_files\\test_depth.mp4` | 深度估计上传源文件 |
| `ANIMATION_MODEL_PATH` | `D:\\ai_mod\\onnx-models--nvidia--Kimodo-SOMA-RP-v1.1` | 动画训练用例的模型目录 |
| `DOODLE_VIDEO_SAMPLE` | `D:/test_files/ai/xuyang_data_set/xy_00.mov` | 视频截图用例的样本视频 |
| `SOCKET_IO_CONNECTION_COUNT` | `20` | socket.io 并发连接数 |
| `DISTRIBUTED_WORKER_COUNT` | `20` | 分布式工作机并发连接数 |
| `DISTRIBUTED_WORK_URL` | 由 `DOODLE_BASE_URL` 推导 | 工作机 WebSocket 地址 |
| `DOODLE_ROOT` | `<仓库>/build/root` | 服务端 `--root` 指向的目录，面部捕捉据此定位会话目录 |
| `FACE_CAPTURE_SESSIONS_DIR` | `$DOODLE_ROOT/face_capture/sessions` | 面部捕捉会话目录（测试往这里铺样本）|
| `FACE_CAPTURE_SAMPLE` | `build/shi_ping/MySlate_20/front-1-wide-5s.mp4` | 面部捕捉用例用的样本视频（原片前 5 秒，约 150 帧）|
| `FACE_CAPTURE_SEED_DIR` | `build/shi_ping/MySlate_20_face_test` | 提供 `face_curves.dhfc` 的种子目录 |
| `FACE_CAPTURE_UE_PROJECT` | `E:\ue_main_test\ue_main_test.uproject` | 转码提交任务时 `ue_project` 指向的工程 |
| `FACE_CAPTURE_WAIT_MS` | `20000` | 转码用例轮询终态的最长时间 |
| `FACE_CAPTURE_TRANSCODE_E2E` | 未设置 | 设为 `1` 时要求转码真的解算成功（`completed`）|
| `KITSU_COOKIES` | 读注册表 `HKLM:\SOFTWARE\Doodle` 的 `kitsu_cookies` | 面部捕捉用例提交请求带的 token（`build_script/backup.ps1:3` 同一个值）；设置后优先于注册表 |
| `IMAGE_TO_MOVE_DIR` | `D:/test_files/test_image/DW_ep0020_sc002` | 图片合成视频用例的图片序列目录（53 张 1920x1080 PNG）；缺失时用例自动跳过 |
| `IMAGE_TO_MOVE_OUTPUT_DIR` | `<仓库>/build/test_image_to_move/output` | 图片合成视频用例输出目录（临时产物只写 `build/`）；用例需要本机 `ffmpeg` / `ffprobe` |

**依赖本机文件的用例在文件缺失时会自动 `test.skip()`**，而不是硬失败——所以整套测试
可以在没有这些素材的机器上跑完，只会跳过相应条目。

## 文件与结构

| 文件 | 覆盖范围 |
| --- | --- |
| `config.js` | 共享配置：URL / JWT / authHeader / 常量 / `filePart` 等工具 |
| `helpers.js` | `readJson` / `readBuffer` / `expectError` / `waitFor` / `pngSignatureHex` |
| `mcp.js` | `/api/ai/mcp`：官方 TypeScript SDK v2 连接、工具发现、14 个只读工具及 `create_project`；HTTP 错误、认证、分页及数据权限 |
| `seedance2.js` | seedance2 子项目 / 剧集 / 实体 / 类别 / 任务（含 transfer_station、apipy_image 两个后端） |
| `ai_gateway.js` | OpenAI Responses 推理网关 `/ai-gateway/v1/responses`：JWT/实体头校验、参数校验，以及 seedance2 后端 `deepseek-v4-1-flash-1214-261214`、kmt_image 后端 `gpt-6.3-astra` 的非流式/流式推理（真实调用上游并计费；其余后端未接入） |
| `canvas.js` | seedance2 无限画布：画布 / 节点 / 连线 / 可见人员、鉴权、枚举与默认值 |
| `test_data_user.js` | 登录、鉴权、授权、用户上下文、todo 查询 |
| `test-loc.js` | 本地作业提交（maya 检查、替换引用、自动灯光）、视频截图、socket.io 事件 |
| `image_to_move.js` | 图片合成视频（`POST /api/doodle/task/image_to_move`）：无字幕/六位置文字字幕/帧进度字幕视频产出校验、字幕渲染位置与时间区间、字幕字段 400 校验与 401 鉴权 |
| `test-model_library.js` | 模型库资产树与资产的增删改查 |
| `test-attendance.js` | 自定义考勤与自定义任务条目 |
| `test-work_xlsx_task_info.js` | 工作表自定义条目与考勤查询 |
| `multipart_body_test.js` | 评论预览文件 multipart 上传与错误处理 |
| `animation_train.js` | AI 动画训练（独立端口 `:50024`） |
| `socket_io.js` | socket.io 连接与并发连接 |
| `distributed_work.js` | 分布式工作机 WebSocket 上线与回执 |
| `face_capture.js` | 面部捕捉（仅 local 路由）：前端录制视频上传（含自动命名 `录屏_<n>`）/ 录制列表与详情 / 改名 `PATCH` 与 `recording.json` 元数据 / 视频与动捕曲线下载 / 转码任务 / 推流路由已移除 / 鉴权 |
| `shots_with_tasks.js` | `GET /api/data/shots/with-tasks`：CTE 分页以镜头为单位、任务分组、sequence/entity_type/`production_mode` 过滤、排序、鉴权 |
| `sequences_with_tasks.js` | `GET /api/data/sequences/with-tasks`：CTE 分页以序列为单位、任务分组、`production_mode` 过滤、排序、鉴权 |
| `assets_with_tasks.js` | `GET /api/data/assets/with-tasks`：资产列表、`production_mode` 单值/多值过滤、分页、鉴权 |
| `column_name.js` | 列名生成规则（测试路由 `GET /api/doodle/test/column-name`）：storage 返回裸列名、各列子类按 `to_sql_ctx` 拼接 |
| `chunked_body.js` | 分块传输响应（测试路由 `GET /api/doodle/test/chunked-body`）：`Transfer-Encoding: chunked`、无 `Content-Length`、逐段到达、连接复用与 HEAD |
| `casting.js` | `PUT /api/data/projects/{project_id}/entities/{entity_id}/casting`：重复提交同一批资产时 `entity_link` 不累积、标签/次数原地更新、后一个镜头接管资产时序列级 link 不被删掉重建、清空、404/500 与鉴权 |

### MCP（`mcp.js`）

`create_project` 用例覆盖工具读写标记和参数 Schema、默认值、项目字段落库和 Open 状态、创建者可见性、角色权限及非法参数不写入。仅检查创建工具可用 `npm run test:mcp -- -g create_project`。

使用 Node.js 20+，在 `test_js` 执行 `npm install`，将 `DOODLE_BASE_URL` 指向本地测试版服务（`--local` 和独立可写 `--dbPath`），再运行 `npm run test:mcp`。不要指向生产服务。无需真实用户 Cookie 或模型 API Key。

测试通过 `debug/sql` 创建随机 UUID 的测试账号和项目，走 `/api/auth/login` 获取 Bearer，结束后清理本组数据。业务请求使用 `@modelcontextprotocol/client` 的 `Client` 和 `StreamableHTTPClientTransport`，显式指定 `versionNegotiation.mode.pin = '2026-07-28'`，不回退到旧协议。使用 Playwright `request` 补充 SDK 不会发送的异常报文及 HTTP 响应头断言。工具清单的原始 HTTP 断言与 SDK `listTools()` 的协议校验分开执行。

### 镜头带任务列表（`shots_with_tasks.js`）

`GET /api/data/shots/with-tasks`（`shots.cpp: make_shots_with_tasks_result`）用 CTE 分页：
实体选择在 `entity_cte` 里完成 `ORDER BY` + `LIMIT/OFFSET`，任务与 assignee 的连接放在外层，
所以 **`offset`/`limit` 以镜头为单位**，一个镜头挂多少任务都只占一条记录（改动前是按任务行分页）。

用例**自己造数**（`projects` / `entities` / `tasks` / `assignations`），走 `POST /api/doodle/debug/sql`，
用例结束在 `afterAll` 里按自己的 project 级联删掉，不依赖库里既有数据。要求：

- 服务端必须是 **`doodle_kitsu_supplement_test.exe` 的 `--local` + `--dbPath`**（debug/sql 只在测试 exe 注册，且需要可写磁盘库）；
- 库里必须已有 `JWT.sub` 对应的 `person` 记录，否则前置检查判 401 → 用例整体 `skip`。

```powershell
kitsu_server_start -mode local -port 50120 -root E:\\Doodle\\build\\test_root `
                   -dbPath E:\\Doodle\\build\\test_db\\shots_cte.db
# 用 kitsu_playwright_test 时把 baseUrl 指到 http://127.0.0.1:50120
```

> ⚠️ ORM 的 `uuid` 列存的是 **16 字节 BLOB**（`sqlite_stmt.h` 的 `sqlite_statement_binder<uuid>`），
> 用 SQL 造数时 uuid 必须写成 `X'<32位十六进制>'`。写成 `"...uuid..."` 会被 SQLite 当标识符（错误 28），
> 写成 `'...uuid...'` 则是 TEXT，与 BLOB 永远比较不相等，接口会静默返回空数组。

**用例按现状断言的已知行为**（不在本次改动范围内，未修）：

1. `episode_id` / `episode_name` 实际返回的是**场次**的值。CTE 里的 `LEFT JOIN entity AS episode ON (sequence."uuid" == episode."uuid")`
   把 episode 别名绑到了 sequence 自身，传真实的剧集 id 过滤恒为空。
2. 同一镜头的多个 assignee 会让**任务在 `tasks[]` 里重复出现**（分组循环不按任务去重）。
3. `person_id` 查询参数与过滤逻辑**已移除**（原先按任务过滤；CTE 分页后该条件无法停留在 CTE 层）。
4. 散镜头（无 `parent_id`）的 `sequence_id` 是 `null`，排序上 NULL 排在最前。



这些路由**只**注册在 `create_kitsu_local_route()`（`face_capture.h`），生产服务没有，
所以必须先以 `--local` 拉起服务端，并让它与测试跑在同一台机器上（用例直接往会话目录写文件）。

**录制模型已改为前端录制 + 上传**：后端不再采集摄像头、不再推流，`align.json` 已删除。
`/devices`、`/stream`、`POST /recordings`、`POST /recordings/stop` 也已删除，
用例只断言它们返回 404。`face_capture.js` 共 58 个用例，覆盖已移除路由 / upload /
recordings / 改名与元数据 / 详情 / 产物下载 / 转码 / 推流路由已移除 / 鉴权九组。

**会话名与 `recording.json`**（`core/face_capture/capture_session.cpp`）：每个会话目录有一份
`recording.json`，结构是 `{"name", "created_at", "transcode": {"status", "frames", "curves"}}`。

- 上传时自动生成 `name` 为 `录屏_<n>`（扫描现存 `recording.json` 取最大 `n` + 1，序号不复用）
  并写入 `created_at`（`%FT%TZ`，UTC 秒）；`transcode` 段初始为空。
- `GET /recordings` 与 `GET /recordings/{id}` 都返回 `name` / `created_at`；
  目录里没有 `recording.json`（历史会话、或测试直接铺目录）时都是空字符串 `""`。
- `PATCH /recordings/{id}` 只改 `name`：剥除首尾空白、上限 64 字符、不校验重名、
  不重命名会话目录，也不动 `created_at` / `transcode` 段。缺 `name`、非字符串、
  纯空白、超长都返回 422，目录不存在返回 404。

> ⚠️ **会话目录必须与 `FACE_CAPTURE_SESSIONS_DIR` 一致**。服务端实际根目录由启动参数
> `--root` 决定：`doodle_kitsu_supplement_test.exe` 默认落在 `<exe 目录>/test_data`，
> 生产 exe 落在配置的 cache root（本机常见是 `D:/kitsu_data`），
> 而 `config.js` 默认推 `<仓库>/build/root`。两者不一致会导致 upload / seed 的落盘断言失败。
> 起服务时显式传 `--root`，或跑用例时用 `env: {FACE_CAPTURE_SESSIONS_DIR: "<真实目录>"}` 指过去。

```powershell
# 1. 起服务（dsh-kitsu-supplement 插件；root 与下面的 DOODLE_ROOT 保持一致）
# 可执行文件由插件按会话工作区与 git 分支解析，不传路径；要跑真实外部进程就只换 exeName
kitsu_server_start -mode local -port 50136 -root E:\Doodle\build\root -dbPath E:\Doodle\build\root\live.db `
                   -exeName doodle_kitsu_supplement.exe -readyPath /api/doodle/local/face_capture/devices

# 2. 跑用例
$env:DOODLE_BASE_URL = "http://127.0.0.1:50136"
npm run test:face_capture

# 3. 停服
kitsu_server_stop -port 50136
```

用例不录屏。上传组走真实接口：把样本视频字节以 `Content-Disposition: take.webm` / `take.mp4`
POST 到 `/recordings/upload`，断言落盘文件名与随后各接口的可见性；其余组把样本视频复制成
`<会话目录>/<uuid>/take.webm`（或 `take.mp4`）、复制一份 `face_curves.dhfc`、放 3 个 1×1 PNG 到
`frames/`，走真实的 HTTP 契约。每个用例结束会把铺出来的会话目录删掉。

转码部分只做 **A 层**：断言 404/422 分支、提交后单条与全量两个通道可见、终态落在
`completed` / `failed` 之内。真实解算需要 UE 工程 + 插件版本服务，等不到终态时用例带日志
`skip`；`FACE_CAPTURE_TRANSCODE_E2E=1` 时才要求终态是 `completed` 且产出 `curves/face_curves.dhfc`。

**记录在案的已发现缺陷**（用例按现状断言，不修）：

1. `face_curves.dhfc` 的 `content-type` 是 `application/octet-stream`，但服务端对 HEAD 请求
   仍会带上 `content-length` 与文件本体，node 的 HTTP 客户端解析 HEAD 响应时会报
   `HPE_INVALID_CONSTANT` —— 客户端不能对这个 URL 发 HEAD（`http_body.cpp:194-206`）。
2. `Range: bytes=0-15` 这类「有上界」的 Range 被忽略，返回 200 + 整个文件；
   只有 `bytes=N-` 形式会返回 206（`http_body.cpp:239-262`）。
3. 服务端把 `count` 写成无符号，`GET /recordings` 的 `count` 与 `data.length` 一致；但
   `server_task_info` 里没有 `progress` 字段，进度只走 socket.io 广播，HTTP 侧查不到。
4. 转码 POST 的 `type` 字段是 `export_fbx`（`server_task_info` 的默认类型），
   与 `preview_id`/`ue_project` 的语义不一致，前端若要按 type 区分需要自行匹配。
5. 删除正在转码的会话时，服务端 `remove_all` 撞上仍被打开的文件，返回
   `500 filesystem_error`，而不是 409 —— 用例没有对这一点建断言（依赖时序）。

`main` 是一个**独立的 socket.io 测试服务端**（监听 50025），用于验证 socket.io 客户端，
与 Doodle 的 C++ 服务端无关；它不是 Playwright 测试文件。

## 关于原始 mocha 版本的已知缺陷

从 mocha + superagent + chai 迁移过来时，顺手修掉了若干原本就必挂 / 引用缺失的问题。
如果后续对比历史版本，这些差异是刻意的：

1. `JWT` 被使用但未 import（`test_data_user.js`、`test-model_library.js`、
   `test-work_xlsx_task_info.js`）——原样运行必然 `ReferenceError`。
2. `test-attendance.js` 的「自定义任务条目」断言的时间与请求体里发的时间不一致
   （断言 `2025-03-05`，实发 `2025-04-10`），已改为断言实发值。
3. `test-work_xlsx_task_info.js` 的「添加自定义条目」先断言 `req.body` 是数组，
   又去读 `req.body.start_time`（数组上不存在该属性），已改为读 `req.body[0]`。
4. `test-loc.js` 的「获取视频截图 end」原本依赖 mocha 的 done 回调，
   已改写为直接 await 请求；「连接事件测试」把 `afterEach` 写在 `it` 内部的用法
   已改为 `try/finally` 关闭 socket。
5. 原先硬编码的本机绝对路径改为环境变量可覆盖，并在文件缺失时跳过。

## 与 C++ 单元测试的关系

本目录是**集成测试**，需要真实运行的服务端，与 `<../build/<分支>/Ninja_debug/bin>` 下的 exe
那套 C++ 单元测试（`src/test/core/`，覆盖数据库 / 视频图片解码）互不替代：
后者不需要服务端，前者验证 HTTP 契约。
