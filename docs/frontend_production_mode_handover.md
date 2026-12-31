# 前端交接：实体分类与制作方式（production_mode）

基准：`83c5accd25cbecd1c387c74607f215ea9047f36a` 之后至 `897fe94b34f81b6e66b5871f09be155b20952020` 的改动。

## 1. 结论

实体现在拆成两个正交维度：

| 维度 | 存放位置 | 取值 |
| --- | --- | --- |
| 实体类别 | `asset_type.entity_category` | `shot` / `episode` / `asset` |
| 制作方式 | `entity.production_mode` | `manual` / `half_ai` / `ai` |

前端设置 AI / 半AI / 全手工时，操作的是实体上的 `production_mode` 字段，不再通过 `entity_type_id` 区分。

字段映射：

| 业务名称 | 接口值 |
| --- | --- |
| 全手工 | `manual` |
| 半AI | `half_ai` |
| AI | `ai` |

默认值为 `manual`。

## 2. 设置 production_mode 的方式

### 2.1 已有实体：调用实体更新接口

```http
PUT /api/data/entities/{entity_id}
Content-Type: application/json
```

请求体只需要传要修改的字段：

```json
{
  "production_mode": "half_ai"
}
```

三个合法值分别是：

```json
{"production_mode": "manual"}
```

```json
{"production_mode": "half_ai"}
```

```json
{"production_mode": "ai"}
```

该接口的实体更新由 `entity::put_property_list()` 驱动，只更新 JSON 中出现的字段；只传 `production_mode` 不会影响名称、类型、父节点等其他字段。

权限说明：

- 只有项目主管、项目经理、制片、管理员这类能通过 `is_project_supervisor()` 的账号才会真正写库。
- 其他角色调用时不会抛权限错误，但更新不会落库，响应仍会回显请求后的实体对象（既有行为）。前端建议：
  - 非主管角色禁用制作方式修改；
  - 或保存后重新 `GET /api/data/entities/{entity_id}` 校验真实值。

### 2.2 新建实体时

#### 普通镜头创建接口

```http
POST /api/data/projects/{project_id}/shots
```

服务端固定写入：

```text
entity_type_id = Shot
production_mode = manual
```

请求体里的 `production_mode` 当前不会被读取。因此：

- 新建全手工镜头：按原流程调用即可。
- 新建 AI / 半AI 镜头：先创建，再调用 `PUT /api/data/entities/{shot_id}` 设置 `ai` 或 `half_ai`。

注意：该创建接口按名称查找已有镜头时只匹配 `production_mode = manual`；如果同名手工镜头已存在，它会直接返回已有手工镜头，不会创建一个新的半AI镜头。

#### 普通资产创建接口

```http
POST /api/data/projects/{project_id}/asset-types/{asset_type_id}/assets/new
```

服务端同样固定写入 `production_mode = manual`。需要 AI / 半AI 时，创建后调用 `PUT /api/data/entities/{asset_id}` 修改。

#### AI 生成实体接口

```http
POST /api/seedance2/subproject/{subproject_id}/entity
```

该接口新建实体时会自动写入：

```text
production_mode = ai
```

前端不需要也不应该在这个接口里传 `production_mode`（请求的结构体不读取该字段）。

该接口的分支行为：

- 带 `ai_category_id`：实体类型为 `AI资产`，`production_mode = ai`；
- `ai_episode_id` 且无 `ai_category_id`：实体类型为 `Shot`，挂在对应集数实体下，`production_mode = ai`；
- 既无 `ai_category_id` 也无 `ai_episode_id`：实体类型为 `Shot`，`production_mode = ai`。

该接口查找已有实体时同时匹配 `production_mode = ai`；同项目、同父节点下已有的手工同名镜头不会被复用，会创建独立的 AI 镜头。

#### 半AI

当前没有专门创建“半AI”的接口。前端流程是：

1. 按原有接口创建实体（此时为 `manual`）；
2. 调用 `PUT /api/data/entities/{entity_id}`，将 `production_mode` 改为 `half_ai`。

如果同名手工镜头已经存在，普通创建接口会返回已有的手工镜头而不是新建一条，因此“同名手工 + 半AI 并存”的场景不能仅靠“创建后 PUT”完成；需要后端补充创建时可传 `production_mode` 的能力，或前端使用临时名称创建后再改名。

