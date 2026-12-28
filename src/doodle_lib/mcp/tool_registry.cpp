#include "tool_registry.h"

#include <doodle_lib/mcp/tools/reg.h>

namespace doodle::mcp {

std::shared_ptr<tool_registry> create_tool_registry() {
  auto l_registry = std::make_shared<tool_registry>();
  register_query_tools(*l_registry);
  return l_registry;
}

const mcp_tool* tool_registry::find(std::string_view in_name) const {
  auto l_it = tools_.find(in_name);
  return l_it == tools_.end() ? nullptr : l_it->second.get();
}

nlohmann::json tool_registry::list_tools_json() const {
  nlohmann::json l_tools = nlohmann::json::array();
  for (const auto& [l_name, l_tool] : tools_) l_tools.push_back(l_tool->meta());
  return l_tools;
}

}  // namespace doodle::mcp
