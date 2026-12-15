---
name: doodle-refactor-plan-before-code
description: Produces a read-only, reproducible refactor plan for the Doodle repo when the user wants to lift a file-scope factory (or anonymous helper class) into core_set and virtualize it so a unit test can substitute a fake — e.g. "把 client_factory 提升到 core_set 方便测试替换，先给我方案别改代码" or "出个可测试性改造方案". Reads the target class, core/core_set.h, src/test/test_exe_runner.h and the target test, greps every call site, then writes a call-site table plus constraints and step-by-step changes without editing any source file.
whenToUse: 用户要求为 Doodle 的文件内工厂/匿名类给出"提升到 core_set + 改虚函数 + 测试替换"的可复现重构方案，或要求评估可测试性改造；默认只读，不落地代码。
---

# Doodle 可测试性重构方案（先方案后代码）

用于回答"某个文件内工厂/匿名类怎么提升到 `core_set`、怎么改成虚函数以便测试替换"这类问题。产出物是一份可复跑的**书面方案**，默认本轮**不改任何代码**，除非用户明确要求落地。

适用对象：`src/doodle_lib` 下某个 .cpp 里文件作用域（匿名命名空间 / static）的工厂类或辅助类，被同文件多处调用，用户想让它可被测试替换。

## Steps

1. **确认只读边界。** 用户说"先给我方案 / 别改代码"时，本轮只读：不编辑、不写文件、不跑构建。方案开头和结尾都要明说"本轮不改代码"。若用户同时要求落地，先出方案再等确认。
2. **锁定工作目录与工具。** 用 `ops_inspect_local_file`（分段读取，`offset` + `limit`）与 `ops_grep`（`path` + `pattern`）；该会话里没有 `read` 工具，别假设它存在。文件路径、cwd 以工具返回的 `[cwd: resolvedFrom=...]` 为准。
3. **读目标类定义。** 先读用户点名的工厂/匿名类所在段（例：`src/doodle_lib/http_method/seedance2/task.cpp` 中的 `client_factory`），用 `offset`+`limit` 取到类的完整声明：成员、构造函数、缓存容器、取用方法签名。记下文件总行数以便后续分段。
4. **读 `core/core_set.h`。** 看清现有注册/取用接口（如何 `emplace`/`set`、如何 `get_set()` 取回、类型是 `std::shared_ptr` 还是引用），这决定注入方式是"注册单例"还是"构造时传入接口"。同时留意 `core_set` 的依赖方向，避免让 core 反向依赖 http_method 层。
5. **读测试侧替换机制。** 读 `src/test/test_exe_runner.h`（很短，一次读完），弄清测试目前靠什么机制替换运行器/依赖。以它为参照设计工厂的可替换点，而不是凭空发明注入方式。
6. **定位目标测试。** `ops_grep(pattern="exe_runner_|core_set::get_set", path="src/test")` 找到真实用例（例：`src/test/kitsu_supplement_test.cpp`），再按 `offset` 精读替换点前后 50 行，确认测试期望的替换粒度（整个 runner？单个客户端？）。
7. **全仓枚举调用点。** `ops_grep(pattern="<工厂类名>|<工厂造对象的函数名>", path="src")`（例：`client_factory|make_inference_client`）。**不要**因为"看起来只有一个调用点"就提前设计接口。
8. **处理 grep 分页与扫描缺口。** 看返回里的 `pageComplete` / `scanComplete` / `skippedFiles` / `skipReasons`：
   - `pageComplete=false` 或提示 `Next: Narrow path ...`：缩小 `path` 或提高 `limit` 后重跑，直到结果完整；
   - `scanComplete=false` 且 `skippedFiles>0`（例：`excluded`、`invalid-encoding`）：在方案里注明这些文件未被扫描，必要时对可疑目录单独补 grep。
