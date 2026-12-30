# 数据库升级文件

服务进程（`doodle_kitsu_supplement*.exe`）**不做任何版本迁移**，只在空库（`PRAGMA user_version = 0`）时按当前
结构建表。版本迁移全部由这里的 `.sql` 文件 + `sqlite3.exe` 完成，驱动脚本是
[`build_script/DbUpgrade.psm1`](../../build_script/DbUpgrade.psm1)（入口 [`upgrade_db.ps1`](../../build_script/upgrade_db.ps1)）。

## 命名

`sql_upgrade_<N>.sql` 表示「把库从版本 `N` 升到 `N+1`」。例如 `user_version = 18` 时执行
`sql_upgrade_18.sql`，执行完库处于 19。文件号从 1 开始连续、无空洞，最大文件号就是当前最新版本。

## 文件契约

1. 首行必须是 `-- user_version: <N+1>`。脚本据此校验文件与文件名没有错位，**不**把它当语句执行。
2. **不要写 `PRAGMA user_version`，也不要写 `BEGIN` / `COMMIT`**：版本号推进与事务由脚本负责，
   两者在同一事务内提交，迁移失败即整体回滚。
3. **不要写以 `.` 开头的元命令**（`.read` / `.once` 等）。脚本用 `-bail` 驱动，元命令会打断退出码传递。
4. **不要依赖仓库注册的自定义函数**，尤其是 jieba 分词器：`sqlite3.exe` 没有它，`entity_fts MATCH` 一类语句跑不了。
5. **可以假定外键约束已关闭**：脚本在事务开始前执行 `PRAGMA foreign_keys=OFF`，重建表（建新表 → 拷贝 → DROP → 改名）不必自己开关。

## 版本 0 的特殊处理

`user_version = 0` 有两种含义，脚本约定统一的处理方式：

- **新建的库**：exe 的 `upgrade_init` 已按最新结构建好全部表并写入内置常量，库里什么都有。
- **极老的库**：同样会被建表逻辑补齐到最新结构（`sync_schema` 只建缺失的表，不动已有表）。

因此脚本看到 `0` 时**不执行任何迁移文件**，直接把 `user_version` 写成最新文件号。这样历史迁移里的破坏性
清理不会在新库上重放。副作用：exe 启动时写下的 `0` 需要再跑一次升级脚本才会变成最新版本号，
脚本因此可以反复执行（已是最新时直接返回）。

## 新增一级迁移

1. 在 `script/sql_upgrade/` 新建 `sql_upgrade_<当前最新>.sql`，首行写 `-- user_version: <当前最新+1>`。
2. 语句按当前 C++ 表定义（[sqlite_database.cpp](../../src/doodle_lib/sqlite_orm/sqlite_database.cpp) 的 `reg_table`）对齐：
   加列、改外键、建索引、建触发器。
3. 需要改外键时只能重建表（`ADD COLUMN` 带不出外键）：建 `<表名>_backup` → `INSERT ... SELECT` 全部列 → `DROP` 旧表 → 改名 → 重建索引。
4. 在一个「上一版本」的备份库上跑一遍脚本验证，再跑一次确认幂等。

## 现有文件

| 文件 | 内容 |
|---|---|
| `sql_upgrade_1.sql` … `sql_upgrade_37.sql` | 空文件，仅占位保持编号连续（这些版本的迁移没有以 SQL 形式留存） |
| `sql_upgrade_38.sql` | 空文件：38 → 39 的迁移已在生产环境执行过 |
| `sql_upgrade_39.sql` | `seedance2_ai_category` 增加层级：`parent_id` / `order` 两列与自引用外键；老数据整表清空（先把 `seedance2_ai_generate_entity.ai_category_id` 置空） |
| `sql_upgrade_40.sql` | `ai_studio` 增加 `sand_key` 列（Sand.ai 平台密钥） |
| `sql_upgrade_41.sql` | 新增 `ai_session` 表及其 `entity_id` 索引 |
| `sql_upgrade_42.sql` | `seedance2_task_2` 新增分页索引 `(status, created_at)` 与聚合覆盖索引 `(status, model_name, backend, completion_tokens, subproject_id, ai_generate_entity_id, uuid_id)` |
| `sql_upgrade_43.sql` | `ai_studio` 增加 `kling_key`（可灵平台密钥）与 `pai_key`（拍我AI / PixVerse 平台密钥）两列 |
| `sql_upgrade_44.sql` | `seedance2_task_2` 增加 `entity_id` 列与 `(project_uuid_id, entity_id, created_at)` 索引，供 AI 推理网关按项目/实体归属 |
| `sql_upgrade_45.sql` | 退役 AI 灯光：将 `server_task_info_tab` 中的 `ai_light` 改为 `unknown`，取消未完成的灯光任务并解除机器绑定。保留历史业务表和旧任务关联列，不删除生成记录或文件。 |
| `sql_upgrade_46.sql` | `person` 增加 `remaining_inference_tokens` 列（推理 token 配额，默认 500000） |
