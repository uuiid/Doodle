---
name: dsh-web-plugin-endpoint-hang-diagnosis
description: 只读诊断 DSH Web 中某个插件路由“请求长时间不返回/疑似卡死”的原因——先用带超时的 curl 探测端点状态码与耗时以区分“服务无响应”和“设计上的长轮询”，再经 DSH profile 的 node_modules 定位路由所属插件包并读其 lib 编译产物中的路由注册与 handler 判断是否 long-poll/轮询，再查插件 CHANGELOG/issue 有无已知缺陷，最后输出“客户端调用点 → 路由/channel → 服务端处理函数”的调用链与“是否卡死”的结论，全程不改任何文件。
whenToUse: 当用户给出一个 DSH Web URL（如 http://127.0.0.1:3080/<plugin>/<route>）并说“请求长时间不返回/挂起/卡住/疑似卡死/一直转圈”，要求只读排查原因或确认是不是卡死时使用；不用于修复或重构插件代码、版本兼容审计、修改工具描述或文档定位。
---

# DSH Web 插件路由“疑似卡死”只读诊断

对一个问题端点走“端点实测 → 定位插件包 → 读 handler → 查 changelog → 给调用链结论”的完整只读闭环。

## Scope 与边界

- 只读：不创建/编辑/补丁任何插件或仓库文件，不重启、不重装服务。
- 若用户后续要求修复，先交付诊断结论，再另行确认改动范围。
- 结论中的具体路由判定（长轮询 or 缺陷）由当次证据决定，不要照搬历史案例。

## Steps

1. **记录现象与端点**：记下用户给出的完整 URL、所连端口（如 3080），以及“长时间不返回”的时机（带会话的页面请求、轮询请求等）。

2. **带超时探测端点**（先取证，再读码）：

   ```bash
   curl -sS -m 10 -o /dev/null -w "%{http_code} %{time_total}\n" "http://127.0.0.1:3080/<plugin>/<route>"; echo "exit=$?"
   ```

   判读：
   - 立刻返回 401/403/404（耗时几十毫秒）→ HTTP 服务与端口监听正常，可先排除“整个服务卡死”；未鉴权探测通常拿不到长轮询的真实等待，**不能单凭 401 判定该路由是长轮询**。
   - `exit=28`、无任何输出或耗时接近 `-m` 上限 → 服务级阻塞或该路由真的挂起，必须靠第 5–6 步的 handler 代码区分。

3. **定位 DSH profile 与插件安装位置**：

   ```bash
   printf 'PROFILE=%s\nDIR=%s\nINSTALL=%s\nNODE=%s\n' "$DSH_PROFILE" "$DSH_PROFILE_DIR" "$DSH_INSTALL_DIR" "$DSH_NODE_EXECUTABLE"; echo ---; ls -d "$DSH_PROFILE_DIR"/* 2>/dev/null | head -50
   ```

   `DSH_PROFILE_DIR`（如 `<用户目录>/.dsh/profiles/web`）就是本 profile 的根；第三方插件包在 `$DSH_PROFILE_DIR/node_modules` 下，`$DSH_PROFILE_DIR/plugins` 可能为空。

4. **在 profile 的 node_modules 里按路由段搜插件包**（不要在全局 npm 安装目录里找）：

   ```bash
   cd "$DSH_PROFILE_DIR/node_modules" && ls && echo --- && rg -n --hidden -S "<路由末段>|<路由首段>" . -g '!*.map' --max-count 10 2>/dev/null | head -80
   ```

   路由通常形如 `/<channel>/<method>`，首段常是 Connection RPC 的 channel、末段是方法名，两段都搜。命中的目录即候选插件包；确认包名与版本：

   ```bash
   cd "$DSH_PROFILE_DIR/node_modules/<包目录>" && node -e "const p=require('./package.json'); console.log(p.name, p.version)"
   ```

