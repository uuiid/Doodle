---
name: doodle-add-entity-field-no-migration
description: Changes a Doodle data structure or interface shape without adding a database migration — adds a new field to a Doodle SQLite entity (e.g. kmt_key in src/doodle_core/metadata/ai_studio.h, backend_ in src/doodle_core/metadata/seedance2/ai_episode.h, model_name_ in src/doodle_core/metadata/seedance2/task.h) by syncing the class member, put_property_list(), to_json/from_json and the sqlite_orm reg_table add_column chain in src/doodle_lib/sqlite_orm/sqlite_database.cpp, or adds a parameter to a function signature (e.g. run_next_task(std::string in_cookie) in src/doodle_lib/http_method/kitsu/computers.h) and propagates it to every call site, while leaving sqlite_upgrade.cpp / sqlite_upgrade.h untouched, then verifying with git diff and a debug_doodle cmake_build; use when the user says "给某个实体新增字段" "加属性对应的表注册和序列化" "这个字段在反序列化 json 时是可选的" "在提交时保存" "不进行数据库升级" "升级部分不动" "不写升级脚本" "给函数加参数" "改成必须传入 cookie" "把调用点都适配好".
---

# Doodle 改数据结构 / 接口形状（不动升级脚本，编译通过即完成）

Doodle 里有两类同形任务，处理顺序一致：**先改形状，再找全部落点，最后只以编译通过验收**。

- **A. 实体新增字段**：SQLite 实体分布在 `src/doodle_core/metadata/` 下的头文件（含 `metadata/seedance2/*.h`），表注册统一在
  `src/doodle_lib/sqlite_orm/sqlite_database.cpp`。新增一个字段要改**四处**，漏一处就会「编译通过但字段不落库」或
  「JSON 往返丢值」；若用户要求在 HTTP 提交时保存，再加第五处（处理器里的赋值）。
- **B. 函数签名 / 参数变更**：先改声明（`.h`）与实现（`.cpp`），再 grep 出**全部**调用点逐一适配；新参数需要的数据
  若非调用点天然持有，就在源头生成并随数据行持久化。

**升级脚本是禁区**：`src/doodle_lib/sqlite_orm/sqlite_upgrade.cpp` 与 `sqlite_upgrade.h` 属于「升级部分」。
用户没有明确要求写迁移时，**一行都不改**——不动 `g_old_version`、不新建 `upgrade_N_t` 结构体及其工厂函数、
不在 `sqlite_database.cpp` 的 `upgrade_init()` 清单里挂新升级。已有库缺列属于预期，由 `sync_schema` 承担。

## Steps

### A. 实体新增字段

1. 先用 `esearch`（必须限定 `path`）定位实体与注册点，不要凭文件名猜：
   ```
   esearch(pattern=<字段或类名>, path=E:\Doodle\src, content=true, maxResults=200)
   grep(pattern=<实体>::<成员>, path=E:\Doodle\src)
   ```
   `grep` 命中 `sqlite_database.cpp` 的 `reg_table<实体>(` 即注册落点；同时确认用户说的是**哪一个类**
   （同一头文件里常有两三个实体，例如 `ai_episode` 与 `ai_episode_model_resolution_limit`）。
   若 `esearch` 的正则（如 `std::optional<...>.*_;`）在 `src` 下 0 命中，不要换着写法再试，直接改用
   `grep(include="*.h", path=E:\Doodle\src\doodle_core\metadata, pattern="std::optional<")` 兜底。
2. 读目标实体头文件，确认现有成员写法作为模板；读 `src/doodle_lib/sqlite_orm/sqlite_database.cpp` 中
   `grep pattern=reg_table<实体>` 的上下文，确认 `.add_column` 链的既有参数（`not_null()`、`default_value(...)`）。
   用户只给了行号（如 `task.h:53`）时，用 `read` 看该行前后的成员并**明确复述字段名与类型**后再动手。
3. 新增枚举类型字段时，枚举若定义在 `task.h` 等公共头里，**不要**把它挪走或重定义；需要独立文件时
   在 `src/doodle_core/metadata/seedance2/CMakeLists.txt` 的 `PUBLIC` 列表显式登记新 `.h`（该列表是手写清单）。
4. 在实体类里新增成员（`小写下划线_` 结尾，与声明顺序一致）：
   ```cpp
   task_backend backend_{task_backend::seedance2};
   std::string kmt_key_;
   std::string model_name_;
   ```
