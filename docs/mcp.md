# Doodle MCP 接口

## 概述

Doodle 服务端在 `/api/ai/mcp` 提供 MCP 2026-07-28 Streamable HTTP 端点，支持数据查询和创建项目。实现为无状态：只支持 `POST`，统一返回 `application/json`，不实现 `initialize`、`Mcp-Session-Id`、SSE 流和更早协议版本。

生产服务和测试服务都在启动时创建同一套工具注册表。生产程序的 `--local` 模式不注册 MCP。IIS 现有 `web.config` 的 `^api/(.*)` 规则会把外部请求 `/api/ai/mcp` 转发到后端 `http://localhost:50025/api/ai/mcp`，不需要新增规则。

## 客户端配置

- URL：`https://<内网域名>/api/ai/mcp`
- 协议版本：`2026-07-28`
- 认证：请求头 `Authorization: Bearer <access_token>`，不接受 cookie 或 URL query 中的 token
- `Content-Type: application/json`
- `Accept: application/json, text/event-stream`

## 请求头

每个 `POST` 请求必须携带以下头，并与请求体一致：

| 请求头 | 说明 |
|---|---|
| `MCP-Protocol-Version` | 固定为 `2026-07-28` |
| `Mcp-Method` | 必须与请求体 `method` 一致 |
| `Mcp-Name` | `tools/call` 时必填，必须与 `params.name` 一致；非 ASCII 值使用 `=?base64?...?=` 编码 |

每个请求的 `params._meta` 必须包含：

- `io.modelcontextprotocol/protocolVersion`：必须为 `2026-07-28`，并与请求头一致
- `io.modelcontextprotocol/clientCapabilities`：JSON 对象，可以为 `{}`
- `io.modelcontextprotocol/clientInfo`：建议携带

## 支持的方法

- `server/discover`
- `tools/list`
- `tools/call`

`server/discover` 和 `tools/list` 的完整结果包含 `ttlMs: 0` 和 `cacheScope: "private"`，不跨用户共享缓存，客户端可立即重新获取。

## 创建项目

`create_project` 仅允许 `admin`、`producer`、`manager` 调用。`name` 必填且不能全为空白；可选字符串 `code`、`description`、`production_type` 默认为空，正整数 `fps` 默认 24，`resolution` 默认 `1920x1080`，宽高均为正整数。项目 UUID 和 `Open` 状态由服务端设置，不接受额外字段。

```json
{"name":"create_project","arguments":{"name":"星河","code":"XH","fps":25,"resolution":"3840x2160"}}
```

成功后 `structuredContent` 返回 `id`、`name`、`code`、`description`、`fps`、`resolution`、`production_type`、`status` 和 `project_status_id`。与 HTTP 创建接口一致，不自动添加项目成员。非管理员需要加入项目后才能通过 `list_projects` 查到它。

这是非幂等的新增操作，重复请求可能创建同名项目。若响应丢失，先核实是否已创建，不要自动重试。

## 只读工具

| 工具 | 说明 | 参数 |
|---|---|---|
| `list_projects` | 分页列出可访问项目，按名称或编号搜索 | 可选 `query`、分页 |
| `get_project_options` | 按需读取项目筛选选项 | `project_id`，可选 `include` |
| `get_current_user` | 当前登录人的 `id`、`name`、`role`、`departments` | 无 |
| `search_person` | 按姓名片段查询项目成员，返回 ID、姓名、角色和启用状态 | `project_id`、`query`，可选分页 |
| `search_project` | 按属性搜索项目实体 | `project_id` 必填；`query`、`name`、`description`、`bian_hao`、`pin_yin_ming_cheng` 至少一项，可选分页 |
| `list_tasks` | 项目任务列表与筛选 | `project_id`，可选 `detail_level`、任务筛选、分页 |
| `list_my_tasks` | 登录人负责的任务摘要，默认未完成 | 可选 `project_id`、`scope`、除 `assignee_id` 外的任务筛选、分页 |
| `list_overdue_tasks` | 项目逾期未完成任务摘要，最早到期在前 | `project_id`，可选任务筛选、分页 |
| `get_project_task_summary` | 按状态、部门或负责人统计可见任务 | `project_id`，可选 `group_by` |
| `get_task_detail` | 任务详情、评论数、预览数、负责人 | `task_id` |
| `list_task_comments` | 任务评论及关联预览摘要，最新在前 | `task_id`，可选分页 |
| `list_recent_comments` | 项目内最近的任务评论，附任务和实体信息，最新在前 | `project_id`，可选分页 |
| `list_entities` | 项目实体（镜头、资产、角色等）列表 | `project_id`，可选 `entity_type_id`、`source_id`、`parent_id`、分页 |
| `get_entity_detail` | 实体详情和关联任务摘要 | `entity_id`，可选分页（只影响 `tasks`） |

管理员可查询全部项目，其他用户只能查询自己加入的项目。外包账号只列出工作室有直接实体授权的所属项目，实体、任务、统计和评论也限于这些授权实体；不开放项目筛选选项、成员搜索和 `search_project`。

### 分页与筛选