9. **逐个调用点读上下文。** 对每个命中行用 `ops_inspect_local_file` 取前后 20-30 行，判断该处是同步/异步、是否跨轮询循环、对象生命周期是"每次请求新建"还是"长驻"。全部读完再写方案，不要只读一处就下结论。
10. **列出隐性约束。** 从第 3、9 步的代码里提取并写进方案：
    - 缓存语义（例：按 `uuid_id_` 缓存客户端实例、TTL 到期重建）——改成"每次取新实例"会丢掉连接复用；
    - 共享状态与可变成员（多线程下是否需要锁、是否被 `async_run` 后台循环长期持有）；
    - 所有权与生命周期（局部对象、`shared_ptr` 捕获到 lambda 里的风险）；
    - 头文件可见性（匿名类提到头文件后，是否会把实现细节暴露给其他 TU）。
11. **给出接口形态结论。** 基于第 9-10 步，明确选一种并说明理由：
    - 工厂接口类（纯虚 `make_xxx()`）注册进 `core_set`，真实实现与测试假实现各一份；
    - 或把工厂改成带虚函数的基类，测试侧继承覆盖；
    - 或仅在测试入口替换（不改生产签名）。
    同时说明 `core_set` 的注册时机（启动时在哪个入口注册、测试里在哪里覆盖）以及未注册时的默认行为。
12. **写成分步改造清单。** 每步给出：改哪个文件、加/改哪个符号、旧调用点怎样替换、对应测试如何调整、该步能否独立编译与跑通。保持最小改动顺序：先抽接口 → 再迁实现 → 再注册默认实现 → 最后逐个替换调用点 → 补测试假实现。
13. **输出结构化方案。** 固定包含：
    - 一、现状与调用点表：`| 位置（文件:行） | 场景 | 生命周期 |`，位置用可点击的 `文件#L行号` 链接；
    - 二、关键约束：缓存 TTL、共享状态、线程/异步、所有权、扫描缺口；
    - 三、分步改造与测试替换方法：编号步骤 + 每步验证方式；
    - 四、风险与回滚：接口变更影响面、是否需要同步改 OpenAPI/调用方；
    - 结尾一行：本轮不改代码，确认后按第 N 步落地。
14. **标注证据缺口。** 任何没读到的地方（被 `excluded` 的目录、编译产物、未打开的测试）都在方案里写明"未验证"，不要用推断填空。

## Pitfalls

- 默认"只有一个调用点"：实测同类工厂有 3-4 处调用（后台轮询 `async_run`、提交任务、取消任务），生命周期各不相同；只读一处会让接口形态直接错。
- grep 一次就收工：返回里 `matchedObserved` 可能小于真实总数，且可能带 `Next:` 提示，必须补 grep 再用 `offset` 逐个精读。
- 忽略缓存语义：`clients_` 按 studio uuid 缓存客户端，简单改成每次 `get_client()` 都新建会丢连接复用、抬高握手成本；方案里必须写清这是有意的行为变化还是需要保留的缓存层。
- 把匿名类提到头文件后仍留在匿名命名空间：会导致 ODR/链接问题，提出提升时一定要改命名空间与可见性。
- 让 core 依赖 http_method：`core_set.h` 位于 `src/doodle_lib/core`，接口类型应放 core 或独立头文件，由上层注册实现。
- 无视后台线程：`async_run` 里长期运行的循环持有的对象，若换成测试假实现，要说明如何安全停止/替换，避免悬垂引用。
- 顺手改代码：用户要的是方案；在只读会话里编辑文件只会被拒绝，且破坏"先方案后代码"的承诺。

## Verification

- 方案里的每个位置都能在仓库中按 `文件:行号` 找到对应代码（用 `ops_inspect_local_file` 复读一次核对行号）。
- 调用点表覆盖了第 7-8 步 grep 的全部命中，或明确说明哪些命中被排除及原因。
- 第 5-6 步读到的测试文件与替换点在方案中被引用，且替换方法与之不矛盾。
- 方案中所有约束都能指向具体代码行（缓存成员、线程入口），没有凭空发明的接口或参数。
- 结尾明确"本轮不改代码"；工作区没有新增/修改文件（只读会话下 `ops_grep` 应报 `changed=0`）。
