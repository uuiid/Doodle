#pragma once

#include <doodle_lib/mcp/mcp_types.h>

namespace doodle::mcp {

nlohmann::json make_mcp_error(
    const nlohmann::json& in_id, mcp_error_code in_code, std::string in_message, nlohmann::json in_data = nullptr
);

nlohmann::json make_mcp_response(const nlohmann::json& in_id, nlohmann::json in_result);

mcp_response_t handle_mcp_request(
    const nlohmann::json& in_body, const mcp_request_headers_t& in_headers, mcp_user_t& in_person
);

}  // namespace doodle::mcp
