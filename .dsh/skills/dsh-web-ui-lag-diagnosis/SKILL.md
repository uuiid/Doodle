---
name: dsh-web-ui-lag-diagnosis
description: 只读诊断 DSH Web GUI 中本地 profile 插件（对话框/面板）打开卡顿——先用带超时的 curl 探测本机 Web 端点区分服务无响应/响应慢，再在 profile 的 node_modules 定位插件包并读编译产物 lib/client.js 的对话框组件与注入样式，量化样式字节数、:has() 选择器数、backdrop-filter 与面板打开时并发 RPC，核对宿主主题 token 值与共存换肤/皮肤插件的合成开销及低功耗开关，最后以行号证据给出「后端刷新 vs 前端渲染合成」归因与不改文件的缓解选项。当用户说「DSH Web 打开某个面板/对话框很卡」「插件界面打开慢」「打开工作区管理明显卡顿」并希望只读排查原因时使用。
whenToUse: 触发语包括「DSH Web GUI 某插件面板/对话框打开卡顿」「是后端路由慢还是浏览器渲染慢」「只读诊断不改文件」「profile 里的本地插件 lib/client.js 样式太重」；不适用于插件路由长时间不返回/长轮询（用 dsh-web-plugin-endpoint-hang-diagnosis）或插件与目标 DSH 版本兼容性审计（用 dsh-plugin-version-compat-audit）。
---

# DSH Web GUI 本地插件面板打开卡顿的只读诊断

全程**只读**：不修改插件或 profile 任何文件，不安装/升级依赖，不执行打包/构建命令。最终产出是一份带行号证据的诊断报告，而非修改。

本机常见路径（按实际环境调整）：
- DSH 宿主安装目录：`C:/Users/TD/AppData/Roaming/npm/node_modules/@deepseek-ai/dsh/`（含 `node_modules/@deepseek-ai/*` 宿主包）
- profile 目录：`C:/Users/TD/.dsh/profiles/web/`（`package.json`、`cordis.patch.yml`、`node_modules/`）
- 本地 Web GUI 端点：`http://127.0.0.1:3080/`

## Steps

1. **确认端点存活并测量响应（区分「服务无响应」与「响应慢」）**
   ```sh
   netstat -ano | grep -E ':3080\s' | head -5
   curl -sS -m 5 -o /dev/null -w '%{http_code} %{time_total}\n' "http://127.0.0.1:3080/"
   curl -sS -m 5 -i "http://127.0.0.1:3080/" | head -20
   ```
   - `-m 5` 强制超时，记录状态码与耗时；重复 2–3 次。
   - **401 Unauthorized 表示服务在线、只是需要认证**（附带 CSP/accept-ch 等响应头），不是服务不可用；据此把归因指向浏览器端或插件 RPC，而不是宿主进程卡死。
   - 注意端口：证据中此处监听的 PID 曾与预期不符，若 3080 无监听先确认实际 GUI 端口再继续。

2. **列出 profile 的插件与配置，确定被诊断插件的包名**
   ```sh
   cd "C:/Users/TD/.dsh/profiles/web"
   node -e "const p=require('./package.json'); console.log(p.dsh && p.dsh.profile && p.dsh.profile.bundles)"
   grep -n -i "皮肤\|skin\|theme\|workspace" cordis.patch.yml | head -30
   rg -l -S "<面板/对话框的中文标题，如 工作区管理>" node_modules 2>/dev/null | head -20
   ```
   - 从用户描述的界面文案反查包含它的包（例如 `@dsh-electron/dsh-plugin-multi-root-workspace`），必要时用 `rg -n -S "<标题>"` 读面板字典确认行号。
   - 同时记录共存的主题/换肤/皮肤类包（如 `dsh-dream-skin`、`@linxin666/dsh-client-ui-skin-center`、`web-ui-skin-center`），后面第 7 步要用。