- `search_project` 使用独立的非空字符串条件进行 `LIKE` 模糊匹配。`query` 匹配名称或描述，不解析字段前缀；`name`、`description`、`bian_hao`、`pin_yin_ming_cheng` 分别限定名称、描述、资产编号、资产拼音名称。多个条件取交集，按名称、UUID 排序。
- 分页参数为 `limit`、`offset`。`search_project` 默认 10 条、最多 50 条；其余分页工具默认 20 条、最多 100 条。`offset` 默认 0，最大 1,000,000。分页对象含 `items`、`limit`、`offset`、`has_more`，下一页使用 `offset + limit`。`list_projects` 不再默认返回全部项目；`get_entity_detail` 的分页对象在 `tasks` 中。
- `get_project_options.include` 是不重复的字符串数组，可选 `task_statuses`、`task_types`、`asset_types`、`members`、`departments`。省略时返回原前四项，`[]` 只返回 `project_id`。部门来自项目任务类型的关联部门。
- 任务筛选项均为 UUID：`status_id`、`assignee_id`、`department_id`、`task_type_id`、`entity_id`。多个条件同时生效。`list_my_tasks` 由登录身份限定负责人，省略 `project_id` 时跨可见项目查询。
- `list_tasks.detail_level` 默认 `full`，保留原字段和 `assignees` UUID 数组。`summary` 仅返回 `id`、`name`、`project_id`、`entity_id`、`entity_name`、`task_type_name`、`task_status_name`、`priority`、`due_date` 及 `assignees: [{id, name}]`。个人任务、逾期任务、实体关联任务均使用摘要格式。
- `list_my_tasks.scope` 可选 `open`（默认，未完成）、`done`、`all`、`today`、`overdue`。完成以任务状态的 `is_done` 为准。`today` 和 `overdue` 仅匹配有截止日期的未完成任务，按服务器本地自然日计算：今天零点之前为逾期，今天零点至明天零点（不含）为今天到期。
- `get_project_task_summary.group_by` 可选 `status`（默认）、`department`、`assignee`。返回 `project_id`、`group_by`、`total`、`done`、`open` 和 `groups: [{id, name, total, done, open}]`，统计不受分页限制。未设部门或未分配负责人时分组 `id` 为 `null`。同一任务在每名负责人下最多计一次，分组之和可能高于去重后的项目总数。

### 常用查询（`tools/call` 的 `params.name` 和 `params.arguments`）

```json
{"name":"search_project","arguments":{"project_id":"<项目 UUID>","name":"机器人","bian_hao":"A01"}}
```

```json
{"name":"list_my_tasks","arguments":{"scope":"today"}}
```

```json
{"name":"get_project_options","arguments":{"project_id":"<项目 UUID>","include":["task_statuses","departments"]}}
```

```json
{"name":"get_project_task_summary","arguments":{"project_id":"<项目 UUID>","group_by":"assignee"}}
```

发送时仍需补齐 `params._meta`、JSON-RPC 外层和请求头，`Mcp-Name` 与 `params.name` 一致。

## 示例

发现服务：

```bash
curl -X POST "https://<内网域名>/api/ai/mcp" \
  -H "Authorization: Bearer <access_token>" \
  -H "Content-Type: application/json" \
  -H "Accept: application/json, text/event-stream" \
  -H "MCP-Protocol-Version: 2026-07-28" \
  -H "Mcp-Method: server/discover" \
  -d '{"jsonrpc":"2.0","id":1,"method":"server/discover","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{},"io.modelcontextprotocol/clientInfo":{"name":"curl","version":"1.0"}}}}'
```

列出工具：

```bash
curl -X POST "https://<内网域名>/api/ai/mcp" \
  -H "Authorization: Bearer <access_token>" \
  -H "Content-Type: application/json" \
  -H "Accept: application/json, text/event-stream" \
  -H "MCP-Protocol-Version: 2026-07-28" \
  -H "Mcp-Method: tools/list" \
  -d '{"jsonrpc":"2.0","id":2,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}}'
```

调用工具：

```bash
curl -X POST "https://<内网域名>/api/ai/mcp" \
  -H "Authorization: Bearer <access_token>" \
  -H "Content-Type: application/json" \
  -H "Accept: application/json, text/event-stream" \
  -H "MCP-Protocol-Version: 2026-07-28" \
  -H "Mcp-Method: tools/call" \
  -H "Mcp-Name: list_projects" \
  -d '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"list_projects","arguments":{},"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}}'
```

## 约束与错误

- MCP 不另设请求体大小上限，沿用 IIS 和 HTTP 框架限制。JSON 请求体在内存中完整读取和解析。
- `GET`、`DELETE` 返回 `405`；合法 `OPTIONS` 返回 `204`。`POST` 与 `OPTIONS` 使用同一 Origin 校验：允许不带 Origin 的客户端、回环来源和与 `domain_protocol://domain_name` 匹配的站点（非默认端口需包含在域名配置中）。非法来源返回 `403`。
- 仅接受 Bearer 令牌。缺失、无效、过期、人员不存在或冻结返回 `401`；认证期间数据库或服务异常返回 `500` + `-32603`。
- 非 JSON 媒体类型返回 `415`；已认证请求的 JSON 解析失败返回 `400` + `-32700`。
- 请求 `id` 仅接受字符串或整数，显式 `null`、浮点数等非法 ID 和非法 JSON-RPC 结构返回 `400` + `-32600`。无法确定有效 ID 时错误响应不含 `id`；无 ID 的有效通知返回 `202`，无响应体。
- 缺少必填 `_meta` 字段或方法参数格式错误返回 `400` + `-32602`。
- 缺少、重复或与正文不一致的必填 `MCP-Protocol-Version`、`Mcp-Method`、`Mcp-Name` 返回 `400` + `-32020`。先校验请求参数，再检查请求头与正文一致性，最后检查版本是否受支持。
- 不支持的协议版本返回 `400` + `-32022`，`data.supported` 为 `["2026-07-28"]`
- 未知方法返回 `404` + `-32601`
- 协议内部异常返回 `500` + `-32603`；工具业务错误返回 `200` 和带 `resultType: "complete"`、`isError: true` 的结果。