### 2.3 新建集数 / Sequence

`Sequence` 仍是实际集数实体类型，创建后默认 `production_mode = manual`。集数列表接口也会返回 `production_mode`。

## 3. 返回 production_mode 的接口

以下接口的实体或实体投影已包含 `production_mode`：

| 接口 | 说明 |
| --- | --- |
| `GET /api/data/entities/{id}` | 直接返回实体，含 `production_mode` |
| `PUT /api/data/entities/{id}` | 返回更新后的实体，含 `production_mode` |
| `GET /api/data/assets` | 实体列表，含 `production_mode` |
| `GET /api/data/assets/{id}` | 资产详情，含 `production_mode` |
| `GET /api/data/sequences/{id}` | 序列/集数详情，含 `production_mode` |
| `GET/POST /api/data/projects/{id}/sequences` | 返回实体，含 `production_mode` |
| `GET /api/data/shots/{id}` | 镜头详情，含 `production_mode` |
| `GET /api/data/projects/{project_id}/authorization` | 实体投影，含 `production_mode` |
| `GET /api/data/shots/with-tasks` | 镜头任务聚合列表，含 `production_mode` |
| `GET /api/data/sequences/with-tasks` | 集数任务聚合列表，含 `production_mode` |
| `GET /api/data/assets/with-tasks` | 资产任务聚合列表，含 `production_mode` |
| `GET /api/data/user/tasks` | 任务列表，含实体 `production_mode` |
| `GET /api/data/user/done-tasks` | 已完成任务列表，含实体 `production_mode` |
| `GET /api/data/user/tasks-to-check` | 待审核任务列表，含实体 `production_mode` |
| `GET /api/data/tasks/open-tasks` | 开放任务列表，含实体 `production_mode` |
| `GET /api/data/tasks/{id}/full` | 嵌套 `entity` 对象，含 `production_mode` |
| `GET /api/actions/entity/{id}/working-file` | 工作文件项含实体 `production_mode` |
| `POST /api/actions/projects/{id}/entity/working-file-many` | 工作文件项含实体 `production_mode` |
| `GET /api/actions/projects/{project_id}/shots/{id}/working-file` | 工作文件项含实体 `production_mode` |
| `GET /api/actions/projects/{project_id}/sequences/{id}/working-file` | 工作文件项含实体 `production_mode` |

说明：

- `with-tasks` 和任务列表里的 `production_mode` 是扁平字段，键名固定为 `production_mode`。
- 创建镜头、资产、集数的 POST 响应也会返回实体，因此包含 `production_mode`。
- 三个 `with-tasks` 接口均支持 `production_mode` 查询参数，可按单值或多值过滤；`production_mode` 是枚举值 `manual` / `half_ai` / `ai`，重复传参按 OR 过滤，非法值返回 400。
- 通知列表、工时统计、casting、播放列表摘要等接口返回的是摘要字段，未纳入本次 `production_mode` 补齐范围。

### 3.1 with-tasks 制作方式查询参数

```http
GET /api/data/shots/with-tasks?project_id=<uuid>&production_mode=ai
GET /api/data/shots/with-tasks?project_id=<uuid>&production_mode=manual&production_mode=half_ai
```

同样适用于：

- `GET /api/data/assets/with-tasks`
- `GET /api/data/sequences/with-tasks`

规则：

- 不传 `production_mode`：返回全部制作方式。
- 传一个值：只返回该制作方式。
- 重复传多个值：多个值之间为 OR。
- 与 `project_id`、`sequence_id`、`entity_type_id` 等既有条件是 AND。
- 过滤在服务端分页前执行，`offset` / `limit` 以过滤后的结果为准。
- 非法值（或空值）返回 `400 bad_request`，响应体包含未知的 `production_mode`。

## 4. 实体类型与 entity_category 的变化

### 4.1 类型字典变化

实体类型字典仍是 `asset_type`，新增字段 `entity_category`：

```http
GET /api/data/entity-types
GET /api/data/entity-types/{id}
```

返回项示例：

