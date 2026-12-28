#pragma once

namespace doodle::mcp {

class tool_registry;

void register_query_tools(tool_registry& io_registry);
void register_project_tools(tool_registry& io_registry);
void register_person_tools(tool_registry& io_registry);
void register_task_tools(tool_registry& io_registry);
void register_task_summary_tools(tool_registry& io_registry);
void register_entity_tools(tool_registry& io_registry);
void register_comment_tools(tool_registry& io_registry);

}  // namespace doodle::mcp
