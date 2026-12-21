---
name: doodle-add-image-backend-client
description: 在 Doodle 仓库新增或改造 AI 图片/视频后端与客户端：往 task_backend 枚举末尾追加后端值并补 JSON 名字映射、在 ai_studio 与 sqlite_database 加后端 Key（如 kling_key）并在 ai_client_factory.cpp 接工厂、新建或改造继承 ai_client_base 的异步客户端 .h/.cpp（请求体用类内 request_t 结构体承载、按模型名查 URL 表选创建接口、复用 video_request_t 派生三模式、multipart 用成员 to_multipart() 把参考图本地文件转码 PNG 上传、自有请求体自行遍历做 URL 公网化与签名、轮询非 200 保持中间状态不重提、按秒单价折算 token）、同步 docs/api 文档，最后用 cmake_configure Ninja_debug 与 cmake_build debug_doodle 编译验证；当用户要求“新增图片/视频中转站子类/后端分类”“接入 Kling/可灵 4.5 Preview”“参考 transfer_station_client / sand_client / kling_client 写异步 client”“把请求体改成类内结构体 / 不要临时拼 json”“参考图不用 URL 改用本地文件上传”“参考图 URL 要带公网 IP 和签名 / add_ip_to_req 没生效”时使用。
whenToUse: 用户要在 Doodle 的 src/doodle_lib/http_client 下新增中转站/官方视频客户端、在 src/doodle_core/metadata/seedance2/task_backend.h 里加 task_backend 枚举值、在 ai_studio.h + sqlite_database.cpp 加后端 Key、在 ai_client_factory.cpp 接新后端；或要把既有客户端（如 kmt_image_client / apipy_image_client / sand_client / kling_client）的请求体改成类内 request_t 结构体、把参考图从公网 URL 改成 multipart 内嵌文件、让媒体 URL 带公网 IP 与签名、或调整异步轮询/重试/计费口径时。
---

# 在 Doodle 新增/改造 AI 图片/视频中转站后端

一次完整新增的改动点：后端枚举（task_backend.h）→ ai_studio Key + sqlite_database 列 → 新客户端 .h/.cpp → CMakeLists 双列表 → ai_client_factory.cpp → docs/api 文档 → 编译验证；若只是改造既有客户端的请求体或参考图上传方式，只做第 4 步（请求体结构体化 / 本地文件转 PNG multipart / 媒体 URL 公网化与签名）+ 第 7 步编译验证。按顺序做完再编译，避免多轮返工。

关键锚点文件（改动前先读，现状可能已变）：

