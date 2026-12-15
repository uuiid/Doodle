---
name: doodle-http-route-add
description: Adds or completes one Doodle HTTP route handler under src/doodle_lib/http_method (kitsu / local / login / model_library / seedance2 的 reg.h + 同域 .cpp) with the DOODLE_HTTP_FUN_C / DOODLE_HTTP_JWT_FUN / DOODLE_HTTP_SIGNED_FUN + DOODLE_HTTP_FUN_OVERRIDE macros, binds every {placeholder_} in DOODLE_HTTP_ROUTE to its member pointer, turns a commented-out placeholder URL into a real route, writes the handler body and its SQL, then registers it in kitsu.cpp — declaration + implementation + reg_c must all three appear or the route is unreachable at runtime. Use when asked to 添加/补一个路由, 补实现, 把 reg.h 里的注释占位补成真实路由, 参数补上 / session_id_ 一直是空的 / 这个 URL 注册缺失属性, 或新增 GET/POST 接口.
whenToUse: 用户指向 kitsu_reg_url.h / local.h / face_capture*.h / login.cpp / model_library.h / seedance2/reg.h 的某行，要求新增或补全一条路由处理器；也包括给已有类补缺的 DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT、补 kitsu.cpp 的 reg_c、给含 {占位符} 的 URL 补成员指针参数。不适用于路由结构重构（拆子类 / 合并头文件 / 去单例 / 去 thread_pool，见 doodle-http-route-refactor）、实体加字段（doodle-add-entity-field-no-migration）、docs/api 文档同步（doodle-openapi-doc-sync）或 test_js 用例（doodle-test-js-contract-tests）。
version: 1
---

# 新增 / 补全一条 Doodle HTTP 路由（声明 + 实现 + 注册）

仓库通用纪律（不写注释 / 不 commit / 默认不测试 / esearch 用法 / edit 前必读 / 收尾报告）见 [doodle-repo-conventions](../doodle-repo-conventions/SKILL.md)，本技能只写路由特有的部分。

Doodle 用宏把**一个类**绑到**一个 URL**：类体内 `DOODLE_HTTP_ROUTE`，声明用 `DOODLE_HTTP_FUN_C` / `DOODLE_HTTP_JWT_FUN` / `DOODLE_HTTP_SIGNED_FUN` + `DOODLE_HTTP_FUN_OVERRIDE`，实现一律 `DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(类名, 方法名)`。`src/doodle_lib/http_method/` 下各子目录模式一致，只是声明头、实现 `.cpp`、`local/CMakeLists.txt` 与 kitsu.cpp 的注册链不同。

**三处必须同时到位**：声明（`FUN_C`/`ROUTE`）+ 实现（`IMPLEMENT`）+ 注册（`kitsu.cpp` 的 `.reg_c<>`）。缺注册时编译零诊断、运行期不可达——这是本仓库最常见的事故。

## Steps

1. **先定编辑落点。** 用户点了文件/行（如 `kitsu_reg_url.h:957`、`local.h:170`、`login.cpp:142-180`、`face_capture.h:101-142`、`kitsu.cpp:336-342`、`seedance2/reg.h:51` 的占位注释）就以那里为准，声明必须写在该位置。只改请求范围内的东西，不要顺手重排相邻 handler、不要把无关块的 get/post 互换。目标文件放不下（实现本就在别处）就说清楚，不要默默改另一个文件。

2. **用户的禁止是绝对的。** 一旦说「不要改动 X」/「回滚」，立刻停止编辑 X 并把 X 恢复到本轮改动前的状态，把剩余工作放到允许的文件里。即使"再补一处就能编过"也不许碰。

