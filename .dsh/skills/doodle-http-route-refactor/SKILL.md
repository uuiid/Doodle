---
name: doodle-http-route-refactor
description: Restructures existing Doodle HTTP route handlers under src/doodle_lib/http_method without adding a new URL — splits a class that registers several URLs into one subclass per URL (DOODLE_HTTP_FUN_C(New, Parent) + explicit forwarding constructor + one DOODLE_HTTP_ROUTE each + the same OVERRIDE list), merges several same-domain handler headers into one and deletes the old one (sync local/CMakeLists.txt, every .cpp include and the kitsu.cpp registration chain), replaces a singleton or a standalone class with a member declared in the header and defined in the route .cpp, shares per-route state through a constructor-injected shared_ptr created in kitsu.cpp before reg_c, and strips unneeded thread_pool/co_spawn wrappers back to a direct synchronous call. Use when asked to 拆子类 / 每个 URL 一个处理器类 / 同一个类注册两个 URL / 这两个文件内容合并 / 不要分为两个 / 不要使用单例 / 直接把类放进路由 .cpp / 不需要异步直接同步 / 去掉 thread_pool.
whenToUse: 用户要求改变已有路由类的结构（拆分、合并、搬移、去单例、去异步壳、共享状态改为构造注入），而不是新增一条 URL。新增或补全路由见 doodle-http-route-add。注意这里的每条改动都可能改变运行期行为，动手前先把 approvals 与调用点查全。
version: 1
---

# Doodle HTTP 路由结构重构（拆 / 合并 / 搬移 / 去单例 / 去异步壳）

仓库通用纪律（不写注释 / 不 commit / 默认不测试 / esearch 用法 / edit 前必读 / 收尾报告）见 [doodle-repo-conventions](../doodle-repo-conventions/SKILL.md)。

**这一类改动的风险点与"加路由"不同**：加路由是"能不能编过、能不能通"，重构是"别把已经跑通的路由改坏"。所以每一步都要先确认**改动前它是什么样**，再确认**改动后行为一致**（URL、参数、响应形状、错误码都不许漂）。

## 改动前：先固定现状

1. **列出该域全部路由事实**（本步不改文件）。对每个处理器类记录：`FUN_C`/`JWT_FUN`/`SIGNED_FUN` 名（决定类名）、`DOODLE_HTTP_ROUTE` 的 URL 原文与全部成员指针参数、`FUN_OVERRIDE` 的方法列表、构造函数签名、在 `kitsu.cpp` 的 `reg_c` 实参。这张表是重构后逐条核对的基准。

   ```text
   esearch(pattern=DOODLE_HTTP_ROUTE, path=E:\Doodle\src\doodle_lib\http_method\local, content=true, maxResults=200)
   ```

2. **查全部引用点**（合并/删除/搬移类改动必须先做，否则第一次编译就是一堆缺 include）：

   ```text
   esearch(pattern=<旧头文件名>, path=E:\Doodle\src, content=true, maxResults=100)
   ```

   命中应覆盖：`kitsu.cpp` 的 include 与注册链、每个实现 `.cpp` 的 `#include`、`local/CMakeLists.txt` 的 `PUBLIC` 列表、以及可能存在的 `doodle_lib_fwd.h` 或测试里的游离 include。

3. **用户点名禁止的文件绝对不碰**（见基座技能 §1）。重构最容易的越界就是"顺手把这个文件也整理了"。

## A. 一个类注册多条 URL → 拆成每 URL 一个子类

触发：「拆子类」「每个 URL 一个处理器类」「同一个类注册两个 URL」。

前提：该类已经是 `DOODLE_HTTP_FUN_C` + `DOODLE_HTTP_ROUTE` 的形态。如果它还是 `.reg_t<C>("/a")` + `.reg_t<C>("/b")` 的旧写法，**先停下来向用户确认**是否要一并切到 `reg_c` + 宏——本技能不做那一步转换（仓库里没有对应的独立技能），不要自己发明迁移流程。

做法：在头文件里新增子类，每个 URL 一个：

```cpp
DOODLE_HTTP_FUN_C(NewName, ParentClass)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/.../one")
explicit NewName(<与父类一致的参数>) : base_type(<转发>) {}
DOODLE_HTTP_FUN_END()
```

- 构造函数 `explicit` 转发同一组参数给 `base_type(...)`；派生自派生是允许的。
- 恰好一条 `DOODLE_HTTP_ROUTE`，`OVERRIDE` 列表与父类一致。
- **URL 在 `DOODLE_HTTP_ROUTE` 宏里，不在注册表里**——不要把改动规划成"改 reg_c 的路径"。
- 子类如果只是继承父类的 `IMPLEMENT`，不需要新写实现。
- `kitsu.cpp` 里对应地改成 `.reg_c<子类>()` 若干条，父类若没人用了就删掉。

