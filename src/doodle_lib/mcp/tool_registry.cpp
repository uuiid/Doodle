#include "tool_registry.h"

#include <doodle_core/exception/exception.h>
#include <doodle_lib/mcp/query_tools.h>

namespace doodle::mcp {

void tool_registry::add(mcp_tool_definition_t in_tool) {
  DOODLE_CHICK(!in_tool.name_.empty(), "MCP 工具名不能为空");
  const std::string l_name = in_tool.name_;
  auto l_result            = tools_.emplace(l_name, std::move(in_tool));
  DOODLE_CHICK(l_result.second, "MCP 工具重复注册 {}", l_name);
}

const mcp_tool_definition_t* tool_registry::find(std::string_view in_name) const {
  auto l_it = tools_.find(std::string{in_name});
  return l_it == tools_.end() ? nullptr : &l_it->second;
}

nlohmann::json tool_registry::list_tools_json() const {
  nlohmann::json l_tools = nlohmann::json::array();
  for (const auto& l_pair : tools_) l_tools.push_back(l_pair.second);
  return l_tools;
}

const tool_registry& get_tool_registry() {
  static const tool_registry l_registry = [] {
    tool_registry l_result{};
    register_query_tools(l_result);
    return l_result;
  }();
  return l_registry;
}

}  // namespace doodle::mcp