5. 在 `put_property_list()` 属性映射表里加一行 `std::pair`，位置与成员声明顺序一致：
   ```cpp
   std::pair{"backend", &ai_episode_model_resolution_limit::backend_},  //
   std::pair{"kmt_key", &ai_studio::kmt_key_},                          //
   std::pair{"model_name", &seedance2::task::model_name_},               //
   ```
   键名（`"model_name"`）= 成员名去掉尾部 `_`，与 Step 9 的列名、Step 6 的 JSON 键保持一致。
6. JSON 序列化：普通字段在 `to_json` 与 `from_json` 两侧同步；`from_json` 用既有的 `contains` + `get_to` 写法
   （**不要**用会抛异常的 `j.at(...)` 直读）。
   ```cpp
   if (j.contains("backend")) j.at("backend").get_to(p.backend_);
   ```
   - **可选（可空）字段**（用户说「这个列在反序列化 json 时是可选的」）：同样只用 `if (j.contains(...))` 包住，
     缺失键时保留成员默认值、不抛异常；`to_json` 照常写出该字段。members 若是 `std::optional<T>`，`get_to` 直接
     对 optional 成员可用（`sqlite_statement_printer<std::optional<T>>` 继承自 `sqlite_statement_printer<T>`，
     见 `src/doodle_lib/sqlite_orm/orm/sqlite_statement.h`），无需自行判空。
   - 密钥/凭据类字段（`kmt_key`、`apipy_key`、`seedance2_key`、`transfer_station_key`）**只在 `from_json` 读入、
     不进 `to_json`**，与同实体既有做法和 `docs/api/components/schemas/*.yaml` 契约一致。
7. 在 `src/doodle_lib/sqlite_orm/sqlite_database.cpp` 的 `reg_table<实体>("表名")` 链尾追加一列，列名 = 成员名去掉尾部 `_`：
   - **非空列**必须带 `not_null()` 与 `default_value(...)`，枚举列用枚举名作默认值：
     ```cpp
     reg_table<seedance2::ai_episode_model_resolution_limit>("seedance2_ai_episode_model_resolution_limit")
         ...
         .add_column(
             "backend", &seedance2::ai_episode_model_resolution_limit::backend_, not_null(), default_value("seedance2"s)
         );
     ```
   - **可选（可空）列**（`std::string`/`std::optional<T>` 且用户要求 JSON 可选、或没有给出默认值语义）：
     `.add_column` **不带** `not_null()`，也**不带** `default_value(...)`，只给列名、成员指针与（需要时）表/列位次：
     ```cpp
     reg_table<seedance2::task>("seedance2_task")
         ...
         .add_column("model_name", &seedance2::task::model_name_);
     ```
     不确定时先读 `src/doodle_lib/sqlite_orm/orm/storage.h`（`not_null` / `not_null_`）与
     `storage_impl.h`（`add_column` 选项合并）确认语义，再决定要不要加约束。
8. **提交时保存**（用户说「在 <http 文件>:行 添加保存」）：在 HTTP 处理器的 `post` 实现里，把**已经解析出来**的
   请求结构体字段赋给构造/保存的实体，再交给既有落库路径（`create_dependent`、`run_sql` 等）。
   `src/doodle_lib/http_method/seedance2/task.cpp` 的生长路径是先 `parse_param` 得到 `l_info`，再由 `l_info`
   构造 `seedance2::task`；因此写 `l_info.model_`（或对应用户确认的字段名）即可，位置放在实体落库（`create_dependent`）
   之前：
   ```cpp
   l_task.model_name_ = l_info.model_;   // 具体写法以该文件既有构造代码为准
   ```
   用户确认过「from_json 可选读入，客户端解析出的模型覆盖它」这类语义时，就照此实现；不要改 JSON 契约去
   顺手新增必填项，也不要为此改 `docs/api/`（除非用户要求）。

### B. 函数签名 / 参数变更后的调用点传播

1. **先定形状**：读头文件与实现的既有签名，确认新参数的**类型与名字**（用户给的 `std::string in_cookie` 就照抄，
   不要改成 `const std::string&` 等自创写法）；入参一律常量值/常量引用，不要 out-parameter。
2. **改声明再改实现**：
   ```cpp
   // computers.h
   #include <string>                                              // 新类型要用到的标准头
   boost::asio::awaitable<void> run_next_task(std::string in_cookie);

   // computers.cpp
   boost::asio::awaitable<void> computers_assign_task::run_next_task(std::string in_cookie) { ... }
   ```
   同时把函数体里原来自造的固定值换成新参数（证据：派发循环 `l_ptr->write_msg("run_task")` → `l_ptr->write_msg(in_cookie)`）。