- `src/doodle_core/metadata/seedance2/task_backend.h` —— `task_backend` 枚举与其 JSON 名字映射（`task.h` 只 include 它，枚举已不在这里）
- `src/doodle_core/metadata/ai_studio.h` —— `ai_studio` 的 `*_key_` 字段、`put_property_list()`、`from_json`（新增 `kling_key_` 的地方；`to_json` 不输出 key）
- `src/doodle_lib/sqlite_orm/sqlite_database.cpp` —— `reg_table<ai_studio>` 的 `.add_column("<backend>_key", &ai_studio::<backend>_key_)`；`sync_schema()` 会自动 `ALTER TABLE ADD COLUMN`，旧库无需另写升级脚本
- `src/doodle_lib/http_client/ai_client_base.h` / `.cpp` —— 所有 client 的基类，含 `logger_`、`token_`、`url_sign_secret_`、`request_info_t`、纯虚 `submit_task` / `query_task` / `cancel_task` / `download_result` / `collect_request_info` / `default_consumed_tokens`、静态 `add_ip_to_req` / `to_public_url`、`get_ip_str` / `download_raw_file`、媒体 URL 遍历 `for_each_media_url`
- `src/doodle_lib/http_client/url_sign.h` / `url_sign.cpp` —— URL 签名实现与查询串键名常量（`g_sig_key` / `g_uid_key` / `g_exp_key`），签名入口 `url_sign_t::sign_path(path, uid, secret, ttl)`
- `src/doodle_lib/http_client/transfer_station_client.h` / `.cpp` —— **异步后端范本**（约 16–43 行）
- `src/doodle_lib/http_client/kmt_image_client.h` / `.cpp` —— 类内 `request_t` + `to_json` + 成员 `to_multipart()` + 本地文件转 PNG 的范本（`reference_image_t { filename_, bytes_, cols_, rows_ }`、`edits_form_t`）
- `src/doodle_lib/http_client/apipy_image_client.cpp` —— 同步单次调用 + 类内 `request_t::to_multipart()` 的旧范本
- `src/doodle_lib/http_client/sand_client.h` / `.cpp` —— 自有 `request_t { parts_ }` 结构体、在 `submit_task` 内自行做媒体 URL 公网化与签名、按输出秒数计费的视频异步后端范本
- `src/doodle_lib/http_client/kling_client.h` / `.cpp` —— **最新视频多模式异步范本**：按模型名查 URL 表（`g_model_infos`，每个模型三模式 path + 按秒单价）、从 `video_request_t` 构造三模式 `request_t`、`collect_request_info` 校验、提交/统一查询/下载、查询非 200 保持中间状态、人民币按秒单价折算 token
- `src/doodle_lib/http_method/seedance2/task.cpp` —— 后台任务轮询管理器 `run_once`（约 149–243 行：提交/查询/终态落库与退补 token 的语义来源，改客户端重试行为前必读）与 `make_inference_client`（仅推理用，视频后端一般不用改）
- `src/doodle_lib/logger/logger.h` —— `g_logger_ctrl().get_http()` 所在（`get_http()` 返回 `spdlog::get("http")`）
- `src/doodle_lib/http_client/CMakeLists.txt` —— 新源文件登记（`.h` 与 `.cpp` 两个列表各一处）
- `src/doodle_lib/http_client/ai_client_factory.cpp` —— `default_ai_client_factory::get_client` 的 `switch (in_task.backend_)`（当前工厂在这里；`task.cpp` 里已没有旧的 `client_factory`/缓存成员写法，改动前先 grep 实际落点）
- `docs/api/components/schemas/TaskBackend.yaml`、`AiStudio.yaml`、`AiStudioWrite.yaml`、`Seedance2TaskDataRequest.yaml`、`docs/api/paths/api_seedance2_subproject_{subproject_id}_entity_{entity_id}_task.yaml`、`docs/api/paths/api_seedance2_task.yaml` —— 新后端需同步的接口文档

## Steps

1. **确定异步形态。** 除非用户明确要同步单次调用（如 `apipy_image_client`），新中转站一律参考异步链路：提交任务拿 `task_id` → 轮询任务状态 → 下载结果。先读 `ai_client_base.h`、`transfer_station_client.h`、`sand_client.h` / `kling_client.h`（官方模型接口参考后者），照搬构造函数、`logger_`、`token_`、`sender_ = make_sender()`、结果结构体（`status_` / `need_retry_` / `data_response_` / `completion_tokens_`）等既有约定。
2. **查接口文档。** 用 `esearch`（必须带 `path`，例如 `docs\\api`）或 grep 找 `docs/api` 下对应中转站的 OpenAPI 分片（如 `docs/api/components/schemas/*.yaml`），确认提交/查询/下载的 URL、请求体字段与 `*_key` 凭据字段名。没有文档就按用户给的链接内容核对，不要臆造 URL。
3. **追加后端枚举。** 编辑 `src/doodle_core/metadata/seedance2/task_backend.h`：
   - 在 `enum class task_backend` **末尾逗号之后追加**新值（`kmt_image,` 这类），**不要插到中间或重排**——已有枚举的 magic_enum 名字串已落库，挪动位置会破坏存量任务兼容。
   - 同一次编辑/紧接着编辑里，在 `DOODLE_JSON_SERIALIZE_ENUM_STRICT` 列表中补一行 `{task_backend::<新值>, "<新值>"}`，放在最后一项之后。
   - 编辑 `src/doodle_core/metadata/ai_studio.h`：加 `<backend>_key_` 字段、`put_property_list()` 加 `std::pair{"<backend>_key", &ai_studio::<backend>_key_}`、`from_json` 加 `if (j.contains("<backend>_key")) ...`（`to_json` 不输出 key）。再在 `sqlite_database.cpp` 的 `reg_table<ai_studio>` 中 `.add_column("<backend>_key", &ai_studio::<backend>_key_)`。
