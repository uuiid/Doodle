# Doodle MCP 只读查询接口

## 概述

Doodle 服务端在 `/api/ai/mcp` 提供 MCP 2026-07-28 Streamable HTTP 只读查询端点。实现为无状态：只支持 `POST`，统一返回 `application/json`，不实现 `initialize`、`Mcp-Session-Id`、SSE 流和更早协议版本。

该端点只注册在生产路由中。IIS 现有 `web.config` 的 `^api/(.*)` 规则会把外部请求 `/api/ai/mcp` 转发到后端 `http://localhost:50025/api/ai/mcp`，不需要新增规则。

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

## 只读工具

| 工具 | 说明 | 参数 |
|---|---|---|
| `list_projects` | 当前用户可访问项目摘要 | 无 |
| `get_project_options` | 项目任务状态、任务类型、资产类型、成员 | `project_id` |
| `search_project` | 项目内全文搜索实体 | `project_id`、`query`、`limit`、`offset` |
| `list_tasks` | 项目任务列表与筛选 | `project_id`，可选 `status_id`、`assignee_id`、`department_id`、`task_type_id`、`entity_id`、`limit`、`offset` |
| `get_task_detail` | 任务详情、评论数、预览数、负责人 | `task_id` |
| `list_task_comments` | 任务评论及关联预览摘要 | `task_id`、`limit`、`offset` |
| `list_entities` | 项目实体（镜头、资产、角色等）列表 | `project_id`，可选 `entity_type_id`、`source_id`、`parent_id`、`limit`、`offset` |

所有工具均为只读，结果只包含当前用户有权限访问的数据。列表默认分页，`limit` 最大为 50 或 100；`search_project` 默认 10，其余默认 20。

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

- 请求体上限 1 MiB
- `GET`、`DELETE` 返回 `405`；`OPTIONS` 返回 `204`
- 缺少或错误的 `MCP-Protocol-Version`、`Mcp-Method`、`Mcp-Name` 返回 `400` + JSON-RPC `-32020`
- 不支持的协议版本返回 `400` + `-32022`，`data.supported` 为 `["2026-07-28"]`
- 未知方法返回 `404` + `-32601`
- 未认证返回 `401`，非法 `Origin` 返回 `403`
- 工具执行失败返回带 `resultType: "complete"`、`isError: true` 的结果