3. **定位全部落点**（本步不改文件）：

   - 声明头：kitsu → `kitsu_reg_url.h` / `local.h` / `login.cpp` / `model_library.h`；local 的 face_capture → `face_capture.h`；seedance2 → `seedance2/reg.h`
   - 实现 `.cpp`：`computers.cpp`、`jobs.cpp`、`task_info.cpp`、`thumbnail.cpp`、`local/face_capture_record.cpp`、`local/face_capture_stream.cpp`；seedance2 → `ai_entity.cpp`（实体相关路由及其返回结构体）、`task.cpp`（`seedance2_pictures` 一类的任务/图片路由）、`ai_episode.cpp`、`canvas.cpp`
   - 源文件清单：`src/doodle_lib/http_method/local/CMakeLists.txt`
   - 注册：`src/doodle_lib/http_method/kitsu.cpp` 里的 `create_kitsu_route` / `create_kitsu_local_route`

   可用的 esearch 形态（本仓库实测）：
   - 符号/注册查找：`pattern=reg_c`、`path=E:\Doodle\src\doodle_lib`、`content=true` → `kitsu.cpp`、`core/http/http_route.h`；再收窄成 `pattern=reg_c<local::face_capture_devices>`
   - 新路由的参照模板：`pattern=seedance2_pictures`、`path=E:\Doodle\src\doodle_lib`、`content=true` → `reg.h`（声明）、`kitsu.cpp`（注册）、`task.cpp`（实现）
   - 宏族名 `DOODLE_HTTP_SIGNED_FUN` 在 `path=E:\Doodle\src` 下返回 2 个文件（`seedance2/reg.h`、`http_jwt_fun.h`）

   **先确认声明是否已存在**：已经有 `DOODLE_HTTP_FUN_OVERRIDE(post)` 时就只缺 `IMPLEMENT`，不要再加一条声明或第二个 `reg_c`。

4. **写声明**，照抄同族最近的兄弟路由：

   ```cpp
   DOODLE_HTTP_FUN_C(actions_local_test_ue_plugin, local_http_fun)
   DOODLE_HTTP_FUN_OVERRIDE(post)
   DOODLE_HTTP_ROUTE("/api/actions/local/test/ue_plugin")
   DOODLE_HTTP_FUN_END()
   ```

   - JWT 路由用 `DOODLE_HTTP_JWT_FUN(...)`；只校验签名不做 JWT 的用 `DOODLE_HTTP_SIGNED_FUN(...)`。两者都是 `DOODLE_HTTP_FUN_C(name, base)` 的薄别名，**按同族兄弟路由用哪个就跟着用**，读 [http_jwt_fun.h](../src/doodle_lib/http_method/http_jwt_fun.h) 确认，不要猜。
   - 仅调试用的路由：把整段声明**和** `reg_c` 行都包进 `#ifndef NDEBUG ... #endif`。
   - 绝不手写完整函数签名。

   带路径参数时：

   ```cpp
   DOODLE_HTTP_JWT_FUN(seedance2_subproject_entity_sub_task)
   DOODLE_HTTP_FUN_OVERRIDE(put)
   DOODLE_HTTP_FUN_OVERRIDE(delete_)
   DOODLE_HTTP_ROUTE(
       "/api/seedance2/subproject/{subproject_id_}/entity/{entity_id_}/task/{task_id_}", subproject_id_, entity_id_,
       task_id_
   )
   uuid subproject_id_{}; uuid entity_id_{}; uuid task_id_{};
   DOODLE_HTTP_FUN_END()
   ```