4. **新建或改造客户端文件。** 在 `src/doodle_lib/http_client/` 下创建 `<backend>_client.h` 与 `<backend>_client.cpp`，类继承 `ai_client_base`，实现异步提交 + 轮询 + 下载；失败路径置 `status_ = doodle::seedance2::task_status::failed` 并在 `data_response_` 里写原始响应/错误 JSON（`need_retry_` 只用于提交阶段的可重试错误），日志用 `SPDLOG_LOGGER_ERROR(logger_, ...)`（仅限**非嵌套**的类成员函数）。include 顺序交给 `.clang-format` 的 Regroup 规则，不要手排。
   - **请求体结构体化（强制）。** 请求体**不得**用临时拼 `nlohmann::json` 的 helper（如 `to_kmt_body()`），在客户端类体内定义 `public struct request_t`：
     - 字段用中转站接口字段名 + 尾下划线（如 `model_` / `prompt_` / `size_` / `quality_` / `reference_images_`），容器字段需要时自己补 `<vector>` 等头。
     - 提供 `explicit request_t(const doodle::seedance2::transfer_station_request_t& in_req)` **构造函数做字段映射**（含默认值/回退，如 `size_` 优先 `image_size_`、否则 `aspect_ratio_`），映射逻辑只放构造里，不塞进序列化。
     - 在 `.h` 类体内只写 **friend 声明**：`friend void to_json(nlohmann::json& j, const request_t& in_req);`，**不要**在类体内写 inline 定义（否则与 `.cpp` 里的定义冲突，需回退改声明）。
     - 在 `.cpp` 里分两段实现：`<class>::request_t::request_t(...)` 字段映射 + `void to_json(nlohmann::json& j, const <class>::request_t& in_req)` **只做序列化**。该 `to_json` 如果在中转站命名空间内定义，需要能被 ADL 找到（放在与 `transfer_station_request_t` 同名的 `doodle::http::seedance2` 命名空间或相应命名空间内）。
     - 提交处先 `const <class>::request_t l_kmt_req{l_req_body};`（命名按实际类改，如 `l_apipy_req`）再据此选分支：参考图容器为空走纯 JSON 请求体，非空走 multipart，**两条分支都要保留**。
   - **参考图本地文件 → PNG 字节 → multipart 文件字段（强制，当用户要求“不用 URL / 用文件内容 / 内嵌文件”时）。** 做法照 `kmt_image_client.cpp:60-95` 那一带既有实现：
     - 在 `request_t` 内定义嵌套类型：`struct reference_image_t { std::string filename_; std::string bytes_; int cols_{}; int rows_{}; };` 与表单类型 `struct edits_form_t { ... body_, boundary_ ... };`（按既有 `edits_form_t` 字段照抄），并在 `request_t` 内声明成员 `[[nodiscard]] edits_form_t to_multipart() const;`，实现写进 `.cpp`（与 `apipy_image_client::request_t::to_multipart()` 同形）。
     - 字段由 `std::vector<std::string> image_urls_` 改为 `std::vector<reference_image_t> reference_images_`，`.h` 与 `.cpp` 两处同步改名与改类型。
     - 在 `.cpp` 写一个文件级 helper（如 `compress_reference_image(const FSys::path&)`）：`cv::imread(path.generic_string())` 读入 → 检查空 Mat → `cv::imencode(".png", mat, buffer)` 编码为 PNG 字节 → 返回 `reference_image_t{filename_, bytes_, cols_, rows_}`；编码失败/读入为空要能报错而不是塞空字节。
     - 构造函数里循环 `in_req.reference_images_`，把每个本地文件路径经该 helper 转成 `reference_image_t` 后 `push_back` 进 `reference_images_`。
     - `to_multipart()` 里每张参考图作为**文件字段**写入：`filename=` 用 `reference_image_t::filename_`、`Content-Type: image/png`、内容用 `bytes_`；**不再**写任何图片 URL 文本字段。
     - 若同时要求“URL 检查前置”，在 `collect_request_info` 里对每个参考图调用校验函数（如 `parse_site_image_id(l_url)`，内部 `DOODLE_CHICK` 断言前缀 `g_pictures_prefix`），`to_multipart()` 里就不再重复做“反解失败/文件不存在 → bad_request”的检查。
     - 日志写在 `to_multipart()`/helper 里：用 `SPDLOG_LOGGER_INFO(g_logger_ctrl().get_http(), ...)`，并补 `#include <doodle_lib/logger/logger.h>`（见 Pitfalls 第 1 条）。
   - **请求体内媒体 URL 的公网化与签名（强制，当后端要拿参考图/媒体 URL 出站时）。** 先判定结构，再决定用基类还是自己遍历：
     1. 用 `ops_grep` 读 `src/doodle_lib/http_client/ai_client_base.h` / `.cpp` 里的 `add_ip_to_req` 与 `for_each_media_url`（注意 `ops_grep` 的 `afterContext` 上限 32 行，超了报 `INVALID_ARGUMENT`；需要长上下文就缩短或换精确 pattern 多次查）。确认 `for_each_media_url` **只遍历 `content`(字符串) 与 `input[].content`**：
        - 请求体就是 `content` / `input[].content` 这种形状 → 直接 `co_await get_ip_str()` 后调 `add_ip_to_req(...)`，不要再写一套。
        - 请求体是自有结构（如 `parts[].image.url`、`source.images[]`）→ **不得**直接复用 `add_ip_to_req`，它对不认识的结构**静默不改**（不报错，URL 原样出站），改为在 `submit_task` 内自行处理（下一步）。
     2. 在 `submit_task` 里拿**可变副本**：`request_t l_sand_req{l_req_body};`（`explicit` 构造函数时用显式构造，不要 `= {l_req_body}`），必要时 `nlohmann::json l_body = l_sand_req;` 统一序列化后发送。
     3. **先判定有无媒体，再出网**：用结构体成员直接判定，例如 `const auto l_has_reference_image = std::ranges::any_of(l_sand_req.parts_, [](const part_t& in_part) { return in_part.type_ == part_t::part_type::image; });`（需 `#include <ranges>`）。用户的偏好是**迭代结构体而不是在 JSON 里按字符串键探测**——结构体是唯一数据源时才可行；请求体是用户原始 JSON 透传（如 seedance2 的部分路径）时不要这么做，会丢未建模字段（见 `doodle-production-db-request-shape-audit`）。
     4. 仅当 `l_has_reference_image` 为真时才 `const auto l_ip = co_await get_ip_str();`、取 `l_uid`（`in_task.user_id_.is_nil() ? std::string{} : boost::uuids::to_string(in_task.user_id_)`，需 `#include <boost/uuid/uuid_io.hpp>`），然后 `std::ranges::for_each(l_sand_req.parts_, [&](...) { ... })` 或普通循环把每个媒体 URL 换成 `ai_client_base::to_public_url(l_ip, l_url)` 再用 `url_sign_secret_` 调 `url_sign_t::sign_path(...)` 追加签名。
     5. **签名参数名以代码常量为准**：读 `src/doodle_lib/http_client/url_sign.h` 的 `g_sig_key` / `g_uid_key` / `g_exp_key`（grep 这三个名字），**不要**猜 `sign=`；本仓库实测是 `sig=`。写测试断言时也按常量/实测值。
     6. 先 `grep '#include <'` 确认现有 include，补齐 `<ranges>` / `boost/uuid/uuid_io.hpp` / `url_sign.h` 等，**补完立刻** `cmake_build`（`preset: "debug_doodle"`, `timeoutMs: 3600000`）验证编译，`part_t::part_type` 这类嵌套枚举在成员函数/同命名空间 lambda 内可用全限定或 `part_t::part_type::image`。
   - 保留既有约定：失败路径置 `status_ = doodle::seedance2::task_status::failed` 并写 `data_response_`；`need_retry_ = true` **只在提交阶段**按可重试状态码/业务码设置，查询阶段保持中间状态重查（见下面异步视频条目）。
   - **删除既有逻辑时先 grep 残留。** 用户让去掉某段实现（如 `add_ip_to_req` / IP 签名 URL / `get_ip_str()` / `to_public_url()` / `url_sign_secret_`）时，先 `grep` 这些符号与相关常量（`g_pictures_prefix`、`g_default_ext`、`g_edit_image_field` 等）在 `.h`/`.cpp` 里的全部引用，逐处改完再编译；编译过不代表语义收敛，残留的未用符号要一并清掉。
   - **异步视频/多模式后端（参考 `kling_client` / `sand_client`）。**
     - **模型 → URL 表**：上游每个模型创建接口不同（如 Kling 4.5 Preview 三模式是 `/text-to-video/kling-4.5-preview`、`/image-to-video/kling-4.5-preview`、`/draft-to-video/kling-4.5-preview`，查询却统一是 `GET /tasks?task_ids=`）。在 `.cpp` 匿名命名空间放 `constexpr` 表（模型名 → 各模式 path + 该模型按秒单价），`find_model_info(model)` 查表，未知模型直接 `http_request_error{bad_request, ...}` / `DOODLE_CHICK_HTTP` 400；只登记用户明确要求的模型，加模型只加表项不改分支。域名常量取官方当前域名（Kling 为 `https://api-beijing.klingai.com`，新接口用 API Key `Bearer`，不是 JWT）。
     - **入参复用 `video_request_t` 时按 `content` 推导模式**：只有 `type=text` → 文生视频（文本按顺序换行拼接成 `prompt`）；有 `type=image_url` 且 role 为 `first_frame`/`last_frame` → 图生视频（首帧恰好 1 张、尾帧最多 1 张，按首帧、尾帧顺序生成 `contents[]`，prompt 可为空且放最前；`id` 不填；其它角色/video/audio/reference 角色 400）；仅一个 `type=draft_task` 且 `draft_task.id/draft_task_id_` 非空 → 样片生正片（`draft_id` 即 480p 样片查询响应 `outputs[].id`；不接受 prompt/图片/ratio/duration，`resolution` 只能留空或 1080p）。可选字段 `resolution`/`aspect_ratio`/`duration`/`watermark` 未传就不发，不替上游补默认值；非法取值一律 400（Kling：resolution `480p`/`1080p`，ratio 只在文生视频支持 `21:9,16:9,4:3,1:1,3:4,9:16,adaptive`，duration 3–45 整数秒）。
     - **模式/字段校验放 `request_t` 构造函数**，`collect_request_info` 复用同一构造函数后取 `model_`、有效 `resolution_`（未传时按上游默认值返回给剧集授权校验）、`prompt_`；`submit_task` 里再构造一次拿模式并选 URL。
     - **创建响应与查询响应形状不同**：创建成功通常是 HTTP 200 + `code==0` + `data` 为**对象**含 `id` → `queued`、`task_id_=data.id`；查询 `data` 是**数组**，按 `id == in_task.task_id_` 找项；`succeeded` 时才取 `outputs[]` 中 `type=="video"` 且 `url` 非空的项填 `result_files_`，并保留完整原始响应到 `data_response_`（前端可能要从中取样片 `outputs[].id` / `expires_at`）。
     - **`need_retry_` 只能用于提交失败**：`run_once` 对终态且 `need_retry_=true` 会把任务退回 `preparing` 下一轮重新 `submit_task` 建新任务；查询阶段已有 `task_id_`，任何瞬时错误都绝不能置 `need_retry_`。查询遇到非 200 或 `code != 0` 时**不抛异常、不落终态**：保持原 `queued`/`running` 状态返回（`keep_status()`），原始错误写入 `data_response_` 并打 WARN，下轮继续查；只有 HTTP 200 + `code==0` + 任务项 `status=="failed"` 才落 `failed`（失败时 `completion_tokens_=0` 全额退）。查询 429/5xx 也不重提。
     - **计费按秒**：用户给官方按秒单价文档（如 Kling 视频价目页）时按当前刊例/限时价换算：`tokens = 单价(CNY/秒) × 秒数 ÷ g_cny_per_million_tokens × g_tokens_per_million`，常量在 `src/doodle_core/configure/static_value.h`（当前 ¥77/百万 token）。`default_consumed_tokens(task_type)` 拿不到请求上下文，按最贵分辨率 × 最大时长上限预扣（Kling 1080p × 45s）；`query_task` 里从 `in_task.data_request_` 重建 `request_t` 判分辨率（样片生正片用 1080p 档），从 `usage.output_duration`（字符串秒数，`strtod` 解析；可能为数字）算 `completion_tokens_`；缺失时长时按 `in_task.completion_tokens_`（预扣）结算并 warn；失败 0。单价常量集中写在模型表里，别散落。
     - **下载**：`download_result` 循环 `result_files_` 调基类 `download_raw_file(url)`，空路径不要 push 进 `result_file_paths_`（否则 `run_once` 拿空路径去取扩展名/生成缩略图）。若上游 URL 标注防盗链且实测必须带 `Authorization`，再在子类里自行构造带鉴权头的下载请求，不改基类。
     - **取消**：上游没有取消接口就 `throw_exception(doodle_error{"... not supported"})`（同 `sand`）；现有路由只对 `preparing`/`queued`（或 `seedance2` 的 `running`）本地取消，排队中取消不代表上游停止计费，别擅自扩展。
