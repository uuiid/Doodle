#include "mcp_endpoint.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/http_session_data.h>
#include <doodle_lib/http_method/kitsu.h>
#include <doodle_lib/mcp/mcp_server.h>

#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/trim.hpp>
#include <boost/url.hpp>

#include <string>
#include <string_view>

namespace doodle::http {
namespace {

using boost::beast::http::field;
using boost::beast::http::status;
using boost::beast::http::verb;
using mcp::mcp_error_code;

constexpr auto k_methods = "POST, OPTIONS";

bool is_origin_allowed(std::string_view in_origin) {
  const auto l_origin = boost::urls::parse_uri(in_origin);
  if (!l_origin || !l_origin->has_authority() || l_origin->has_userinfo() || !l_origin->encoded_path().empty() ||
      l_origin->has_query() || l_origin->has_fragment())
    return false;
  if (l_origin->scheme() != "http" && l_origin->scheme() != "https") return false;
  const auto l_host = l_origin->encoded_host();
  if (boost::iequals(l_host, "localhost") || l_host == "127.0.0.1" || l_host == "[::1]") return true;
  const auto& l_ctx = g_kitsu_ctx();
  return !l_ctx.domain_name_.empty() && boost::iequals(l_origin->scheme(), l_ctx.domain_protocol_) &&
         boost::iequals(l_origin->encoded_authority(), l_ctx.domain_name_);
}

http_body_ptr with_mcp_headers(http_body_ptr in_body) {
  in_body->set_header(field::access_control_allow_methods, k_methods);
  in_body->set_header(
      field::access_control_allow_headers, "Authorization, Content-Type, Accept, MCP-Protocol-Version, Mcp-Method, Mcp-Name"
  );
  in_body->set_header(field::vary, "Origin");
  in_body->set_header(field::cache_control, "no-store");
  return in_body;
}

http_body_ptr make_mcp_body(status in_status, nlohmann::json in_body) {
  auto l_body = std::make_unique<http_body_json_t>(std::move(in_body), in_status);
  l_body->set_keep_status();
  return with_mcp_headers(std::move(l_body));
}

http_body_ptr make_mcp_empty_body(status in_status) {
  auto l_body = std::make_unique<http_body_empty_t>(in_status);
  l_body->set_mine_type("");
  return with_mcp_headers(std::move(l_body));
}

http_body_ptr header_error(status in_status) {
  if (in_status == status::unauthorized) {
    auto l_body = make_mcp_body(in_status, mcp::make_mcp_error(nullptr, mcp_error_code::unauthorized, "Unauthorized"));
    l_body->set_header(field::www_authenticate, "Bearer");
    return l_body;
  }
  if (in_status == status::forbidden)
    return make_mcp_body(in_status, mcp::make_mcp_error(nullptr, mcp_error_code::invalid_request, "Origin not allowed"));
  if (in_status == status::unsupported_media_type)
    return make_mcp_body(
        in_status, mcp::make_mcp_error(nullptr, mcp_error_code::invalid_request, "Content-Type must be application/json")
    );
  if (in_status == status::method_not_allowed) {
    auto l_body = make_mcp_body(
        in_status, mcp::make_mcp_error(nullptr, mcp_error_code::invalid_request, "Method not allowed")
    );
    l_body->set_header(field::allow, k_methods);
    return l_body;
  }
  return make_mcp_body(
      status::internal_server_error, mcp::make_mcp_error(nullptr, mcp_error_code::internal_error, "Internal error")
  );
}

}

void mcp_endpoint::parse_header(const session_data_ptr& in_handle) {
  const auto& l_headers = in_handle->req_header_;
  in_handle->set_access_control_allow_origin("");
  try {
    if (const auto l_origin = l_headers.find(field::origin); l_origin != l_headers.end()) {
      if (l_headers.count(field::origin) != 1 || !is_origin_allowed(l_origin->value())) {
        header_status_ = status::forbidden;
        return;
      }
      in_handle->set_access_control_allow_origin(std::string{l_origin->value()});
    }
    if (in_handle->method() != verb::post) return;
    const auto l_type = l_headers[field::content_type];
    const auto l_mime = boost::trim_copy(std::string{l_type.substr(0, l_type.find(';'))});
    if (l_headers.count(field::content_type) != 1 || !boost::iequals(l_mime, "application/json")) {
      header_status_ = status::unsupported_media_type;
      return;
    }
    const auto l_auth = l_headers[field::authorization];
    if (l_headers.count(field::authorization) != 1 || !l_auth.starts_with("Bearer ") || l_auth.size() == 7) {
      header_status_ = status::unauthorized;
      return;
    }
    load_access_token(std::string{l_auth.substr(7)});
  } catch (const http_request_error& in_error) {
    if (in_error.code_status_() == status::unauthorized) {
      header_status_ = status::unauthorized;
      return;
    }
    in_handle->logger_->error("MCP 请求认证异常: {}", in_error.what());
    header_status_ = status::internal_server_error;
  } catch (const std::exception& in_error) {
    in_handle->logger_->error("MCP 请求认证异常: {}", in_error.what());
    header_status_ = status::internal_server_error;
  }
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, post) {
  if (header_status_ != status::ok) co_return header_error(header_status_);
  auto l_request = nlohmann::json::parse(in_handle->raw_body(), nullptr, false);
  if (l_request.is_discarded())
    co_return make_mcp_body(
        status::bad_request, mcp::make_mcp_error(nullptr, mcp_error_code::parse_error, "Parse error")
    );

  const auto l_header = [&in_handle](std::string_view in_name) {
    const auto& l_fields = in_handle->req_header_;
    return l_fields.count(in_name) == 1 ? std::string{l_fields[in_name]} : std::string{};
  };
  mcp::mcp_request_headers_t l_headers{};
  l_headers.protocol_version_ = l_header("MCP-Protocol-Version");
  l_headers.method_           = l_header("Mcp-Method");
  l_headers.name_             = l_header("Mcp-Name");
  const auto l_registry = core_set::get_set().mcp_tool_registry_;
  if (!l_registry) {
    in_handle->logger_->error("MCP 工具注册表未初始化");
    const auto l_id = l_request.find("id");
    co_return make_mcp_body(
        status::internal_server_error,
        mcp::make_mcp_error(
            l_id == l_request.end() ? nlohmann::json(nullptr) : *l_id, mcp_error_code::internal_error,
            "MCP 工具注册表未初始化"
        )
    );
  }
  auto l_response = co_await mcp::handle_mcp_request(l_request, l_headers, person_, *l_registry);
  if (!l_response.has_body_) co_return make_mcp_empty_body(l_response.status_);
  co_return make_mcp_body(l_response.status_, std::move(l_response.body_));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, options) {
  if (header_status_ != status::ok) co_return header_error(header_status_);
  auto l_body = make_mcp_empty_body(status::no_content);
  l_body->set_header(field::allow, k_methods);
  co_return l_body;
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, get) {
  co_return header_error(header_status_ == status::ok ? status::method_not_allowed : header_status_);
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, delete_) {
  co_return header_error(header_status_ == status::ok ? status::method_not_allowed : header_status_);
}

}