5. **URL 占位符必须用成员指针绑定**（本仓库最高频的"路由注册缺失属性"问题）。`DOODLE_HTTP_ROUTE(url, ...)` 的可变参数被展开成 `std::pair{名字字符串, &类::成员}`（[http_function.h:312-319](../src/doodle_lib/core/http/http_function.h#L312-L319)），交给 `url_route_component_ptr::create_ptr(...)`（[http_function.h:239](../src/doodle_lib/core/http/http_function.h#L239)）：

   - 用 `BOOST_PP_STRINGIZE(elem)` 取名字（带尾随下划线），拼成 `'{' + name + '}'`，在 URL 字面量里替换成 `{}`；
   - 按成员类型生成捕获组（`uuid` 走 `g_uuid_regex`，[http_function.h:176-177](../src/doodle_lib/core/http/http_function.h#L176-L177)）；
   - 匹配成功后 `set_match_url` 按捕获组下标写回 `clone()` 出的实例（[http_function.cpp:74-78](../src/doodle_lib/core/http/http_function.cpp#L74-L78)）。

   **所以 `URL 里有 {session_id_} 但 handler 永远拿到空值，根因通常是只写了占位符、没传第二个参数**，不是"URL 少写了属性"。正确写法（占位符名与成员名逐字一致，含尾随下划线）：

   ```cpp
   DOODLE_HTTP_ROUTE("/api/doodle/local/face_capture/stream/{session_id_}", session_id_)
   DOODLE_HTTP_ROUTE("/api/doodle/local/face_capture/recordings/{session_id_}/stop", session_id_)
   ```

   流程：先读用户点的那段确认成员名（`uuid session_id_{};`），`esearch`/`grep` 同文件里已写对的同类 handler 作对照，补一条后**先编译一次**再批量处理其余。**无占位符的路由（如 `/api/doodle/local/face_capture/devices`）不传参数，不要顺手加。**

6. **把 reg.h 里的注释占位补成真实路由。** 用户指着 `// /api/seedance2/pictures_8n_1/{id}{file_extension}` 这种行说"这里添加新的 URL"时，按顺序做三处：

   1. **声明** —— 就在占位注释下面，照抄同族最近兄弟（`seedance2_pictures`）：

      ```cpp
      DOODLE_HTTP_SIGNED_FUN(seedance2_pictures_8n_1)
      DOODLE_HTTP_FUN_OVERRIDE(get)
      DOODLE_HTTP_ROUTE("/api/seedance2/pictures_8n_1/{id_}{file_extension_}", id_, file_extension_)
      uuid id_{};
      file_extension_t file_extension_{};
      DOODLE_HTTP_FUN_END()
      ```

      `SIGNED_FUN` 还是 `JWT_FUN` **看同族兄弟**（这里是 `SIGNED_FUN`）；每个 `{占位符_}` 都要有对应的成员指针参数和成员声明（见第 5 步）。
   2. **实现** —— 写进兄弟 `.cpp`（seedance2：`seedance2_pictures` 族在 `task.cpp`，实体路由在 `ai_entity.cpp`），放在被抄那条实现旁边，函数体复用同样的 helper（`get_sd2_pictures_file(...)`、`http_body_file_t`、`mime_type(...)`），只改不同之处。
   3. **注册** —— 在 `kitsu.cpp` 的 `create_kitsu_route` 里对应链追加 `.reg_c<新名字>()`，紧跟兄弟的 `.reg_c<>` 行。

7. **写实现**，方法名与类名必须与声明、`reg_c` 三处一致（差一处就是链接错误）：

   ```cpp
   DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(data_computers, post)
   DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_pictures, get)
   ```

   优先复用同文件既有 helper（`login.cpp` 的刷新 token 构造、`task.cpp` 的 `get_sd2_pictures_file`），不要重造 JSON。`post` 到子记录路由不做存在性查询：直接 insert，让唯一约束把重复拒绝成 4xx，而不是先 select 再判断。

   新源文件要登记进 `src/doodle_lib/http_method/local/CMakeLists.txt`（`.h` 进 `PUBLIC`、`.cpp` 进 `PRIVATE`），漏登记会靠别的 target 偶然编过、之后断掉。

8. **关联记录路由**（set / 替换一整个列表，如 entity ↔ 次要任务）在 handler 内固定一种形状：

   - `select` 出父行与新子 id，显式校验归属：
     `DOODLE_CHICK_HTTP(l_task.ai_generate_entity_id_ == l_entity.uuid_id_, bad_request, "任务不属于该实体");`
   - 整个变更拼成一个 `orm::sql_modify_statement_vector_t`（push `delete_from(...)` 及 `insert(...)`/`update(...)`），再一次 `co_await l_sql.run_sql(std::move(l_sqls));`
   - 再 `select` 回结果行作为响应体（`std::make_unique<http_body_json_t>(...)`）
   - 行级 `put`（如 `/entity/{entity_id}/task/{task_id}`）用 `orm::update` 链式 + `run_sql`，只更新目标列；行不存在或 body 带了别的列就 `DOODLE_CHICK_HTTP` 报 400。**绝不"读实体→改写→整体写回"**。同一 URL 的 `post` 是创建路径，不能顶替 `put`——补 put，别替换。

9. **列表响应里带子表（一次查询，杜绝 N+1）：**

   1. 响应结构体加字段与 JSON 输出：`std::vector<sd2::ai_generate_entity_sub_task> sub_task_list_;`，`to_json` 里 `j["sub_task_list"] = p.sub_task_list_;`
   2. 收集父 id：`for (const auto& l_entity : l_result) l_entity_ids.emplace_back(l_entity.uuid_id_);`
   3. 子表只查一次：`.where(c(&sd2::ai_generate_entity_sub_task::ai_generate_entity_id_).in(l_entity_ids))`。`in(container)` 对空容器退化成 `IN (NULL)`，父列表为空时无需特判。
   4. 内存里用 `std::map<uuid, std::vector<...>>` 按外键分组，组内排序（如按 `importance_` 升序），再循环赋给每个父行。没有子行的父保持空 vector——字段永远存在，不会消失。
   5. 这把循环里的逐父查询（1 + N 次）降成 2 次。

   **不要用 `std::ranges` 投影 + `equal_range` 做分组**：本仓库实测编译失败两次（4 个错误、再 3 个，exit 2），加 `<algorithm>` 也救不回来。用 `std::map`（+ 可选 `std::sort`），并 include `<map>`。

10. **补 include**（如 `kitsu_client.h` 的 `<doodle_core/metadata/computer.h>`、`seedance2/ai_entity.cpp` 的 `<doodle_core/metadata/seedance2/task.h>`、分组用的 `<map>`/`<algorithm>`），顺序交给 [.clang-format](../.clang-format) 的 include 块。

11. **注册**进 `src/doodle_lib/http_method/kitsu.cpp`（`create_kitsu_route` / `create_kitsu_local_route`）：`.reg_c<Class>(...)` 一行一个类、不重复、与声明同样的 `NDEBUG` 守卫。子命名空间同理——`seedance2/reg.h` 里声明的类写成 `.reg_c<seedance2_subproject_entity_sub_task>()`，放在 `create_kitsu_route` 里其它 `seedance2_*` 旁边。

12. **构建**：`cmake_build{preset: "debug_doodle", timeoutMs: 3600000}`，以返回的 `ok` 为准，失败读 `diagnostics` 的文件与行号。构建入口与"停服再编"的规矩见基座技能 §3/§4。

13. **注册后自检**：重读改过的头文件区段，并对整个文件 `grep DOODLE_HTTP_ROUTE` 逐行核对：

    - 宏配对 `FUN_C`/`JWT_FUN`/`SIGNED_FUN` → `ROUTE` → `OVERRIDE`* → `FUN_END()`，一个类只有一条 `ROUTE`；
    - 每个含 `{xxx_}` 的 URL 有且仅有一个同名成员指针参数（含尾随下划线），无 `{}` 的 URL 没有参数；
    - 该成员确实存在于这个类；
    - 每个 handler 的构造参数与它的 `reg_c` 一致；
    - **新名字三处齐全**：`esearch content=true pattern=<新名字> path=E:\Doodle\src\doodle_lib` 返回 3 个文件是快证；少于 3 个就说明链上缺一环。

## Pitfalls

- **补了声明却忘了注册**：编译零诊断，运行期完全不可达。宣布完成前一定 grep `kitsu.cpp`。
- **占位符写了但没传成员指针**：第一反应不要改 URL 文本——`{session_id_}` 本身是对的，缺的是 `DOODLE_HTTP_ROUTE(url, session_id_)` 的第二个参数。
- **占位符名与成员名不一致**：`{sessionId_}` / `{session_id}` / 传 `uuid_id_` 都会让替换或绑定错位，编译器通常不报错。
- **把参数加到无占位符路由上**：`/api/doodle/local/face_capture/devices` 这类 URL 没有 `{}`，传任何指针都不起作用。
- **批量改前没读行号范围**：用户给 `face_capture.h:101-142` 时先整段读、确认每条路由属于哪个类（`FUN_C(...)` 行决定类名），再逐条 edit。
- **猜 SIGNED 还是 JWT**：`seedance2/reg.h` 的占位路由该用 `SIGNED_FUN`，因为兄弟 `seedance2_pictures` 用的是它，不是 `JWT_FUN`（两者都是 `DOODLE_HTTP_FUN_C` 的别名，见 [http_jwt_fun.h:85/120](../src/doodle_lib/http_method/http_jwt_fun.h#L85-L120)）。
- **以为 URL 在注册表里**：`reg_t`/`reg_c` 只说"用哪个类"，路径在类体的 `DOODLE_HTTP_ROUTE` 里。
- **加了重复声明/路由**：已有 `FUN_OVERRIDE(post)` 时只缺实现，不要再声明一遍或加第二个 `reg_c`。
- **源文件没进 CMakeLists**：新 `.cpp` 不在 `local/CMakeLists.txt` 里就根本没被编译；仅调试的 `NDEBUG` 块要在同一守卫下注册。
- **实现文件名对不上**：头文件里改了名或父类，`.cpp` 里还留着 `IMPLEMENT(旧类名, ...)` → 链接期才炸。
- **关联记录不校验归属**：不写 `DOODLE_CHICK_HTTP(... == ...)` 就能把别的实体的 task id 挂进来。
- **多语句写拆成多次往返**：delete 与 insert 分两次 `run_sql` 会留下半完成的中间态，必须一个 `sql_modify_statement_vector_t` 一次跑。
- **用 `std::ranges` 投影分组**：本仓库编不过，用 `std::map`。
- **凭空发明构造参数或基类**：子类必须复用父类构造参数并 `base_type(...)` 转发，签名对不上 `reg_c` 就编不过。
- **用 pwsh 里的 cmake 构建**：被沙箱拒绝（`WriteFile(.ninja_lock): Permission denied`），只用 `cmake_build`。

## Verification

- 头文件：新类在用户指定的位置，`FUN_C`/`JWT_FUN`/`SIGNED_FUN` + `OVERRIDE` + 恰好一条 `DOODLE_HTTP_ROUTE` + `FUN_END()`；仅调试块在 `#ifndef NDEBUG` 里；没有手写签名；没有重复声明。
- 占位符：编辑过的文件里每条含 `{xxx_}` 的 `DOODLE_HTTP_ROUTE` 都带同名成员指针参数；无 `{}` 的都不带；整文件 `grep DOODLE_HTTP_ROUTE` 结果一致。
- 占位路由补全：`reg.h` 里原本只是注释的 URL 现在有 `SIGNED_FUN`/`JWT_FUN` + `FUN_OVERRIDE(get)` + 全参数绑定的 `DOODLE_HTTP_ROUTE`；兄弟 `.cpp` 里有 `IMPLEMENT(<新名字>, get)`；`esearch pattern=<新名字>` 返回声明 + 实现 + `kitsu.cpp`，且 `kitsu.cpp` 里有 `.reg_c<>` 行。
- 实现：每个方法一条 `IMPLEMENT`（get/post 都要时两条），body 用 `get<T>()` 解析并复用既有 helper；关联记录写走单个 `sql_modify_statement_vector_t` + 归属校验后回查返回；行级 `put` 只更目标列；`post` 不做存在性 select。
- 子表嵌入：响应结构体有 `sub_task_list_` 且 `to_json` 输出它；子表只查一次（`.in(l_entity_ids)`，空容器不特判）；用 `std::map` 分组后赋给每个父行，无子行返回 `[]` 而不是缺字段。
- 注册：`kitsu.cpp` 每个类恰好一条 `reg_c`（含子命名空间类），无重复，调试路由同一 `NDEBUG` 守卫；`local/CMakeLists.txt` 列出了所有新 `.h`/`.cpp`。
- `cmake_build{preset: "debug_doodle"}` 返回 `ok` / exit 0 且无 diagnostics；没跑测试、没 commit。