5. **登记 CMake 双列表。** 编辑 `src/doodle_lib/http_client/CMakeLists.txt`，**两次编辑**：一次把 `<backend>_client.h` 追加到头文件列表，一次把 `<backend>_client.cpp` 追加到源文件列表。只登记一处会导致链接期或编译期缺定义。
6. **接入工厂。** 当前工厂在 `src/doodle_lib/http_client/ai_client_factory.cpp`：
   - include：`#include <doodle_lib/http_client/<backend>_client.h>`；
   - `default_ai_client_factory::get_client` 的 `switch (in_task.backend_)` 加 `case sd2::task_backend::<新值>:` → `l_client = std::make_shared<<backend>_client>(); l_client->set_token(in_studio.<backend>_key_); break;`（有 URL 签名需求的照相邻分支补 `set_url_sign_secret`；日志由函数末尾统一 `set_logger`）。
   - 视频后端通常不需要改 `task.cpp` 的 `make_inference_client`（它只服务推理）；若仓库里仍有旧的 `task.cpp` `client_factory`/缓存成员写法，以 grep 到的实际版本为准。
7. **编译验证。** 编译通过即唯一验收，**不跑测试**：
   1. 若新增了源文件或改了 CMakeLists，先 `cmake_configure`，`preset: "Ninja_debug"`，必须 `exit 0`；
   2. `cmake_build`，`preset: "debug_doodle"`，`timeoutMs: 3600000`。
   若全量失败，先看返回的 `diagnostics`（文件+行号）修完再重编。当前 `cmake_build` 工具不接受 `extraArgs: ["--target", ...]`（会报 `extraArgs 含非法目标名`），直接跑 `preset: "debug_doodle"`；增量约 20–60 秒，改 `doodle_core` 头文件触发重编可能数分钟（实测约 212 秒）。`ok` / `exit 0` 且无 `diagnostics` 即为通过。**不要**为了绕过失败去调高 `parallel`，也不要跑 `Ninja_release` / `Release_*` / `package_release`。
