#include "reg.h"

namespace doodle::mcp {

void register_query_tools(tool_registry& io_registry) {
  register_project_tools(io_registry);
  register_person_tools(io_registry);
  register_task_tools(io_registry);
  register_task_summary_tools(io_registry);
  register_entity_tools(io_registry);
  register_comment_tools(io_registry);
}

}
