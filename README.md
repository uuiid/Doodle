# Doodle

面向动画制作流水线的 C++20 工具集与后端服务，由三部分组成：

| 部分 | 形态 | 源码 | 作用 |
| --- | --- | --- | --- |
| 后端服务 | `doodle_kitsu_supplement.exe` | [src/exe_gui](src/exe_gui/) | HTTP / WebSocket 服务端，提供制作数据（项目 / 剧集 / 镜头 / 任务）、资产与 AI 生成能力 |
| Maya 插件 | `doodle_maya_20xx.mll` | [src/maya_plug](src/maya_plug/) | Maya 内的导入导出、解算准备、绑定 / 模型检查、面部捕捉导入等命令 |
| UE 插件 | `Doodle.uplugin` | [script/uePlug/Doodle](script/uePlug/Doodle/) | 导入、灯光、集群渲染、AI 灯光、MetaHuman 面部捕捉等编辑器与运行时模块 |

后端与两个插件共用同一套业务代码（`doodle_core` + `doodle_lib`），API 契约见 [docs/api/openapi.yaml](docs/api/openapi.yaml)。
许可证为 AGPL-3.0，见 [LICENSE](LICENSE)。

## 快速开始

开发本仓库请先读 [AGENTS.md](AGENTS.md)：构建入口、测试约定、代码风格与提交规则都在那里，
本节只给最小上手路径。

### 环境要求