## B. 同域多个头文件合并成一个

触发：「这两个文件内容合并」「都是关于同一件事的，不要分为两个」。

合并后的头（如 `src/doodle_lib/http_method/local/face_capture.h`）成为该域唯一声明点。把**全部内容**搬过去：共享状态类（`face_capture_session_holder` 及其 `session()` / `reset()`）、它需要的 forward 声明、各处理器类（保持原顺序）、以及这些内容拉进来的头（`<string>`、`<doodle_lib/core/face_capture/face_capture_types.h>` …）。

**每个 handler 的宏块、`DOODLE_HTTP_ROUTE` 路径与成员指针参数要逐字节保持原样**——合并不许重排、不许重编号、不许改路由。

然后一次性关掉全部落点：

1. 删旧头：`Remove-Item -LiteralPath '<path>' -Force`，再 `Test-Path` 确认是 `False`。
2. 从 `src/doodle_lib/http_method/local/CMakeLists.txt` 的 `PUBLIC` 块删掉那一行。
3. 重跑第 2 步的 `esearch`，修**每一处** `#include`：`#include "face_capture_recording.h"` → `#include "face_capture.h"`，若该文件已经 include 了存活者就删掉重复行。
4. 改 `kitsu.cpp`：它的 `#include <doodle_lib/http_method/local/...>` 行**和** `create_kitsu_local_route` 里的 `make_shared` / `reg_c` 注册链。
5. 编译。若报错，诊断通常指向还在 include 已删头的文件——修它，不要把旧头恢复回来。

## C. 去掉单例 / 把独立类搬进路由 .cpp

触发：「不要使用单例」「直接把类放进路由 .cpp」。

1. 删掉 `static ... instance()` / `make()` 工厂，改成显式构造函数。
2. 用 `esearch`/`grep` 修**每一个**调用点（第 2 步已列出）。
3. 持有它的路由（如 `face_capture_stream`）只留 `std::shared_ptr<ws_stream_runner> runner_`，在头里用 forward 声明 `class ws_stream_runner;`。
4. 把 `ws_stream_runner` 直接定义在 `src/doodle_lib/http_method/local/*.cpp` 的 `doodle::http::local` 命名空间里——**不要放进 `namespace { ... }`**，那会给它内部链接，头里的 `shared_ptr<ws_stream_runner>` 成员就没法用。
5. 从 `src/doodle_lib/core/CMakeLists.txt` 移除旧的 `.h`/`.cpp` 并删除文件。
6. 连接时构造（`std::make_shared<ws_stream_runner>(std::move(in_stream), in_handle->logger_, ...)`）、断开时销毁，保持"没有连接就没有采集"的契约。

（普通文件级 helper 函数**仍应**放在匿名命名空间里——这条区分只针对需要出现在头文件类型里的类。）

## D. 跨路由实例共享状态（选中的设备、当前会话 …）

路由类会被 `clone()` 复制，**普通值成员不会被共享**。

1. 在 handler 旁边建一个小类（`face_capture_selected_device`、`face_capture_session_holder`），作为 `std::shared_ptr` 成员挂在各路由类上。
2. 路由类**不要**有自己构造状态的默认构造函数：

   ```cpp
   explicit face_capture_devices(
       std::shared_ptr<face_capture_selected_device> in_selected,
       std::shared_ptr<face_capture_session_holder> in_holder
   ) : base_type(), selected_(std::move(in_selected)), holder_(std::move(in_holder)) {}
   ```

   每个消费方（`face_capture_stream`、`face_capture_recordings`、`face_capture_recording`、`face_capture_recording_stop`）用同一组参数。
3. `create_kitsu_local_route()` 里**在注册链之前**创建一次，再传给每个 handler：

   ```cpp
   auto l_face_capture_selected = std::make_shared<local::face_capture_selected_device>();
   auto l_face_capture_holder   = std::make_shared<local::face_capture_session_holder>();
   ```

   `.reg_c<local::face_capture_devices>(l_face_capture_selected, l_face_capture_holder).reg_c<local::face_capture_stream>(...)`
4. `reg_c(get_function<...>()->member)` 在"前一个 handler 已持有该状态、没有别的东西要创建"时仍可用；但用户说「注册时直接先创建这两个类然后再传」时，就在 route builder 里创建并传入，不要回手去 `get_function`。
5. 状态不要塞进 `doodle_core`，用户没要求就不要新加单例。

## E. 去掉 async 外壳，改同步调用

触发：「不需要，就直接同步」「我们的 http 服务器本身是多线程的」。