3. **grep 全量调用点**：`esearch` 的正则对 C++ 签名常常 0 命中（实测 `run_next_task\(` 返回 `total: 0`），
   不要换写法反复试，直接 `grep`：
   ```
   grep(pattern=run_next_task, path=E:\Doodle\src)
   ```
   出来的每一处都过一遍：声明、实现（这两处应已是新签名）以及**所有调用点**（证据：`seedance2/depth_video.cpp` 的
   `co_await computers_assign_task::get_instance().run_next_task();`）。再 grep 一次 `run_next_task\(\)` 确认无参调用残留。
4. **在源头生成新参数所需的数据并持久化**：调用点拿不到的 cookie，不要在每个调用点各造一份，而是在**提交任务**处
   生成一次并写进任务行，派发时从任务行取出。证据做法：在 `distributed_task.cpp` 匿名 namespace 新增
   `make_submitter_cookies(const uuid&)`，把原 `run_next_task_impl` 里的 JWT 逻辑原样搬过去；再在 `l_ptr->submitter_cookies_ =
   make_submitter_cookies(l_ptr->submitter_);` 后随 `sql_modify_statement_vector_t` 的其他字段一起落库。
   生成 cookie 这类逻辑用到的 JWT 头（如 `#include <jwt-cpp/traits/nlohmann-json/traits.h>`）在调用点文件里补齐。
5. 调用点把该数据取出传给新参数（`run_next_task(l_ptr->submitter_cookies_)` 一类），保持与 Step 3 找到的全部位置一致。

### 共用收尾

9. **不动升级**：不修改 `sqlite_upgrade.cpp` / `sqlite_upgrade.h`；若之前已误加，按下方「回滚误加的升级迁移」逐处还原。
10. 用 `git diff` 核验升级文件零残留（把实际改过的文件一并列出）：
    ```
    git -C E:\Doodle diff -- src/doodle_lib/sqlite_orm/sqlite_upgrade.cpp src/doodle_lib/sqlite_orm/sqlite_upgrade.h
    ```
    该命令**无任何输出**才通过；再 `git -C E:\Doodle status --short` 确认没有新迁移文件。
11. 编译验证（唯一验证手段，**不跑任何测试**）：
    ```
    cmake_build(preset="debug_doodle", timeoutMs=3600000)
    ```
    以工具返回的 `ok` / exit 0 为准。**首次编译失败属常态**，只看 `diagnostics` 的文件与行号：缺 include 就补 include
   再编（证据：补 `#include <doodle_core/metadata/kitsu_ctx_t.h>` 后 exit 0），不要凭猜一次补一堆。
    只改实体头与 `sqlite_database.cpp` 时也可用
    `cmake_build(buildDir="build/Ninja_debug", targets=["doodle_lib"], timeoutMs=3600000)`。
12. 汇报：列出全部同步点（实体场景：四处 + 提交时保存点；签名场景：声明 / 实现 / 每个调用点 / 数据源头）的文件与位置、
    可选列不带约束的写法、`git diff` 零残留的证据、编译结果；状态为**未提交**，不要 `git commit`。

## 回滚误加的升级迁移

若上一轮已误加升级，按证据中的 5 处逐一还原（以 `git diff` 为准逐处核对，不要只删结构体）：

1. `sqlite_upgrade.cpp`：删除新增的 `struct upgrade_N_t : sqlite_upgrade` 定义。
2. `sqlite_upgrade.cpp`：删除对应的工厂函数 `std::shared_ptr<sqlite_upgrade> upgrade_N() { ... }`。
3. `sqlite_upgrade.cpp`：把 `constexpr std::size_t g_old_version` 改回原值（本仓库当时为 `34`）。
4. `sqlite_upgrade.h`：删除 `std::shared_ptr<sqlite_upgrade> upgrade_N();` 声明及其上方注释。
5. `sqlite_database.cpp`：把 `upgrade_init()` 里的 `auto l_list = {..., details::upgrade_N(), ...};` 还原为原清单——
   但**保留**同一文件 `reg_table<实体>` 里新加的 `.add_column`。

还原后执行共用收尾的 Step 10 的 `git diff` 与 Step 11 的编译。

## Pitfalls

- **顺手写升级脚本 / 改版本号**：新增 `upgrade_N`、把 `g_old_version` 从 34 改到 35、在清单里挂新升级，都会被用户直接否决（"升级部分不动"）。用户没要求迁移就绝不碰升级文件。
- **臆造迁移 API**：`session` 上没有 `restore_column`，那样写编译必失败。升级里补列的正确写法是
  `session.add_column(表名, 列名, orm::column_type::text, 默认值)`（见 `src/doodle_lib/sqlite_orm/orm/session.h`）；
  但本 skill 的场景根本不需要写迁移，先确认再动手。
