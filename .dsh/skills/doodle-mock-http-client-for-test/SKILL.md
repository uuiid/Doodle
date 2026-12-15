---
name: doodle-mock-http-client-for-test
description: 在 Doodle 仓库的 src/test 下新增 C++ 侧测试——为继承 ai_client_base 的客户端（seedance2_client、apipy_image_client、kmt_image_client、sand_client 等）落地 mock 测试（可派生客户端，必要时经用户同意去掉 final；覆写 make_sender/make_ip_sender/make_download_sender；新建独立命名的规则表替身类按 method + 目标前缀出队预置 http_response_t；挂新 URL 路由；用 submit_task 直测；起 doodle_kitsu_supplement_test 实跑并回归其他组），以及把这些测试接进可调用的持续化入口（独立 run_<name>_tests() 而不注册 create_test_route 路由、命令行开关、退出码 + 文本结果）；当用户说“给某某客户端做测试替身/模拟 HTTP 返回/mock 客户端测试/走 submit_task 直测/新 URL 不复用既有替身名字”“在 src/test 加 C++ 测试”“加个命令行开关单独跑这些测试”“注意运行后的返回方式”时使用。
whenToUse: 用户要在 src/test 下为一个已存在的 Doodle AI 客户端（src/doodle_lib/http_client/*.cpp 里继承 ai_client_base 的类）新增或修复 mock 测试；或要在 src/test 里加纯 C++ 测试（如 beast_request_sender 的 HTTP/HTTPS 用例）并接上可调用入口（run_xxx_tests 函数、命令行开关 --xxx、退出码）。典型说法：注入 sender_ 被覆盖、make_sender 不是虚、派生测试子类、规则表替身、下载/图片 URL 用例报 bad variant access、要 b64 data-uri 的合法 PNG、测试跑到真实网络拿到无效令牌、C++ 侧测试/单测、退出码返回测试结果。test_js 下的 Playwright 契约测试改用 doodle-test-js-contract-tests；仅需给出“能否多态替换 http_client_ssl”的只读方案时，用本 skill 的参考文件 references/legacy-http-client-cii-plan.md。
version: 3
---

# Doodle AI 客户端的 mock 测试替身（落地规程）

目标：让客户端测试不触网、用例可枚举、失败原因可见。核心是两条：**客户端侧可派生并覆写虚工厂**，**HTTP 侧用一个新类名的规则表替身**。

适用范围：`src/doodle_lib/http_client/**` 下继承 `ai_client_base` 的客户端；mock 测试放 `src/test`。

## Steps

1. **确认工作目录与目标客户端**：`pwd` 应为 `E:\\Doodle`。列出 `src/doodle_lib/http_client/` 下的 `*_client.h/.cpp`，确认目标类的基类是 `ai_client_base`，并读它的 `submit_task` / `query_task`，记录每一处发送请求与下载文件的调用点。

2. **判定可派生性（先于写任何测试）**：
   - 目标类是否 `final`？是则必须先与用户确认能否去掉；用户同意后再去掉 `final`（证据里 `seedance2_client`、`apipy_image_client` 均按此路径处理）。
   - 基类工厂函数的当前形态：`ops_inspect_local_file(path=src/doodle_lib/http_client/ai_client_base.h)` 读 `make_sender` / `make_ip_sender` / `make_download_sender` 的声明；需要时按既有 `make_ip_sender`/`make_download_sender` 的做法把它们提升为 `protected virtual`。
   - 只看本次测试真正走到的工厂：若 `submit_task` 里没有 `get_ip_str()` 调用，就只需覆写 `make_sender()`（提交/查询）与 `make_download_sender()`（下载），不必覆写 `make_ip_sender()`。

3. **写可派生客户端（测试侧 subclass）**：在 `src/test` 新建头文件，派生自目标客户端，只覆写需要的工厂函数，返回替身对象：
   ```cpp
   class test_<name>_client_t : public <name>_client {
    public:
     [[nodiscard]] std::shared_ptr<http_request_sender> make_sender() const override;
     [[nodiscard]] std::shared_ptr<http_request_sender> make_download_sender() const override;
     // 把替身暴露给用例：main_sender() / download_sender()
   };
   ```
   用例里只拿这个子类，不去改生产类的成员。

4. **写独立规则表替身**：新建名字独立的 sender 类（如 `test_apipy_request_sender`、`test_kmt_request_sender`），**不要复用既有替身名**（如 `test_seedance2_request_sender`）。规则表结构：
   ```cpp
   struct rule_t {
     boost::beast::http::verb method_;
     std::string target_prefix_;
     std::deque<http_response_t> responses_;
     http_response_t fallback_;
   };
   void add_rule(boost::beast::http::verb, std::string target_prefix,
                 std::deque<http_response_t> responses, http_response_t fallback);
   ```
   `send()` 匹配 method + 目标路径前缀，依次弹出预置响应；队列空了用 `fallback`。路由绑定的是**新 URL**（例如新增 `src/test/test_<name>_client_route.h`，用 `DOODLE_HTTP_FUN` / `DOODLE_HTTP_FUN_OVERRIDE(get)` / `DOODLE_HTTP_ROUTE` 声明一个测试专用路径），与既有测试 URL 并存、互不覆盖。

5. **写用例并直测 `submit_task`**：每个用例新建一个客户端替身（`make_client()` 之类的工厂），按 method + 目标前缀填规则表，然后直接 `co_await` / 等待 `submit_task`、`query_task` 的结果，断言状态与返回值，输出 `{"<case>": {"pass": bool, "detail": str}}` 形式的结果表；失败时把原始响应体打进 `detail`（排障靠它）。

6. **构造 file 变体的响应**：凡走下载/取文件的路由（图片 URL、`download_raw_file` 之类），响应必须是 **file 变体**；直接传默认 `http_response_t{}`（string 变体）会在读 body 时 `bad variant access`。统一用一个辅助函数：
   ```cpp
   http_response_t make_file_ok() {
     http_response_t l_res{};
     l_res.result_ = boost::beast::http::status::ok;
     l_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-image.png"}};
     return l_res;
   }
   ```
   需要 b64 data-uri 分支时，用 python 现场生成一个最小合法 PNG 的 base64（`zlib` + `struct` 手工拼 IHDR/IDAT，或任一等价的最小 PNG），把生成的串写进用例常量，不要凭记忆编造。

7. **编译**：`cmake_build(preset=debug_doodle, timeoutMs≈3600000)`，确认 exit 0 且无 error diagnostics。

8. **起服务并实跑本组**：`kitsu_server_start(mode=local, port=50088)`，然后 `curl -s -m 120 "http://127.0.0.1:50088/api/doodle/test/<新路径>"`，再用 `curl -s -o /dev/null -m 15 -w "%{http_code}\\n" "http://127.0.0.1:50088/api/doodle/test/sql-shape"` 探活。统计 pass 数并逐条打印失败用例的 `detail`。

9. **回归其余组**：对同机上其他客户端组（如 `seedance2-client`、`apipy-image-client`、`http-sender`）用同一循环脚本各跑一次，全部通过再收尾。

10. **收尾**：`kitsu_server_stop` 释放实例；汇报按「改了什么 → 原行为/新行为 → 实跑 N/N 通过 + 回归结果」结构，指出客户端实现里被测试暴露的问题。

## Pitfalls

- **注入 `sender_` 无效**：`submit_task` / `query_task` 里会无条件 `sender_ = make_sender();` 重建真实 sender，覆盖测试注入，结果请求走到真实网络（表现为“无效的令牌”这类线上错误）。必须覆写 `make_sender()` 返回替身，而不是改 public 成员。
- **`final` 挡住派生**：目标类仍是 `final` 时无法派生测试子类；这属于生产代码改动，先取得用户同意再删，并在汇报里单独标出。
- **`make_sender()` 不是虚函数**：按 `make_ip_sender`/`make_download_sender` 的既有做法改成 `protected virtual`，否则 override 不生效。
- **复用既有替身名**：直接拿 `test_<other>_request_sender` 改会造成两组测试互相污染；替身类名、URL、路由函数都要新起。
- **默认 `http_response_t{}` 走文件路由**：默认是 string 变体，下载路径读 body 时 `bad variant access`；统一用 `make_file_ok()` 之类显式构造 file 变体。
- **用例返回空但服务仍响应别路**：路由无输出而探活 200，多半是进程在该请求里崩了。用 `kitsu_server_status` 看退出码（`2147483651` = `0x80000003` = debugbreak），再二分定位是哪条用例。
- **详情被裁掉看不到真因**：断言失败时把原始响应体（服务端返回的 JSON/错误串）写进用例输出，不要只在调试期临时打印。
- **grep 只看 0 结果**：必须看 `matchedTotal` / `pageComplete` / `scanComplete` 再判断；读大文件用 `ops_inspect_local_file(offset/limit)` 分段读，注意前一轮编辑会改变行号。
- **越界改生产网络路径**：除了用户明确同意的 `final` / `virtual` 提升，生产路径保持零改动；任何触及 `http_client_core` 真实实现的改动都要单列为风险项。

## Verification

- 目标客户端已可派生（非 `final`），且只覆写了真正被调用到的工厂函数；`ai_client_base.h` 里对应工厂是 `protected virtual`。
- 替身类名、URL、路由函数均为新名字，未与既有 `src/test` 测试冲突；规则表按 method + 目标前缀命中，队列耗尽回落 fallback。
- 文件/下载类用例的响应都是 file 变体；b64 用例里的 PNG 是现场用 python 生成的。
- `cmake_build` exit 0；`curl` 本组输出 pass 数与失败详情，失败数为 0，且探活路由返回 200。
- 其余测试组回归全绿，`kitsu_server_stop` 已执行，没有遗留运行实例。
- 细节清单见 references/mock-test-checklist.md；旧版“仅出方案”的判定流程见 references/legacy-http-client-cii-plan.md。

## B. 接进可调用入口（run_&lt;name&gt;_tests / 命令行开关 / 退出码）

mock 测试写完只放文件是不够的，必须能被单独触发、结果能被外部（CI / 命令行）读到。**本节适用于 `src/test` 下所有 C++ 测试**，不只是 mock 客户端。

1. **先摸清 `src/test` 现有形态。** 依次读：
   - `src/test/CMakeLists.txt`（`add_executable` / `add_test` 写法、源文件列表、链接库）
   - `src/test/test_main.cpp`（主入口，通常极短，转调 `main_macro` 之类）
   - `src/test/test_reg.cpp` / `test_reg.h`（`create_test_route()` 注册表）
   - 至少两个既有 `test_*.cpp` + 对应 `.h`

   结论通常是：既有测试是 `DOODLE_HTTP_FUN` + `reg_c<T>()` 注册进 `create_test_route()` 的 **HTTP 路由形式**，没有单元测试框架，`add_test` 只跑 `--selftest`。

2. **落点只能是新增文件**，不要改既有 `test_reg.*`、`test_column_name.*` 等。

3. **选择暴露方式（关键决策）：**

   - 被测对象是**客户端 / 需要真实外连**（如 `beast_request_sender` 发 HTTP/HTTPS）：**不要**注册成 `create_test_route()` 的 HTTP 路由，改用普通函数入口——注册成路由会产生"自测自环"且无法独立运行。

     ```cpp
     namespace doodle::test {
     struct test_case_result_t { std::string name; bool passed; std::string message; };
     DOODLELIB_API std::vector<test_case_result_t> run_<name>_tests();
     }
     ```

   - 被测对象可以用规则表替身完全离线（本技能 A 段那种）：挂到新的 `DOODLE_HTTP_ROUTE` 上，走 `curl` 触发，返回 `{"<case>": {"pass": bool, "detail": str}}`。

4. **在 `src/test/CMakeLists.txt` 登记新源文件**（加入现有 `add_executable` 的源列表，或按现有风格新建目标），并按既有写法补 `add_test`。漏登记 = 测试形同不存在。

5. **需要命令行开关时，先读退出路径再写代码。** 顺序读：
   - `src/test/kitsu_supplement_test.h/.cpp`（测试用 supplement 子类，含 main 入口附近）
   - `src/doodle_lib/launch/kitsu_supplement.h/.cpp`（基类，看它如何启动/退出）
   - `src/doodle_lib/core/app_base.h`（`bool init()`、`run(...)`、`quit`、`post`、`stop`）

   目的：确认 `init()` 返回 true 之后事件循环如何退出、退出码怎么带出去。**没读清楚生命周期前不要写 `exit()` / `return`。**

6. **开关解析放在 `kitsu_supplement_test` 一侧**；命中开关时同步执行 `run_<name>_tests()`，逐条输出"用例名 + 通过/失败 + 失败说明"，然后：
   - 全部通过 → 退出码 `0`；任一失败或异常 → 非 `0`（如 `1`）。
   - 通过 `app_base` 的正常退出路径结束，使 `add_test` 能靠退出码判定 `ctest` 结果。
   - 不要把失败只写进日志后返回 0，也不要在 `init()` 里硬退。

7. **按仓库习惯构建并实跑**：跑 `--selftest` 与新开关，确认退出码。人为破坏一条用例，确认退出码变成非 0。

## C. 两类入口的 Pitfalls

- **把客户端测试硬塞进 HTTP 路由**：`beast_request_sender` 本身就是 HTTP 客户端，注册成 `create_test_route()` 会自测自环且无法独立运行——用 `run_<name>_tests()`。
- **只打印日志不返退出码**：用户明确要求过"注意运行后的返回方式"，`add_test`/CI 只看退出码，必须 0 / 非 0 表达结果。
- **没摸清生命周期就退出**：沿 `kitsu_supplement_test` → `kitsu_supplement` → `core/app_base.h` 的 `init()`/`quit()` 链确认，否则测试进程可能挂住或提前退出。
- **HTTPS 用例没有 SSL context**：直接断言会因握手失败抛出难懂的 beast/asio 错误；先确认 SSL context 来源，证书缺失时该用例要给出可读说明而不是崩溃。

## D. 两类入口的 Verification

- 走 HTTP 路由形态：新路径 `curl` 输出全部 `pass: true`，且探活其它路由仍 200。
- 走函数入口形态：`src/test/CMakeLists.txt` 含新 `test_<name>.cpp` 且有对应 `add_test`；`git status` 只显示新增文件与 CMakeLists 登记，既有 `test_reg.*` / `test_column_name.*` 未被修改；跑新开关时通过为 0、破坏一条后非 0，stdout 能看到"用例名 + 是否通过 + 失败说明"。
- 两种形态都：`cmake_build` exit 0；`kitsu_server_stop` 已执行，无遗留实例。