8. **同步接口文档。** 新后端通常需要：`TaskBackend.yaml` 枚举 + 行为/模式/计费说明；`AiStudioWrite.yaml` 加 `<backend>_key`（只写不读、与其它主机凭据不能混用）、`AiStudio.yaml` 响应不含该 key；`api_seedance2_task.yaml` 的 `backend` 过滤说明；`api_seedance2_subproject_{subproject_id}_entity_{entity_id}_task.yaml` 创建说明表与模式说明；复用 `Seedance2TaskDataRequest.yaml` 时在 `content[].type` 枚举与 properties 里补新内容类型（如 `draft_task`）。代码行为改了（如查询非 200 处理）同步改文档描述。
9. **收尾报告。** 只报告：改了什么、编译是否 `exit 0` / `ok` 无诊断、当前处于未提交状态。若同时检查了用户的改动，把“跟随用户改动补的”与“用户已自己删/改的”分开写。**不要** `git commit` / `git push`，也不要提议代提交。

## Pitfalls

- **`add_ip_to_req` 对自有请求体静默无效。** `for_each_media_url` 只认 `content`（字符串）与 `input[].content`；`parts[].image.url` 这类自有结构调用后 URL 一字不改也不报错，“签名没生效”的根因常在这里。改造前先读基类的 `add_ip_to_req` / `for_each_media_url`，不覆盖就在 `submit_task` 内自行遍历并复用基类静态 `to_public_url`。
- **无媒体也调 `get_ip_str()` 会打挂既有用例。** 实测把取 IP 放在媒体循环之外，无参考图的请求也多一次出网，`submit_400_invalid_parameter` / `submit_429_retryable` 等既有用例直接报 `get_ip_str error Not Found`（17/24）；改为先 `any_of` 判定存在参考图再取 IP 后 24/24 通过。
- **签名键名别猜。** 签名参数是 `sig=`（见 `url_sign.h` 的 `g_sig_key`），写成 `sign=` 断言必然失败；同理 `g_uid_key` / `g_exp_key` 也是常量，不要在代码或断言里硬编码字符串。
- **改自测断言前先跑一次真实用例。** 用 `kitsu_server_start` 起本地服、`curl` 打 `/api/doodle/test/<route>` 汇总 `pass` 计数能立刻定位是哪条用例、哪个 detail 挂掉；完成后 `kitsu_server_stop`，别留实例。
- **`ops_grep` 上下文超 32 行报 `INVALID_ARGUMENT`。** `afterContext=40` 会被拒（`context is limited to 32 lines`），缩短上下文或换更精确的 pattern 重查即可。
- **嵌套 `request_t` 成员函数里用 `logger_` 编译不过（C2327）。** `logger_` 是 `ai_client_base` 的成员，`request_t` 这种嵌套结构体/其成员函数没有外围类实例，看不到它。`request_t::to_multipart()` 及文件级 helper 里的日志一律改用 `g_logger_ctrl().get_http()`（如 `SPDLOG_LOGGER_INFO(g_logger_ctrl().get_http(), ...)`），并在 `.cpp` 补 `#include <doodle_lib/logger/logger.h>`；只有客户端类自身的成员函数（提交/轮询）才用 `logger_`。
- **搜不到图像编解码函数就换 grep。** 想找“压缩转码图片”的既有实现时，`esearch` 用 `decode_from_path|encode_and_save|compress_image|convert_image` 一类猜测名可能 0 结果；直接 `grep` `cv::imencode|cv::imdecode|cv::imread`（`include: *.cpp`）能定位 `src/doodle_lib/long_task/image_to_move.cpp` 等既有用法，按它们确定 OpenCV 调用链，不要自己另造一套。
- **枚举插在中间**：`task_backend` 只能末尾追加；漏掉 `DOODLE_JSON_SERIALIZE_ENUM_STRICT` 映射会让持久化/接口层的后端名字串对不上。
- **CMakeLists 只登记一半**：`.h` 与 `.cpp` 是两个列表，必须各补一行。
- **工厂漏 include**：`task.cpp` 的 include 与成员、分支三处要同时到位，否则 `std::shared_ptr` 不完整类型报错。
- **写成同步单次调用**：用户在返工里明确纠正过“这个有异步，参考 `transfer_station_client`”。先确认形态再动手，别照 `apipy_image_client` 抄。
- **请求体还是临时拼 json**：用户明确要求“把这个请求转换为结构体，而不是新的 json”，结构体放在客户端类内部即可；映射写在构造函数里，`to_json` 只做序列化，multipart 也从该结构体生成。
- **类体内写 inline `to_json` 定义**：先写成定义再改成 friend 声明会多一轮返工；`.h` 里只写 `friend void to_json(nlohmann::json& j, const request_t& in_req);`，实现在 `.cpp`。
- **`to_json` 找不到**：nlohmann 靠 ADL 找 `to_json`，`request_t` 是嵌套类时其关联命名空间是外围类所在的命名空间；把实现放进对应命名空间，或用 `j = <helper>(in_req)` 显式调用。
- **参考图仍以 URL 文本进 multipart**：用户要求“不用 image URL，用文件内容并直接压缩转码为 PNG”时，multipart 只放文件字段（`filename` + `image/png` + `bytes_`），URL 只用于构造阶段定位本地文件；`image_urls_` 字段必须整体换成 `std::vector<reference_image_t> reference_images_`。
- **只改 `.h` 不改 `.cpp`（或反之）**：`image_urls_` → `reference_images_` 这类字段改名要成对改；改完用 grep 确认旧名（`image_urls_`、`add_ip_to_req`、`to_public_url`）零命中。
- **`edit` 报 old_string 匹配多处**：`.cpp` 里 `}  // namespace`、函数尾部等片段重复出现时，把 old_string 连同上一行/下一个函数首行一起带上以扩大上下文；只有确实要替换全部时才用 `replace_all: true`。
- **`need_retry_` 乱用在查询阶段会重复建任务扣费。** `run_once` 把 `need_retry_` 理解为“退回 preparing 重新提交”；查询已有 `task_id_`，非 200 / `code != 0` 一律保持原中间状态下轮重查（不抛异常、不落终态、不置 `need_retry_`），只有明确 `status=failed` 才是终态。这是用户在 Kling 接入后专门确认的口径，改其他异步客户端时也按此。
- **嵌套 `request_t` 的 `to_json` 定义别放进匿名命名空间。** `request_t` / `settings_t` / `content_t` 的 `to_json` 要定义在 `doodle::http` 命名空间（与 `friend` 声明对应）才能被 ADL 找到；匿名命名空间里的 helper（`find_model_info`、`tokens_of_cny`、校验函数）才放匿名命名空间。嵌套结构体在类外定义成员函数要写全限定名 `<client>::request_t::request_t`、`<client>::settings_t`。
- **`default_consumed_tokens` / `collect_request_info` 的语义别混。** `collect_request_info` 必须返回非空 `model_` 与 `resolution_`（路由据此做剧集授权校验，缺一返回 400）；`default_consumed_tokens` 只收 `task_type`，预扣用最坏情况上限，真正按秒计费要在 `query_task` 里结合 `in_task.data_request_` 与 `usage.output_duration` 算；失败 `completion_tokens_=0`，成功但缺时长返回 0 会让 `run_once` 按 `in_task.completion_tokens_` 扣（预扣额），想显式兜底可直接赋 `in_task.completion_tokens_`。
- **创建与查询的响应结构不同**：创建响应 `data` 是对象（取 `data.id`），查询响应 `data` 是数组（按 id 匹配），别用同一套 `data.at("id")`。
- **模型名/枚举/Key 命名**：`task_backend` 末尾追加（如 `kling`），模型名用带版本点的连字符名（如 `kling-4.5-preview`），Key 字段 `<backend>_key`（`kling_key`）；只实现用户点名的模型，其它模型返回 400，不做静默回退。
- **别调用不存在的工具**：例如 `reject` 工具在本仓库不存在，调了只会得到 `unknown tool`；需要复核改动就直接读文件 + grep。
- **`debug_doodle` 首轮失败不是方案错**：全量编译失败（exit 2 + 若干诊断）很常见，按诊断修即可；当前 `cmake_build` 只接受 build preset，不支持 `--target` / `targets`，不要尝试绕。
- **搜索别用 shell 递归**：文件名/内容搜索走 `esearch` 并限定 `path`；`Get-ChildItem -Recurse` / `Select-String` 会让 shell 卡死。
- **别加注释**：任务没要求就默认不写任何注释。
- **别写测试**：`src/doodle_lib/http_client/**` 本来就没有单元测试，改动也不要去 `src/test/**` 里补测试。