- **可选列误加 `not_null()`/`default_value`**：用户说「反序列化时可选」就意味着库里允许空，照非空列模板写会把空值写成约束冲突；
  可空列的 `.add_column` 只给列名与成员指针。
- **`from_json` 用 `j.at(key)` 裸读**：缺失键会抛异常，与「可选」直接矛盾；一律 `if (j.contains("key")) ...`。
- **漏掉提交时保存**：只做完四处同步点，HTTP 提交路径仍不会把这个值写进新实体，用户要求的「在提交里保存」就没实现；
  在处理器 `post` 里把已解析的 `l_info` 字段赋给实体，并在 Step 12 汇报中单列该行。
- **加错类**：同一个头文件里 `ai_episode` 与 `ai_episode_model_resolution_limit` 是两个实体，字段加错类会连带写错表注册、
  后续全部返工。Step 1 先确认用户指的是哪个类（可用 `read` 看具体行号范围）。
- **只改成员和 add_column 就以为完成**：`put_property_list()` 决定 ORM 读写名、`from_json` 决定 HTTP 输入解析，缺一不可。
- **给密钥字段加进 `to_json`**：会与 `docs/api/components/schemas/*.yaml` 契约冲突并泄露凭据。
- **新建 `.h` 忘了登记 CMake**：`src/doodle_core/metadata/seedance2/CMakeLists.txt` 的 `PUBLIC` 源文件列表是手写的，不登记不会进构建。
- **改了声明就停手**：签名变更后只改 `.h`/`.cpp`，其他文件仍按旧签名调用，编译一次要等几分钟才知道漏了谁；Step B3 的 `grep` 必须先做完再编译。
- **`esearch` 0 命中就放弃**：C++ 签名里的 `(` 等字符常导致正则不匹配（实测 `run_next_task\(` → `total: 0`，而 `grep` 同一模式找到 6 处）。直接换 `grep`，不要反复换正则。
- **在每个调用点各造一份数据**：cookie/JWT 这类应在提交处生成一次并落库，调用点只负责取用与传参；否则多调用点逻辑重复且不一致。
- **首次编译报错就认为是改坏了**：实测首编 `debug_doodle` 以 exit 2 失败（5 个 error），全部是缺 include，按诊断补齐后重编即 exit 0；先读 `diagnostics` 再动代码。
- **跑测试或 release 构建**：本仓库绝不测试，验证手段只有编译；`Ninja_release` / `debug_maya` 不在本场景内，用户已要求停用 release 构建。
- **自己拼 cmake 命令行**：构建入口只用 dsh-cmake 插件的 `cmake_build` / `cmake_configure`，不要手工激活 VS 环境或用 `--fresh`，也不要调高 `parallel`。
- **误判构建耗时**：实体头被多数文件包含，一次改动可能触发数十个目标重编（实测约 76 个、253s；实测一次完整 `debug_doodle` 约 357s，含一次失败的尝试共约 56s 到 30s 的两次 `debug_doodle` 增量），需把 `timeoutMs` 给足。
- **在代码里加注释**：除非任务明确要求，不写注释。

## Verification

- `git -C E:\Doodle diff -- src/doodle_lib/sqlite_orm/sqlite_upgrade.cpp src/doodle_lib/sqlite_orm/sqlite_upgrade.h` **无输出**；
  `git status --short` 中没有新增迁移文件。
- 实体场景：四处同步点齐全——成员 / `put_property_list()` / `from_json`（以及普通字段的 `to_json`） / `reg_table` 的 `add_column`；
  非空新列带 `not_null()` + `default_value(...)`，**可选新列两者都不带**。
- `from_json` 里该字段被 `if (j.contains(...))` 包住，键缺失时解析不抛异常；`to_json` 与 `from_json` 键名与 `put_property_list` 键名、列名一致。
- 用户要求「在提交时保存」时，处理器 `post` 实现里有对实体成员的赋值，且位于实体落库调用之前。
- 签名场景：`grep(pattern=<函数名>, path=E:\Doodle\src)` 的每一处都是新签名，且不再存在无参调用点（对无参版本再 grep 一次为空）；
  函数体内不再出现被替换掉的固定值（如 `"run_task"`）。
- `cmake_build` 返回 `ok: true`（exit 0、无 error diagnostics）；失败按 `diagnostics` 中的文件与行号修正。

## 已知 TODO

- `src/doodle_lib/http_method/seedance2/task.cpp:466-491` 提交路径中 `l_info.model_` 的确切赋值语句与位置（证据只给出区间与
  用户确认的语义，未给出该区间原文）；下次落地时用 `read(path=src/doodle_lib/http_method/seedance2/task.cpp, offset=466, limit=26)`
  确认实际写法后再把上方示例替换为原文。
