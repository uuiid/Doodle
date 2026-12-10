---
name: doodle-src-test-cpp-entry-hookup
description: 在 Doodle 仓库的 src/test 下新增纯 C++ 侧测试（如 beast_request_sender 的 HTTP/HTTPS 用例）并把它们接进可调用的持续化入口——不改动既有 test_reg/test_column_name 等文件，客户端类走独立 run_<name>_tests() 入口而不注册 create_test_route 路由，需要命令行开关时用退出码加文本结果返回；当用户说“在 src/test 加 C++ 测试”“给某个客户端类加 HTTP/HTTPS 用例”“加个命令行开关单独跑这些测试”“注意运行后的返回方式”时使用。
whenToUse: 触发词包括“src/test 加测试”“C++ 侧测试 / C++ 单测”“beast_request_sender 测试”“run_xxx_tests”“命令行开关 --xxx”“退出码返回测试结果”。若任务其实是 test_js 下的 Playwright HTTP 契约测试，改用 doodle-test-js-contract-tests；若是给 ai_client_base 造模拟 HTTP 层，用 doodle-mock-http-client-for-test 的设计规程，本技能只负责把它接到 src/test。
---

# Doodle src/test 新增 C++ 测试并接入可调用入口

目标：在 `src/test` 落地可编译、可单独运行的 C++ 测试，并让结果能以退出码 + 文本被外部（CI/命令行）读取，而不是做一个“没人调用、只打日志”的文件。

## 前置判断

- 任务对象是 **C++ 侧**（`src/test`、`src/doodle_lib/**` 的类）：用本技能。
- 任务对象是 `test_js` 下的 Playwright HTTP/WebSocket 契约测试：改用 `doodle-test-js-contract-tests`（它在 frontmatter 里明确写明不覆盖纯 C++ `src/test`）。
- 需要“为某个客户端类造模拟 HTTP 层”的设计规程：那是 `doodle-mock-http-client-for-test`，本技能只负责把它落到 `src/test` 的入口与开关。

## Steps

1. **先摸清 `src/test` 现有形态，再动手。** 依次读：
   - `src/test/CMakeLists.txt`（`add_executable` / `add_test` 的实际写法、源文件列表、链接库）
   - `src/test/test_main.cpp`（主入口，通常极短，转调 `main_macro` 之类）
   - `src/test/test_reg.cpp` / `test_reg.h`（`create_test_route()` 注册表）
   - 至少两个既有 `test_*.cpp` + 对应 `.h`（如 `test_column_name.h/.cpp`）
   记录结论：现有测试是 `DOODLE_HTTP_FUN` + `reg_c<T>()` 注册进 `create_test_route()` 的 **HTTP 路由形式**，没有单元测试框架，`add_test` 只跑 `--selftest`。
2. **确认仓库约束。** 读 `AGENTS.md`，重点看“`src/test/**` 的既有内容不要改动”一类约束；据此确定落点是**新增文件**而不是改既有测试文件。
3. **选择暴露方式（关键决策）。**
   - 被测对象是**客户端/需要真实外连**（如 `beast_request_sender` 发 HTTP/HTTPS 请求）：**不要**注册成 `create_test_route()` 的 HTTP 路由，改为暴露普通函数入口。
   - 新文件 `src/test/test_<name>.cpp`（配套 `test_<name>.h`）暴露：
     ```cpp
     namespace doodle::test {
     struct test_case_result_t { std::string name; bool passed; std::string message; };
     // 返回 {用例名, 是否通过, 失败说明}
     DOODLELIB_API std::vector<test_case_result_t> run_<name>_tests();
     }
     ```
   - **不改动**既有的 `test_reg.cpp`、`test_column_name.*` 等文件。