## Verification

- `src/doodle_core/metadata/seedance2/task_backend.h`：新值在枚举最后，且 JSON 映射表里有同名条目；`ai_studio.h` 的 `*_key_` 字段/`put_property_list`/`from_json` 与 `sqlite_database.cpp` 的 `add_column` 齐全。
- 客户端 `.h`：类体内有 `public struct request_t` 与 `friend void to_json(...)` **声明**（无 inline 定义），并包含所需容器头；需要内嵌文件时有嵌套 `reference_image_t` / `edits_form_t` 与 `[[nodiscard]] edits_form_t to_multipart() const;` 声明，字段是 `std::vector<reference_image_t> reference_images_`。
- 客户端 `.cpp`：无临时拼 json 的 helper；有 `request_t::request_t(...)` 字段映射与只做序列化的 `to_json`；`to_multipart()` 用 `cv::imread` + `cv::imencode(".png", ...)` 产生 PNG 字节并写入 multipart 文件字段，无图片 URL 文本字段；空/非空参考图两分支都在。
- 媒体 URL 公网化与签名：`grep` 基类 `for_each_media_url` 确认本后端请求体是否被覆盖；未覆盖时在 `submit_task` 内有“先判定存在参考图/媒体 → 再 `get_ip_str()` → 遍历对应路径调 `to_public_url` + `url_sign_secret_` 签名”的顺序，无媒体路径不出现 `get_ip_str()` 调用；签名键名取自 `url_sign.h` 常量（`sig=` 而非 `sign=`）。
- 内嵌文件/删除逻辑类改动：`grep` `add_ip_to_req`、`to_public_url`、`url_sign_secret_`、`image_urls_` 零命中；如要求 URL 检查前置，`collect_request_info` 里对每个参考图调用了校验函数（如 `parse_site_image_id`）。
- 嵌套成员函数内无 `logger_` 直用：`grep` `request_t::to_multipart` 到函数结束范围内不应出现裸 `logger_`，日志来自 `g_logger_ctrl().get_http()` 且 `.cpp` 已 include `doodle_lib/logger/logger.h`。
- `src/doodle_lib/http_client/CMakeLists.txt`：`.h` 与 `.cpp` 两个列表都含新文件名。
- `src/doodle_lib/http_client/ai_client_factory.cpp`：include、`switch` 分支、`set_token(in_studio.<backend>_key_)` 齐全。
- 异步视频后端额外检查：模型 URL/单价的 `constexpr` 表存在且只登记约定模型；`request_t` 构造函数覆盖文生/图生/样片生正片三模式与全部 400 校验；`submit_task` 只在图生视频有媒体时调 `get_ip_str()` 并签名；`query_task` 非 200/`code!=0` 保持中间状态返回、无 `need_retry_`、无 `DOODLE_CHICK` 抛错（除非有意）；`data_response_` 保留完整原始响应；`download_result` 跳过空路径；`collect_request_info` 返回非空 model/resolution。
- `docs/api` 相关 schema/path 已同步新后端枚举、`*_key`、请求模式与计费/轮询行为。
- `cmake_configure`（`Ninja_debug`）与 `cmake_build`（`debug_doodle`）返回 `exit 0` / `ok` 且无 `diagnostics`，期间未运行任何测试、未执行 `git commit` / `git push`。