```json
{
  "id": "c8b65ac0-e0b7-4da5-b4d2-9b466be0788e",
  "name": "Shot",
  "short_name": "Shot",
  "description": null,
  "task_types": [],
  "archived": false,
  "entity_category": "shot"
}
```

`/api/data/user/context` 的 `asset_types` 也包含同一个 `entity_category` 字段。

当前内置类型的分类：

| 类型 | entity_category |
| --- | --- |
| Shot | `shot` |
| Sequence | `episode` |
| 角色、场景、道具、特效、AI资产、地编资产、Concept、Edit、Scene | `asset` |

重要变化：

- `Sequence` 就是实际集数类型，`entity_category = episode`；
- `Episode` 类型已删除，原来 690 条空壳 Episode 实体已清除；
- `AI` 类型已改名为 `AI资产`，UUID 不变（`6461808e-5fc6-4182-b99a-44b7855249ed`），分类为 `asset`；
- `半AI` 类型已删除；
- 原 AI / 半AI 镜头已统一迁移为 `Shot` 类型，靠 `production_mode` 区分 `ai` / `half_ai`；
- 全手工镜头保持 `Shot` 类型，`production_mode = manual`。

前端不要再用旧类型 `AI`、`半AI`、`Episode` 作为判断依据，也不要把旧 AI 类型 UUID 当作“AI镜头类型”使用。镜头列表按 `entity_category = shot` 查询，制作方式按 `production_mode` 判断。

### 4.2 管理员维护类型

```http
POST /api/data/entity-types
PUT /api/data/entity-types/{id}
```

请求/响应中包含：

```json
{
  "name": "自定义类型",
  "short_name": "自定义类型",
  "archived": false,
  "entity_category": "asset"
}
```

`entity_category` 可传 `shot` / `episode` / `asset`；不传时新类型默认 `asset`。前端刷新类型列表后应重新建立 `id -> entity_category` 映射，避免使用旧缓存。

## 5. 唯一性与同名实体

数据库唯一约束已改为包含 `production_mode`：

- 有父节点：`(name, project_id, entity_type_id, parent_id, production_mode)`
- 根节点：`(name, project_id, entity_type_id, production_mode)`

因此同项目、同父节点、同类型下可以存在同名但不同 `production_mode` 的镜头，例如：

- `SC001` + `Shot` + `manual`
- `SC001` + `Shot` + `ai`
- `SC001` + `Shot` + `half_ai`

前端注意：

- 不要假设同一序列下镜头名称唯一，列表 key 使用实体 UUID；
- 前端自己做重名校验时，把 `production_mode` 纳入判断；
- 保持旧手工镜头与 AI/半AI 镜头共存时，不要通过“查名称取第一个”的方式选镜头，应使用实体 ID；
- 同名称、同类型、同父节点、同制作方式仍然不能重复创建。

## 6. 联调与上线检查

1. 确认后端数据库已执行升级 50（`PRAGMA user_version = 51`）。否则实体表缺少 `production_mode`、类型表缺少 `entity_category`，接口会失败。
2. 调用 `GET /api/data/entity-types` 确认返回 `entity_category`，且不再出现 `Episode`、`半AI`，原 `AI` 已显示为 `AI资产`。
3. 用项目主管/经理/制片/管理员账号调用 `PUT /api/data/entities/{id}`，分别验证 `manual` / `half_ai` / `ai` 可保存并返回。
4. 重新 `GET /api/data/entities/{id}` 和镜头/资产/集数列表接口，确认 `production_mode` 持久化且有返回。
5. 使用 AI 生成实体接口创建一条实体，确认其 `production_mode` 自动为 `ai`。
6. 验证同序列下手工同名镜头与 AI 同名镜头可并存，列表用 UUID 区分。

## 7. 提交记录摘要（83c5accd 之后）

| 提交 | 内容 |
| --- | --- |
| `7bd8ad4` | 复制数据库脚本增加 `-Upgrade` 开关并更新任务选项 |
| `796ddd7` | AGENTS 协作说明调整 |
| `2b94344` | `asset_type.entity_category`、`entity.production_mode`、唯一索引重建、数据库升级 50、AI/半AI/Episode 数据归一化、with-tasks 等接口适配 |
| `897fe94` | 任务列表、open-tasks、工作文件接口补充 `production_mode` 并同步测试 |