- Windows x64 + Visual Studio 2022（C++ 工作负载），CMake ≥ 4.2，Ninja
- [vcpkg](https://github.com/microsoft/vcpkg) 检出到 `<仓库上一级>/vcpkg`（preset 的 `toolchainFile` 指向那里）
- Maya 2024（仅构建 Maya 插件时）、UE 5.7（仅构建 UE 插件时）
- 可选：NVIDIA 驱动 / CUDA（ONNX Runtime 的 CUDA provider，用于 AI 相关功能）

第三方依赖**全部**经 [vcpkg.json](vcpkg.json) 的清单模式管理：自定义 port 在 [vcpkg_ports](vcpkg_ports/)，
triplet 在 [vcpkg_triplets](vcpkg_triplets/)，不要在 `CMakeLists.txt` 里写死外部依赖路径。

### 构建

preset 定义在 [CMakePresets.json](CMakePresets.json)，构建目录固定解析为
`<仓库上一级>/build/<git 分支>/<preset>`。

| 目的 | configure preset | build preset | 产物 |
| --- | --- | --- | --- |
| 后端服务（Debug） | `Ninja_debug` | `debug_doodle` | `doodle_kitsu_supplement.exe` + `doodle_kitsu_supplement_test.exe` |
| Maya 插件 | `Ninja_RelWithDebInfo` | `debug_maya` | `doodle_maya` |
| Visual Studio 工程 | `vs2022` | — | `Doodle.sln` |

在 DSH 环境中一律使用 `cmake_presets` / `cmake_configure` / `cmake_build` / `cmake_clean` 工具，
不要手工拼 `cmake` 命令行，也不要手工激活 VS 环境。非 DSH 环境（CI、编辑器任务）经
[build_script/build/set_env.ps1](build_script/build/set_env.ps1) 包装器调用 cmake——它导入 `vcvars64` 环境、
固定 vcpkg 看到的 PowerShell 版本，并按当前分支设置 `DOODLE_GIT_BRANCH`：

```powershell
./build_script/build/set_env.ps1 C:/PROGRA~1/CMake/bin/cmake.exe --build --preset debug_doodle
```

Release 打包走 `build_release` workflow（[build_script/build_all.ps1](build_script/build_all.ps1)），
耗时很长，日常开发不使用。

> 全量重编的常见诱因：MSVC 工具集版本变化、vcpkg 看到的 PowerShell 版本变化、二进制缓存丢失
> （`VCPKG_DEFAULT_BINARY_CACHE`）。修改工具链或升级 pwsh 前请先确认代价。

### 运行服务端

```powershell
<构建目录>/bin/doodle_kitsu_supplement.exe --config=<配置.json> --root=<数据根目录> --port=50025
```

- `--local`：本地模式。只注册本地路由（`create_kitsu_local_route`），不读注册表配置、不依赖 Kitsu，
  不传 `--dbPath` 时用内存库（进程退出即丢）。
- `--dbPath` / `--root` / `--port`：分别覆盖数据库路径、数据根与监听端口。
- 认证信息（`secret` / `domain_name` 等）与邮件配置在非 local 模式下从注册表
  `HKLM\SOFTWARE\Doodle\MainConfig`、`HKLM\SOFTWARE\Doodle\Email` 读取。

服务端自身不做版本迁移：只在空库时按当前结构建表，跨版本升级用
[script/sql_upgrade](script/sql_upgrade/) 下的 `.sql` + [build_script/upgrade_db.ps1](build_script/upgrade_db.ps1)。

### 构建插件

- Maya：`debug_maya`（`Maya_Version` 由 CMake 变量驱动，默认 2024；新版本优先改 [CMake/FindMaya.cmake](CMake/FindMaya.cmake)）。
  安装目录见 `src/maya_plug_mll/doodle.mod.in`，加载时需要 `MAYA_MODULE_PATH` 指向插件的 `plug` 目录。
- UE：`script/uePlug/build_ue_plug*.cmd` 或 [build_script/Build_UE.ps1](build_script/Build_UE.ps1)（RunUAT `BuildPlugin`）。
  在 DSH 环境中，UE 目标的编译与编辑器启动一律走 `dsh-ue` 插件工具。

## 目录结构

```
src/
  doodle_core/        底层核心：元数据模型、JSON / 异常 / 日志等基础设施（静态库）
  doodle_lib/         可复用库：HTTP 服务端、数据库、AI、外部进程调用（DLL）
  exe_gui/            后端服务可执行入口
  maya_plug/          Maya 插件（逻辑）
  maya_plug_mll/      Maya 插件（模块与 .mod 定义）
  test/               C++ 单元测试与测试用可执行程序
docs/                 设计文档；docs/api/ 为 OpenAPI 契约
script/               部署、调试、SQL 升级与 UE 插件源码
  uePlug/Doodle/      UE 插件（junction 自 UnrealEngine/Engine/Plugins/Doodle）
build_script/         PowerShell 构建 / 部署 / 升级脚本
test_js/              基于 Playwright 的 HTTP 契约测试
CMake/                Find 模块与打包辅助（Maya / FBX / XGen / Inno / WiX 等）
vcpkg*.{json,ports,triplets}  依赖清单、自定义 port 与 triplet
```

## 代码分层

`doodle_core` → `doodle_lib` → `exe_gui` / `maya_plug*`。新增公共 API 进 `doodle_lib`，
内部实现进 `doodle_core`。

`doodle_core` 里最值得先看的：

| 路径 | 内容 |
| --- | --- |
| [metadata/](src/doodle_core/metadata/) | 业务实体模型：项目 / 剧集 / 镜头 / 任务 / 人员 / 资产 / 评论 / 预览文件等 |
| [metadata/seedance2/](src/doodle_core/metadata/seedance2/) | AI 生成：子项目、剧集、生成实体与类别、无限画布、任务后端 |
| [metadata/ai_light/](src/doodle_core/metadata/ai_light/) | AI 灯光：会话、Spec、参考图、迭代、候选、预设 |
| [lib_warp/json_warp.h](src/doodle_core/lib_warp/json_warp.h) | 枚举 ↔ JSON 的严格映射宏 |
| [exception/exception.h](src/doodle_core/exception/exception.h) | `doodle_error` 与 `DOODLE_CHICK` / `DOODLE_CHICK_HTTP` |

`doodle_lib` 的主要分区：

| 路径 | 内容 |
| --- | --- |
| [core/http/](src/doodle_lib/core/http/) | HTTP 会话、路由、body、multipart、WebSocket |
| [http_method/](src/doodle_lib/http_method/) | 路由处理器：`kitsu/` 主业务、`seedance2/`、`model_library/`、`local/`（含面部捕捉）、`ai/` |
| [http_client/](src/doodle_lib/http_client/) | 出站客户端：Kitsu、钉钉与各家 AI 中转站 |
| [sqlite_orm/](src/doodle_lib/sqlite_orm/) | SQLite ORM、结构注册与检索（jieba 分词 + FTS5） |
| [ai/](src/doodle_lib/ai/) | 模型推理：Kimodo 运动生成、深度估计、diffusion、llm2vec、skeleton |
| [exe_warp/](src/doodle_lib/exe_warp/) | Maya / UE 外部进程调用与任务运行 |
| [long_task/](src/doodle_lib/long_task/) | 长任务：视频合成、图片转视频 |
| [launch/](src/doodle_lib/launch/) | 服务端启动与参数解析 |

## 测试

- **HTTP 契约测试**在 [test_js](test_js/)（Playwright）。它需要真实运行的服务端，
  目录约定与环境变量见 [test_js/README.md](test_js/README.md)。
- **C++ 单元测试**在 [src/test](src/test/)，仅 Debug 配置构建；对应的测试可执行程序
  同时在测试路由里提供 `POST /api/doodle/debug/sql`，用于直接对测试数据库执行 SQL。
- 默认**不跑测试**，改动以编译通过为验收标准；需要测试时按 [AGENTS.md](AGENTS.md) 的按需测试流程操作。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| [AGENTS.md](AGENTS.md) | 在本仓库工作的硬约束、构建与测试入口（agent 与新人共用） |
| [docs/cpp_guidelines.md](docs/cpp_guidelines.md) | C++ 编码规范完整版：硬规则、豁免项、正反例 |
| [docs/api/openapi.yaml](docs/api/openapi.yaml) | HTTP 接口契约 |
| [test_js/README.md](test_js/README.md) | 契约测试的运行方式与用例覆盖 |
| [script/sql_upgrade/README.md](script/sql_upgrade/README.md) | 数据库升级文件的契约与新增加一级迁移的步骤 |
| [docs/ue_ai_lighting_plan.md](docs/ue_ai_lighting_plan.md) | AI 灯光方案（前端 / C++ / 运行时拆分见同目录文档） |
| [docs/metahuman_face_capture_solution.md](docs/metahuman_face_capture_solution.md) | MetaHuman 面部捕捉方案 |
| [docs/face_capture_camera_stream_plan.md](docs/face_capture_camera_stream_plan.md) | 面部捕捉推流方案 |
| [docs/development_plan.md](docs/development_plan.md) | 开发计划 |

`external/`、`vcpkg/` 是第三方内容，各自带自己的说明，不要改动。
