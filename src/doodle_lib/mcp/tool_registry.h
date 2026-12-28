#pragma once

#include <doodle_core/exception/exception.h>

#include <doodle_lib/mcp/mcp_tool.h>
#include <doodle_lib/mcp/mcp_types.h>

#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace doodle::mcp {

class tool_registry {
 public:
  template <typename T, typename... Args>
  void add(Args&&... args) {
    auto l_tool              = std::make_shared<T>(std::forward<Args>(args)...);
    const std::string l_name = l_tool->meta().name_;
    DOODLE_CHICK(!l_name.empty(), "MCP 工具名不能为空");
    auto l_result = tools_.emplace(l_name, std::move(l_tool));
    DOODLE_CHICK(l_result.second, "MCP 工具重复注册 {}", l_name);
  }

  mcp_tool* find(std::string_view in_name) const;
  nlohmann::json list_tools_json() const;

 private:
  std::map<std::string, std::shared_ptr<mcp_tool>> tools_{};
};

DOODLELIB_API std::shared_ptr<tool_registry> create_tool_registry();

}  // namespace doodle::mcp
