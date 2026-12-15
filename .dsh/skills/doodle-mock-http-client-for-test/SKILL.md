---
name: doodle-mock-http-client-for-test
description: 在 Doodle 仓库为继承 ai_client_base 的客户端（如 seedance2_client）设计测试用工厂 + 模拟 HTTP 层替代方案——先读调用点与 core/http_client_core.h 确认 read_and_write 是否为虚/模板及 http_client_ssl 的构造函数与私有成员约束，再判定「派生 mock 注入 http_client_ptr_」是否可行并给出生效路径；当用户要求“给某某客户端做测试替身/模拟 HTTP 返回/mock http_client_ptr_/不改真实请求跑客户端测试”时使用。
whenToUse: 用户要为一个已存在的 Doodle AI 客户端（src/doodle_lib/http_client/*.cpp 里继承 ai_client_base 的类）设计或落地“测试时不发真实 HTTP、返回构造好的响应”的方案；典型说法：替换 http_client_ptr_、派生 mock_http_client_ssl、模板子类继承 http_stream_base 模拟返回、工厂按测试/真实场景选择客户端、给出硬约束与预期改动文件。仅给方案不改代码时，明确声明本轮不改代码。
version: 1
---

# Doodle 客户端的测试用模拟 HTTP 层（方案规程）

本规程只做一件事：在写任何代码之前，用仓库里的真实声明判定“模拟 HTTP 返回”在当前代码形态下哪条路径可行，并产出「硬约束 + 生效路径 + 工厂如何选择模拟/真实客户端 + 预期改动文件与测试接入点」的结构化方案。

证据出处：`src/doodle_lib/core/http_client_core.h`、`src/doodle_lib/core/http_client_core.cpp`、`src/doodle_lib/http_client/seedance2_client.cpp`。

## Steps

1. **确认工作目录与目标客户端**：`pwd` 应为 `E:\\Doodle`（`resolvedFrom=workingDirectory`）。列出 `src/doodle_lib/http_client/` 下的 `*_client.h/.cpp`，确认要替身的是哪个类、它的基类是不是 `ai_client_base`。

2. **读目标客户端的实际调用形态**：用 `ops_inspect_local_file(path=<client>.cpp, offset=..., limit=...)` 分段读 `http_client_ptr_->read_and_write(...)` 的每一处调用点，记录：
   - 模板实参顺序（`RequestType` / `ResponseBody` / `Handle`）；
   - `response<ResponseBody>` 的具体类型（如 seedance2 查询接口返回的 body 类型）；
   - 是否用了 `boost::asio::use_awaitable` 或自定义 `Handle`；
   - 调用点的错误处理（`beast::error_code`、`response.result()`、body 解析方式），这决定模拟层要伪造到什么程度。

3. **确认 read_and_write 的声明形态**：`ops_inspect_local_file(path=src/doodle_lib/core/http_client_core.h, offset=<声明所在行>, limit=...)`，逐字记录签名，判断三件事：
   - 是否带 `virtual`；
   - 是否是 `template <typename ResponseBody, typename RequestType, typename Handle = use_awaitable_t<>>`；
   - 返回类型是 `auto`/`awaitable<...>`（co_await 语义）。
   同时用 `ops_grep(path=src/doodle_lib/core/http_client_core.cpp, pattern=virtual|read_and_write, limit=20)` 佐证：`matchedTotal=0` 说明 .cpp 没有定义/虚化该成员，与头文件一致。

4. **判定期望路径是否成立（硬约束判定）**：
   - 若 `read_and_write` **是模板且非虚**：调用点按 `http_client_ssl` 具体类型静态绑定 → “派生 `mock_http_client_ssl` 并把指针塞进 `http_client_ptr_`”**不会生效**（模板成员不参与多态，指针类型也绑死在 `http_client_ssl`）。这是本工作流最容易踩的坑，必须写进方案的「硬约束」。
   - 若发现它另有虚接口或转发层（如 `http_request.h` 的 sender 抽象），则优先走那条接口注入路径，不要自造模板子类。

5. **核实「模板子类继承 http_stream_base」的可行性**：读 `http_client_core.h` 中 `http_client_ssl` 的类声明与构造函数、以及 `http_stream_base` 的构造函数，逐条检查：
   - `http_client_ssl` 的构造是否把 `ssl::context` 交给基类（形如 `http_stream_base(ssl_stream<tcp_stream>(g_io_context(), in_ctx))`）；继承 `http_stream_base` 的替身类必须用同一 `SocketType`（`ssl_stream<tcp_stream>`），否则指针/类型转换编译不过；
   - `http_stream_base` 的构造函数是否为 `template <typename... Args> explicit http_stream_base(Args&&...)` 这类转发式构造，替身类能否不真正建 socket 而满足构造；
   - `read_and_write` 体内访问了哪些成员（`ctx_`、socket、resolver 等）——**私有成员不可被派生类访问**；若替身类只是“同名模板成员、不参与多态”，就必须自己持有等价状态，不能指望复用父类私有字段。

6. **给出替代路径（按优先级）**：
   - **A. 模板子类替身**：新类继承 `http_stream_base<ssl_stream<tcp_stream>>`，提供与 `http_client_ssl` 同名同签名的 `template <typename ResponseBody, typename RequestType, typename Handle = use_awaitable_t<>> auto read_and_write(...)`，函数体内不建连接，直接把预置字节写进 `response<ResponseBody>` 并 `co_return`；同时补齐客户端编译期需要的全部成员（类型别名、构造参数）。
   - **B. 模板参数/工厂注入**：把客户端的 `http_client_ptr_` 类型参数化（模板类或指针类型别名），测试时用替身类型实例化，生产实例仍是 `http_client_ssl`。
   - **C. 接口注入**：若存在/可加一层虚接口或 sender 抽象，让客户端只依赖接口；这与 `doodle-http-request-sender-abstraction` 的范围相邻，需说明二者关系，不要重复建设。
   明确写“为何不能虚化”：模板成员不能是 `virtual`；给 `http_client_ssl` 加虚转发层会改动所有调用点与真实网络路径，超出测试替身的范围。

7. **说明工厂如何选择模拟/真实客户端**：给出工厂函数签名草案（测试开关/编译期常量/显式传入替身对象之一），并说明选择点落在哪里——测试入口构造客户端时决定 `http_client_ptr_` 的静态类型或其指向对象，生产路径保持原样。不要杜撰仓库里不存在的测试框架宏或配置项。

8. **列出预期改动文件与测试接入点**：按“新增文件 + 需改动文件 + 不改动文件”三类列清单（如新增 `src/test/...` 下的替身头文件、客户端 .h 的参数化、`src/test` 的 `run_<name>_tests()` 入口）。接入点细节与 `doodle-src-test-cpp-entry-hookup` 对齐，本 skill 不重复描述入口注册步骤。

9. **交付格式**：按「一、硬约束 → 二、可行路径（含为何不能虚化）→ 三、工厂选择 → 四、预期改动文件与测试接入点 → 五、验证方法」输出。用户只要方案时，显式写明“本轮不改代码”。

## Pitfalls

- **直接假设可以多态替换**：`read_and_write` 是模板且非虚，调用点静态绑定到 `http_client_ssl`；派生类塞进 `http_client_ptr_` 编译能过与否都无效（模板成员走的是指针上的静态类型）。先读声明再下结论。
- **不看构造函数就承诺“继承 http_stream_base”**：替身的 `SocketType` 必须与 `http_client_ssl` 一致（`ssl_stream<tcp_stream>`），否则指针类型不匹配、赋值编译失败。
- **以为派生类能复用父类私有成员**：`read_and_write` 调用的私有成员对派生类不可见；替身必须自己准备状态与返回数据。
- **只改调用点而不看响应使用方式**：模拟 body 必须满足调用点后续的解析/字段读取（`response.result()`、body 反序列化），否则测试在解析处失败。
- **无 read 工具时臆测代码**：本环境只能用 `ops_inspect_local_file(offset/limit)` 分段精读与 `ops_grep`；grep 必须看 `matchedTotal` / `pageComplete` / `scanComplete` 判断是否需换关键词或扩 `limit`，0 结果不等于不存在，也不等于存在。
- **越界改真实网络路径**：方案的默认约束是“生产路径零改动”，任何触及 `http_client_core` 真实实现的改动都要单独标为风险项并说明影响面。
- **只给结论不给依据**：每条判定都要引用文件与行号/签名原文，方便用户复核。

## Verification

- 方案里的每个“硬约束”都能在 `src/doodle_lib/core/http_client_core.h` 找到对应声明（附行号或签名原文）。
- `ops_grep` 的 `scanComplete=true / pageComplete=true` 可作为“该文件确无对应定义”的证据，输出中注明。
- 替身路径最终给出可编译的类型约束：替身类的基类 `SocketType`、`read_and_write` 的模板参数列表与返回值 `awaitable` 形态与真实类逐字一致。
- 工厂选择点明确到“测试入口构造客户端的那一行”，并说明生产代码无需改动。
- 交付末尾明确写出本轮是否改代码；若未改，后续落地由用户确认后再执行。