4. **在 `src/test/CMakeLists.txt` 里登记新源文件**：加入现有 `add_executable` 的源文件列表（或按现有风格新建目标），并按既有写法补 `add_test`，使开关/入口能被构建与 `ctest` 调用。
5. **用户要求命令行开关时，先读退出路径再写代码。** 顺序读：
   - `src/test/kitsu_supplement_test.h/.cpp`（测试用的 supplement 子类，含 main 入口附近的代码）
   - `src/doodle_lib/launch/kitsu_supplement.h/.cpp`（基类实现，看它如何启动/退出）
   - `src/doodle_lib/core/app_base.h`（`class DOODLELIB_API app_base` 的 `bool init()`、`run(...)`、`quit`、`post`、`stop`）
   目的：确认 `init()` 返回 true 之后事件循环如何退出、退出码怎么带出去；**不要**在没读清楚生命周期前就写 `exit()`/`return`。
6. **实现开关与返回方式。** 开关解析放在主入口派生处（`kitsu_supplement_test` 一侧）；命中开关时同步执行 `run_<name>_tests()`，逐条 printf/日志输出“用例名 + 通过/失败 + 失败说明”，然后：
   - 全部通过 → 退出码 `0`；任一失败或异常 → 退出码非 `0`（如 `1`）。
   - 通过 `app_base` 的正常退出路径结束（依据 step 5 确认的 `quit`/`run` 调用），使 `add_test` 能靠退出码判定 `ctest` 结果。
   - 不要把失败仅写成日志后返回 0，也不要在 `init()` 里直接硬退。
7. **HTTP 与 HTTPS 用例各写一条。**
   - HTTP：构造 `http://<host>:<port>/<path>` 的请求，起一个可控的本地监听（或用既有测试服务），断言状态码、响应体/头字段。
   - HTTPS：构造 `https://...` 请求，需提供可用的 SSL context（证书/SNI 设置），断言握手成功后的响应；证书缺失时该用例应明确失败并给出可读说明，而不是崩溃。
   - 每条用例填入 `test_case_result_t` 的 name/passed/message。
8. **构建并实跑**：按仓库习惯构建 `src/test` 目标，运行 `--selftest` 与新开关，`echo $LASTEXITCODE`（PowerShell `$LASTEXITCODE`）确认退出码。

## Pitfalls

- **加载错技能**：`doodle-test-js-contract-tests` 只管 `test_js` 的 Playwright 契约测试，对 `src/test` 无覆盖。看到 `src/test` 就换成本技能。
- **把客户端测试硬塞进 HTTP 路由**：`beast_request_sender` 本身就是 HTTP 客户端，注册成 `create_test_route()` 会产生自测自环且无法独立运行；用 `run_<name>_tests()` 入口。
- **改动既有文件**：`AGENTS.md` 明确 `src/test/**` 既有内容不要改，落点只能是新增文件 + 在 `CMakeLists.txt` 里登记。
- **只打印日志不返退出码**：用户明确要求“注意运行后的返回方式”，`add_test`/CI 只看退出码；必须 0/非 0 表达结果。
- **没摸清生命周期就退出**：需要沿 `kitsu_supplement_test` → `kitsu_supplement` → `core/app_base.h` 的 `init()/quit()` 链确认退出路径，否则测试进程可能挂住或提前退出。
- **新增了文件但没登记**：忘记在 `src/test/CMakeLists.txt` 的源文件列表里加，或没加 `add_test`，测试形同不存在。
- **HTTPS 用例没有 SSL context**：直接断言会因握手失败报出难懂的 beast/asio 错误，先确认 SSL context 配置并给出明确失败说明。

## Verification

- `src/test/CMakeLists.txt` 中包含新 `test_<name>.cpp`，且存在对应 `add_test`。
- `git status` 显示只新增了 `test_<name>.h/.cpp` 与 CMakeLists 登记，既有 `test_reg.*`、`test_column_name.*` 未被修改。
- 构建通过；`--selftest` 行为不变。
- 运行新开关：通过时退出码为 0，人为破坏一条用例后退出码非 0，且 stdout 里能看到“用例名 + 是否通过 + 失败说明”。
- 用例覆盖 HTTP 与 HTTPS 两条路径，HTTPS 分支能说明 SSL context 的来源。
- 无 TODO 遗留（本技能正文未依赖未验证的结论；如实现中遇到 `app_base` 退出方式与本文不一致，以源码为准并回填本技能）。
