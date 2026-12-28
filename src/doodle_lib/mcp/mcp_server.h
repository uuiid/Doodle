#pragma once

#include <doodle_lib/mcp/mcp_types.h>

#include <boost/asio/awaitable.hpp>

namespace doodle::mcp {

class tool_registry;

nlohmann::json make_mcp_error(
    const nlohmann::json& in_id, mcp_error_code in_code, std::string in_message, nlohmann::json in_data = nullptr
);

boost::asio::awaitable<mcp_response_t> handle_mcp_request(
    const nlohmann::json& in_body, const mcp_request_headers_t& in_headers, const mcp_user_t& in_person,
    const tool_registry& in_registry
);

}  // namespace doodle::mcp
