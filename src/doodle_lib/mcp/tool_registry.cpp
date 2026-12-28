#include "tool_registry.h"

#include <doodle_lib/mcp/query_tools.h>

namespace doodle::mcp {

std::shared_ptr<tool_registry> create_tool_registry() {
  auto l_registry = std::make_shared<tool_registry>();
  register_query_tools(*l_registry);
  return l_registry;
}

mcp_tool* tool_registry::find(std::string_view in_name) const {
  auto l_it = tools_.find(std::string{in_name});
  return l_it == tools_.end() ? nullptr : l_it->second.get();
}

nlohmann::json tool_registry::list_tools_json() const {
  nlohmann::json l_tools = nlohmann::json::array();
  for (const auto& l_pair : tools_) l_tools.push_back(l_pair.second->to_json());
  return l_tools;
}

}  // namespace doodle::mcp
