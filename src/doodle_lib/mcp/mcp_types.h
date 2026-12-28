#pragma once

#include <doodle_lib/http_method/http_jwt_fun.h>

#include <boost/beast/http/status.hpp>

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace doodle::mcp {

inline constexpr std::string_view k_protocol_version{"2026-07-28"};

using mcp_user_t = ::doodle::http::http_jwt_fun::http_jwt_t;

enum class mcp_error_code : std::int32_t {
  parse_error                  = -32700,
  invalid_request              = -32600,
  method_not_found             = -32601,
  invalid_params               = -32602,
  internal_error               = -32603,
  unauthorized                 = -32001,
  header_mismatch              = -32020,
  missing_client_capability    = -32021,
  unsupported_protocol_version = -32022
};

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