1. 删掉 helper 池（`boost::asio::thread_pool{1}`）、`co_spawn` / `use_awaitable` 包装和那个 helper 本身，留一个普通函数：

   ```cpp
   std::vector<face_capture::camera_info> enumerate_devices() { return face_capture::capture_session::list_devices(); }
   ```

2. **逐个**修调用点：`co_await enumerate_devices()` → `enumerate_devices()`，`for (auto&& x : co_await ...)` → 直接循环。漏一个就是编译错误，或者悄悄地还在异步路径上。
3. 编译通过后删掉变成死代码的 asio include（`<boost/asio/awaitable.hpp>`、`co_spawn.hpp`、`thread_pool.hpp`、`use_awaitable.hpp>`）。
4. `device_pool()` 这类残留机器必须一起删——留着能编过，但会留一个永远不会被用到的 `thread_pool`。

> 背景：Doodle 的 HTTP 服务器本身是多线程的，一个请求阻塞不会阻塞其他请求，所以 handler 里可以直接做阻塞调用。这是用户的明确偏好，不要反向"优化"回去。

## F. 收尾

1. 按改动前的现状表逐条核对：URL 原文、占位符参数、`OVERRIDE` 方法列表、注册实参——**行为必须一致**。
2. `cmake_build{preset: "debug_doodle"}` 返回 `ok`；第二次返回 `ninja: no work to do` 说明没有漏编的东西。
3. 报告按基座技能 §8 三段写，额外说明"哪些既有 URL / 错误码被刻意保持不变"。

## Pitfalls

- **拆子类时没删父类**：父类还挂在 `reg_c` 上就会多出一个可访问的重复路由。
- **合并头文件后忘了 `kitsu.cpp` 的 include**：删了 `face_capture_recording.h`、`kitsu.cpp` 还在 `#include` 它 → 首次编译 exit 2、3 个错误。第 2 步的 esearch 必须包含 `kitsu.cpp`。
- **合并时"顺手"重排或重编号路由**：合并只搬不改。任何 URL 或参数变化都超出合并范围。
- **把类定义进匿名命名空间**：`class ws_stream_runner` 放在 `namespace { }` 里获得内部链接，头里声明的 `shared_ptr` 成员用不了它。类不进匿名空间，普通 helper 函数才进。
- **handler 自己 make_shared 状态**：`selected_(std::make_shared<...>())` 写在默认构造里，用户会直接否决（「直接构造函数传入参数，而不是在这个类中初始化」）。创建权在 route builder。
- **只改了 `reg_c` 没删旧默认构造**：编译 exit 2，报错落在还留着旧无参构造的 handler 上。同一轮里把 `reg_c` 和旧构造函数一起改。
- **去异步只改了函数本身**：第一遍只重写了 `enumerate_devices()`，另一个 `co_await enumerate_devices()` 调用点和四个 asio include 留了下来。改完 grep 符号，一次清完。
- **值成员当共享状态**：路由实例被 `clone()` 复制，普通成员各一份，出现"两个不同的选中值"。
- **新子类瞎编构造参数**：参数必须与 `reg_c` 的实参一一对应，否则编不过。
- **以为 URL 在注册表里**：`reg_t`/`reg_c` 只表达用哪个类，路径在类体的 `DOODLE_HTTP_ROUTE`。

## Verification

- 拆分类：每个新子类一条 `DOODLE_HTTP_ROUTE`、一套与父类相同的 `OVERRIDE`、`explicit` 转发构造；`kitsu.cpp` 里每个子类恰好一条 `reg_c`，没人用的父类已移除；URL 与拆分前逐字一致。
- 合并类：旧头 `Test-Path` 为 `False`；该域全部 handler 与共享状态类都在存活头里，宏块与路由路径未变；`local/CMakeLists.txt` 不再列旧头；`esearch pattern=<旧头名>` 只剩存活头一条（没有任何 include 残留，含 `kitsu.cpp`）。
- 去单例：`instance()` / `make()` 已不存在；显式构造是唯一创建入口；被搬的类在 route `.cpp` 的真实命名空间（非匿名）里定义、在头里 forward 声明；旧 `.h/.cpp` 已从 `core/CMakeLists.txt` 移除并删除。
- 共享状态：没有任何 handler 自己 `make_shared` 状态；每个都通过 `explicit` 构造接收 `shared_ptr`；`kitsu.cpp` 里每个共享对象只创建一次并把同一组指针传给每条 `reg_c`。
- 去异步：在改动文件里 grep 不到 `thread_pool`、`co_spawn`、`use_awaitable`、`co_await <helper>(`；所有调用点都是直接调用。
- `cmake_build{preset: "debug_doodle"}` 返回 `ok` / exit 0 无 diagnostics；没跑测试、没 commit。
