#pragma once

#include <doodle_core/exception/exception.h>

#include <doodle_lib/mcp/mcp_tool.h>

#include <concepts>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace doodle::mcp {

class tool_registry {
 public:
  template <std::derived_from<mcp_tool> T, typename... Args>
  void add(Args&&... in_args) {
    auto l_tool        = std::make_unique<T>(std::forward<Args>(in_args)...);
    const auto& l_name = l_tool->meta().name_;
    DOODLE_CHICK(!l_name.empty(), "MCP 工具名不能为空");
    auto l_result = tools_.try_emplace(l_name, std::move(l_tool));
    DOODLE_CHICK(l_result.second, "MCP 工具重复注册 {}", l_name);
  }

  const mcp_tool* find(std::string_view in_name) const;
  nlohmann::json list_tools_json() const;

 private:
  std::map<std::string, std::unique_ptr<mcp_tool>, std::less<>> tools_{};
};

DOODLELIB_API std::shared_ptr<tool_registry> create_tool_registry();

}  // namespace doodle::mcp
