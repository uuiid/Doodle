#pragma once

#include <doodle_core/metadata/task.h>

#include <doodle_lib/mcp/mcp_types.h>
#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

namespace doodle::mcp {

std::string truncate_text(const std::string& in_text, std::size_t in_max_bytes);
orm::dynamic_column_operations visible_entity_filter(const sqlite_database& in_sql, const mcp_user_t& in_user);
orm::dynamic_column_operations visible_task_filter(
    const sqlite_database& in_sql, const mcp_user_t& in_user, const std::optional<uuid>& in_project_id
);
nlohmann::json entity_task_summaries(
    const sqlite_database& in_sql, const mcp_user_t& in_user, const uuid& in_project_id, const uuid& in_entity_id,
    const page_arg& in_page
);
task load_visible_task(const sqlite_database& in_sql, const mcp_user_t& in_user, const uuid& in_task_id);

}