3. **读插件包编译产物，定位对话框组件、刷新函数与注入样式**
   ```sh
   cd "<profile>/node_modules/<插件包>"
   wc -l lib/client.js
   rg -n "panel\.title|<对话框文案>|refresh\(|refreshRemotes\(|const STYLES" lib/client.js | cut -c1-200 | head -40
   sed -n '<a>,<b>p' lib/client.js   # 用 sed -n 读组件、STYLES 段，保留下边界行号
   ```
   - 用 `sed -n '起,止p'` 逐段读取对话框组件与 `STYLES = \`` 模板串，记下每条结论对应的**确切行号**（后面的报告要引用）。
   - 在面板打开路径上找 `refresh()` / `refreshRemotes()` 等入口，看每次打开会发哪些请求（例如 `POST /<插件名>/list`、`POST /<插件名>/remotes`），并记下行号区间。

4. **量化前端渲染/样式开销**
   ```sh
   cd "<profile>/node_modules/<插件包>"
   wc -l lib/client.js
   sed -n '<STYLES 起>,<STYLES 止>p' lib/client.js | wc -c        # 注入样式字节数
   rg -o ":has\(" lib/client.js | wc -l                          # :has() 选择器数量
   rg -n ":has\(" lib/client.js | cut -c1-180 | head -50          # 逐条列出行号
   rg -n -S "backdrop-filter" lib/client.js | wc -l
   rg -n -S "filter:|opacity:|will-change|contain:" lib/client.js | cut -c1-200 | head -60
   ```
   - 把主观「卡顿」落成可复现指标：样式字节数（证据中约 106 KB、39 个 `:has(`、多处 backdrop-filter/filter/opacity）、`backdrop-filter: var(--dsw-mask-blur)` 的具体行号。

5. **统计面板打开时的并发 RPC 与后端实际工作**
   - 在上一步的 `refresh()`/`refreshRemotes()` 行号区间内确认每打开一次对话框触发的 RPC 数量与路由名；同时检查是否存在重复调用、无防抖刷新。
   - 到服务端侧（插件 `lib/*.js` 非 client 产物）读对应 handler：例如 `rootsViewOf()` → `registry.refresh(primaryRoot)` → `await ensureAuthority()` 等，评估单次 RPC 的后端耗时路径，用 `sed -n` 记录行号。
   - 若报告里同时出现浏览器实测需求，仅做观测（见 Pitfalls 关于 BrowserSkill 的注意点），不为诊断去改代码。

6. **核对宿主主题 token 的真实取值**
   ```sh
   cd "C:/Users/TD/AppData/Roaming/npm/node_modules/@deepseek-ai/dsh"
   rg -n --hidden -S -- "--dsw-mask-blur\s*:" node_modules -g '!*.map' -g '!*.ts' --max-count 20 2>/dev/null | cut -c1-300
   node -e "const p=require('./package.json'); console.log(p.version)"
   ```
   - 证据中宿主主题在 `dsh-client-ui-theme` 的 CSS 里把 `--dsw-mask-blur` 定义为 `none`，即插件里的 `backdrop-filter: var(--dsw-mask-blur)` 在默认主题下不产生模糊——所以真正的大开销往往来自共存换肤插件另行定义的模糊/磨砂，需在第 7 步继续查证，不要只看插件自己那行就下结论。

7. **检查共存皮肤/主题插件的合成放大效应与低功耗开关**
   ```sh
   cd "<profile>/node_modules"
   rg -n -S "mask-blur|dsw-mask|backdrop-filter" <皮肤包>/lib/client.js | cut -c1-260 | head -60
   node -e "const s=require('fs').readFileSync('<皮肤包>/lib/client.js','utf8'); console.log('backdrop-filter', [...s.matchAll(/backdrop-filter/g)].length)"
   sed -n '<模糊规则段起>,<止>p' <皮肤包>/lib/client.js
   rg -n -i "性能|performance|low.?power|低功耗|模糊" <皮肤包>/README.md | head -20
   ```
   - 统计皮肤包的 `backdrop-filter` 规则数量并读其选择器（证据中 `dsh-dream-skin` 有 45 处 `backdrop-filter`，且并不引用 `--dsw-mask-blur`，是独立定义的磨砂层）。
   - 在其 README/配置中确认性能相关说明与**低功耗/关闭模糊开关**的名称与位置（证据中 README 明确「每一块磨砂面都是一次离屏合成」，并建议用 `npm run compositor:audit` 逐处审计——该脚本在仓库而非 npm 包内，只能作为说明引用，不在本机执行）。
   - 检查该开关当前是否默认开启/关闭（读 `cordis.patch.yml` 中该插件的配置段与 `lib/client.js` 中的默认值）。

