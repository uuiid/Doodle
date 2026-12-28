#pragma once

#include <doodle_lib/http_method/http_jwt_fun.h>

#include <boost/beast/http/status.hpp>

#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace doodle::mcp {

inline constexpr std::string_view k_protocol_version{"2026-07-28"};

using mcp_user_t = ::doodle::http::http_jwt_fun::http_jwt_t;

struct mcp_tool_annotations_t {
  bool read_only_hint_{true};
  bool destructive_hint_{false};
  bool idempotent_hint_{true};
  bool open_world_hint_{false};

  friend void to_json(nlohmann::json& in_json, const mcp_tool_annotations_t& in_annotations) {
    in_json["readOnlyHint"]    = in_annotations.read_only_hint_;
    in_json["destructiveHint"] = in_annotations.destructive_hint_;
    in_json["idempotentHint"]  = in_annotations.idempotent_hint_;
    in_json["openWorldHint"]   = in_annotations.open_world_hint_;
  }
};

using mcp_tool_handler_t = std::function<nlohmann::json(mcp_user_t&, const nlohmann::json&)>;

struct mcp_tool_definition_t {
  std::string name_{};
  std::string title_{};
  std::string description_{};
  nlohmann::json input_schema_{nlohmann::json::object()};
  nlohmann::json output_schema_{};
  mcp_tool_annotations_t annotations_{};
  mcp_tool_handler_t handler_{};

  friend void to_json(nlohmann::json& in_json, const mcp_tool_definition_t& in_tool) {
    in_json = nlohmann::json::object();
    in_json["name"] = in_tool.name_;
    if (!in_tool.title_.empty()) in_json["title"] = in_tool.title_;
    if (!in_tool.description_.empty()) in_json["description"] = in_tool.description_;
    in_json["inputSchema"] = in_tool.input_schema_;
    if (!in_tool.output_schema_.is_null()) in_json["outputSchema"] = in_tool.output_schema_;
    in_json["annotations"] = in_tool.annotations_;
  }
};

struct mcp_request_headers_t {
  std::string protocol_version_{};
  std::string method_{};
  std::string name_{};
};

struct mcp_response_t {
  boost::beast::http::status status_{boost::beast::http::status::ok};
  nlohmann::json body_{};
  bool has_body_{true};
};

}  // namespace doodle::mcp
