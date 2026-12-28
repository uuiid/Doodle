#pragma once

#include <doodle_lib/mcp/mcp_types.h>

#include <map>
#include <string>
#include <string_view>

namespace doodle::mcp {

class tool_registry {
 public:
  void add(mcp_tool_definition_t in_tool);
  const mcp_tool_definition_t* find(std::string_view in_name) const;
  nlohmann::json list_tools_json() const;

 private:
  std::map<std::string, mcp_tool_definition_t> tools_{};
};

const tool_registry& get_tool_registry();

}  // namespace doodle::mcp