8. **归因并写报告（不改文件的缓解选项）**
   报告结构：
   - 先给结论：问题主要来自**浏览器端合成/渲染开销**还是**后端刷新耗时**，或两者叠加；是否被共存皮肤插件放大。
   - 打开「<面板名>」时实际发生什么：并发 RPC 清单 + 行号；后端 handler 调用链 + 行号；注入样式体量 + `:has()`/`backdrop-filter` 计数 + 行号；宿主 `--dsw-mask-blur` 定义行号；皮肤插件放大证据行号。
   - 明确声明：本次排查**未修改任何文件**。
   - 缓解选项（只描述、不执行）：减少/关闭皮肤插件的模糊或启用其低功耗开关；避免叠加多个换肤/皮肤插件；减少同时打开的面板/窗口；反馈给插件作者优化样式选择器与打开即并发 RPC 等。
   - 报告中引用文件路径用绝对路径并带行号（`path#L起-L止`）。

## Pitfalls

- **凭据文件绝不回显 secret**：本机 `C:/Users/TD/.dsh/remote-web-ui-registry/*.json` 含 `secret` 字段（证据中曾直接 `cat` 出明文值，属违规）。需要引用时只列字段名或用脚本遮蔽，例如 `node -e "for (const f of ['web.json','desktop.json']) { const j=require(process.env.HOME+'/.dsh/remote-web-ui-registry/'+f); console.log(f, Object.keys(j), j.secret ? '<redacted>' : '') }"`；不要整文件 `cat`。
- **不要把 401 当成服务不可用**：`/` 返回 401 + `cache-control: no-store`、CSP 头表示宿主正常运行、只是浏览器已带凭据而 curl 没有；继续查前端与插件。
- **不要把插件里的一句 `backdrop-filter: var(--dsw-mask-blur)` 当成确实在模糊**：必须回宿主核对 token 取值，并检查皮肤插件是否另外定义了模糊层；忽略共存皮肤会严重低估合成开销。
- **不执行会写盘的命令**：`npm install`、`npm run build`、任何编辑器写文件都禁止；皮肤包的 `compositor:audit` 只引用不执行。
- **找行号要准**：用 `sed -n` 读固定区间后报告里写具体行号区间，别引用被 `cut`/`head` 截断的模糊印象；`rg -o | wc -l` 计数与 `rg -n` 列行号要成对给出。
- **BrowserSkill 仅作可选观测**：`bsk_session(action='open')` 不接受 `agent_name` 参数（会报 `invalid_params`），去掉即可；观测后务必 `bsk_session stop`，否则后续 `bsk_tabs` 可能因会话已停报 `not_found`。诊断结论不需要浏览器也能成立，优先用静态代码证据。
- **不要用 `curl | node -e JSON.parse` 抓 GitHub issue**：响应被截断/限流时会抛 `Unexpected end of JSON input`；需要外部 issue 参考时改用 `web_fetch`（该证据中即如此成功）。
- 与相邻技能分工：本技能针对**浏览器端渲染/合成 + 打开即并发的宿主 RPC**；插件路由长时间不返回/长轮询用 `dsh-web-plugin-endpoint-hang-diagnosis`；插件版本兼容性审计用 `dsh-plugin-version-compat-audit`。

## Verification

- [ ] 探测了本机 Web 端点并记录了状态码与耗时；明确把 401 判读为「服务在线、需认证」。
- [ ] 在 profile 的 `node_modules` 中定位到插件包，报告引用了 `lib/client.js` 的具体行号（组件/STYLES/refresh/RPC 路由）。
- [ ] 给出量化指标：注入样式字节数、`:has(` 数量、`backdrop-filter` 数量、面板打开时并发 RPC 数。
- [ ] 核对了宿主 `--dsw-mask-blur` 定义值与共存的皮肤/换肤插件（如 `dsh-dream-skin`）的模糊规则和低功耗开关。
- [ ] 结论区分了「后端刷新 vs 前端渲染合成」并注明放大因素，附不改文件的缓解选项。
- [ ] 全程只读：未修改插件或 profile 文件、未安装/升级依赖、未执行打包命令。
- [ ] 报告中不含 `remote-web-ui-registry` 等文件里的 secret 明文。