5. **在插件包内定位路由注册与 handler**：先 `rg -l` 列文件，再只看服务端产物，避免压缩后的 client 噪声：

   ```bash
   rg -l -S "<方法名>" . 2>/dev/null | head -40; echo ---; ls lib
   rg -n -S '<channel>/|routes|register' lib/*.js -g '!client.js' | cut -c1-260 | head -60
   rg -n "changes\s*\(|generation|wait|timeout|watch" lib/<handler>.js | cut -c1-220 | head -80
   ```

   哈希文件名（`command-XXXX.js`、`contract-XXXX.js`、`<name>-XXXX.js`）随版本变化，用 `ls lib` / `rg` 定位而不要猜。读实现时用 `offset`/`limit` 分段读（例如从命中的行号前后各取 100–200 行），不要整文件 `cat` 压缩产物；`lib/types/*.d.ts` 可先看契约类型。

6. **判定长轮询 / 轮询 / 快路径 / 真阻塞**：在 handler 里找决定性证据——是否接收客户端传回的 `generation`/版本号，是否在没有变化时挂起等待状态变更或超时后才返回，是否在循环中反复重发；若是直接读文件/查询后立刻返回，则挂起属于异常。

7. **读客户端调用点拼出调用链**：

   ```bash
   rg -n -S "<方法名>" lib/client.js | cut -c1-300 | head; echo ---
   rg -n -S "<方法名>|watch|setInterval|setTimeout" lib/client.js | sed -n '1,40p' | cut -c1-220
   ```

   再按命中行号分段读客户端循环，确认“客户端 watch 循环带 generation 调用 → channel 分发 → 服务端 handler”。

8. **查已知缺陷**：

   ```bash
   rg -n -i "<方法名>|long.?poll|skills.*change|feedback loop" README.md CHANGELOG.md | cut -c1-300 | head -40
   grep -n "Issue #" CHANGELOG.md | head -10
   ```

   对命中条目，用第 4 步的 `package.json` 版本与 CHANGELOG 版本标题对照，确认该修复/缺陷是否仍影响当前安装版本；不要只凭 CHANGELOG 关键词下结论。

9. **输出结论**（结构固定）：
   - 结论：不是卡死（设计上的长轮询/轮询）／是异常挂起或无响应，并给出理由；
   - 调用链：客户端调用点（`file:line`）→ 路由注册/channel（`file:line`）→ 服务端处理函数（`file:line`）；
   - 插件包名与版本；
   - 探测证据：HTTP 状态码、耗时、curl 退出码；
   - 已知 issue/CHANGELOG 记录（无相关记录则明说未发现）；
   - 只读声明：本次未修改任何文件。

## Pitfalls

- 只在全局安装目录（npm 全局的 `@deepseek-ai/dsh` 及其中 `node_modules`）搜路由会 0 命中，这不代表路由不存在；真正拥有路由的是 profile 目录下的第三方插件包。
- `$DSH_PROFILE_DIR/plugins` 可能为空，不要因此判定没有插件；查 `$DSH_PROFILE_DIR/node_modules`。
- `.map` 文件和压缩版 `client.js` 会命中大量无关行；加 `-g '!*.map'`、先 `rg -l` 列文件，再排除 `client.js` 定位服务端 handler，并用 `-g '!client.js'` 过滤。
- 未鉴权的 401 只证明 HTTP 服务活着，不能单凭它就断言“设计上的长轮询”；长轮询的判断依据必须来自 handler 代码（generation/等待/超时语义）与客户端重发循环。
- 反查端口监听进程（`netstat`、`Get-CimInstance Win32_Process`、`powershell` 等）在受限会话中可能无输出，不要卡在这一步；直接从 `DSH_PROFILE_DIR` 入手更快。
- 命名风格为 `lib/<hash>.js` 的产物文件名会随版本变化，硬编码文件名会失效。
- 不要把 CHANGELOG 里列出的历史缺陷直接当成当前故障：必须与已安装版本对照。
- 全程只读；即使找到疑似第三方插件缺陷，也只报告，不改代码、不重启/重装服务。

## Verification

- 探测命令输出包含状态码与耗时，并按判读规则解释了它（含“为何未观察到长等待”）。
- 已确定具体插件包名与版本（`package.json` 的 name/version）。
- 已定位到 handler 文件并读出关键等待/返回逻辑，引用 `file:line`。
- 调用链三环齐全：客户端调用点、路由/channel、服务端处理函数。
- 已检查 README/CHANGELOG 并说明是否与当前版本相关。
- 最终答案明确回答“是否卡死”，并确认未对任何文件做写操作。
