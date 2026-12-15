# 旧版只读方案：能否用模拟 HTTP 层替换 http_client_ssl

用途：用户还没要到“落地测试”，而是要先判定“派生 mock_http_client_ssl / 模板子类继承 http_stream_base / 工厂按场景选择”在当前代码形态下哪条路径可行，并产出「硬约束 + 生效路径 + 工厂选择 + 预期改动文件与测试接入点」。此流程**不改代码**，结论以文件与行号/签名原文为据。

证据出处：`src/doodle_lib/core/http_client_core.h`、`src/doodle_lib/core/http_client_core.cpp`、`src/doodle_lib/http_client/seedance2_client.cpp`。

## 步骤

1. 确认 `pwd` 为 `E:\\Doodle`，列出 `src/doodle_lib/http_client/` 下的 `*_client.h/.cpp`，确认目标类与基类 `ai_client_base`。
2. `ops_inspect_local_file` 分段读目标客户端里 `http_client_ptr_->read_and_write(...)` 的每个调用点，记录：模板实参顺序（`RequestType` / `ResponseBody` / `Handle`）、`response<ResponseBody>` 的具体类型、是否 `boost::asio::use_awaitable` 或自定义 Handle、错误处理方式（`beast::error_code`、`response.result()`、body 解析）。
3. 读 `http_client_core.h` 中 `read_and_write` 的声明，判断：是否 `virtual`；是否 `template <typename ResponseBody, typename RequestType, typename Handle = use_awaitable_t<>>`；返回类型是 `auto` 还是 `awaitable<...>`。用 `ops_grep(path=..., pattern=virtual|read_and_write)` 佐证，`matchedTotal=0` 才说明该文件无定义。
4. 判定：`read_and_write` 是模板且非虚 → 调用点按 `http_client_ssl` 具体类型静态绑定，派生 `mock_http_client_ssl` 塞进 `http_client_ptr_` **不生效**；若存在虚接口或 sender 转发层（见 `doodle-http-request-sender-abstraction`），优先走该接口注入，不要自造模板子类。
5. 核实“模板子类继承 `http_stream_base`”：替身的 `SocketType` 必须与 `http_client_ssl` 一致（`ssl_stream<tcp_stream>`）；`http_stream_base` 构造是否转发式、能否不真正建 socket；`read_and_write` 用到的私有成员对派生类不可见，替身需自备状态。
6. 替代路径按优先级：A. 模板子类替身（新类提供同名同签名 `read_and_write`，直接写入 `response<ResponseBody>` 并 `co_return`）；B. 模板参数/工厂注入（`http_client_ptr_` 类型参数化）；C. 接口注入（与 sender 抽象 scope 相邻，说明关系、不重复建设）。明确写“为何不能虚化”：模板成员不能是 `virtual`，给 `http_client_ssl` 加虚转发层会改动所有调用点与真实网络路径。
7. 说明工厂如何在模拟/真实之间选择，给出签名草案与选择点位置；不要杜撰不存在的测试框架宏或配置项。
8. 列出“新增文件 / 需改动文件 / 不改动文件”，测试接入点细节与 `doodle-src-test-cpp-entry-hookup` 对齐。
9. 交付格式：一、硬约束 → 二、可行路径（含为何不能虚化）→ 三、工厂选择 → 四、预期改动文件与测试接入点 → 五、验证方法；用户只要方案时显式写“本轮不改代码”。

## 典型坑

- 直接假设可以多态替换：先读声明再下结论。
- 不看构造函数就承诺“继承 http_stream_base”：`SocketType` 不一致会编译失败。
- 以为派生类能复用父类私有成员。
- 只改调用点不看响应使用方式：模拟 body 必须满足后续 `result()` 与反序列化，否则测试在解析处失败。
- 无 read 工具时臆测代码：只能用 `ops_inspect_local_file(offset/limit)` 与 `ops_grep`，grep 0 结果需结合 `matchedTotal` / `pageComplete` / `scanComplete` 判断。
- 越界改真实网络路径：默认“生产路径零改动”，任何触及 `http_client_core` 真实实现的改动单列为风险项。

## 验证

- 每个“硬约束”都能在 `http_client_core.h` 找到对应声明（附行号或签名原文）。
- 替身路径给出可编译的类型约束：基类 `SocketType`、`read_and_write` 模板参数列表与返回 `awaitable` 形态与真实类逐字一致。
- 工厂选择点落到“测试入口构造客户端的那一行”，并说明生产代码无需改动。
- 交付末尾明确本轮是否改代码。
