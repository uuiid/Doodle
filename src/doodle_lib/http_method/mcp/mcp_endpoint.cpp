#include "mcp_endpoint.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/global_function.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/http_session_data.h>
#include <doodle_lib/http_method/http_jwt_fun.h>
#include <doodle_lib/http_method/kitsu.h>
#include <doodle_lib/mcp/mcp_server.h>
#include <doodle_lib/mcp/mcp_types.h>

#include <boost/algorithm/string/case_conv.hpp>
#include <boost/url.hpp>

#include <jwt-cpp/traits/nlohmann-json/traits.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace doodle::http {
namespace {

constexpr std::string_view k_mcp_allow_headers{
    "Authorization, Content-Type, Accept, MCP-Protocol-Version, Mcp-Method, Mcp-Name"
};
constexpr std::size_t k_max_mcp_body_bytes{1024 * 1024};

class mcp_http_body_t : public http_body_base_t {
 public:
  mcp_http_body_t(
      nlohmann::json in_body, boost::beast::http::status in_status = boost::beast::http::status::ok,
      bool in_has_body = true
  )
      : http_body_base_t(in_status, "application/json; charset=utf-8"),
        body_(std::move(in_body)),
        has_body_(in_has_body) {}

  void set_raw_header(std::string_view in_name, std::string_view in_value) {
    headers_.set(in_name, in_value);
  }

  boost::beast::http::message_generator make_message(
      const detail::session_data& in_session_data
  ) const override {
    if (!has_body_) {
      boost::beast::http::response<boost::beast::http::empty_body> l_response{
          get_status(), in_session_data.version_
      };
      for (const auto& l_field : headers_) l_response.insert(l_field.name_string(), l_field.value());
      set_response_header(
          l_response, "", in_session_data.access_control_allow_origin_, in_session_data.timeout_
      );
      l_response.set(boost::beast::http::field::access_control_allow_headers, k_mcp_allow_headers);
      l_response.keep_alive(in_session_data.keep_alive_);
      l_response.prepare_payload();
      return l_response;
    }
    boost::beast::http::response<boost::beast::http::string_body> l_response{
        get_status(), in_session_data.version_
    };
    for (const auto& l_field : headers_) l_response.insert(l_field.name_string(), l_field.value());
    set_response_header(
        l_response, get_mine_type(), in_session_data.access_control_allow_origin_, in_session_data.timeout_
    );
    l_response.set(boost::beast::http::field::access_control_allow_headers, k_mcp_allow_headers);
    l_response.keep_alive(in_session_data.keep_alive_);
    l_response.body() = body_.dump();
    l_response.prepare_payload();
    return l_response;
  }

 private:
  nlohmann::json body_{};
  bool has_body_{true};
};

class mcp_auth_loader_t : public http_jwt_fun {
 public:
  std::shared_ptr<http_function> clone() const override { return std::make_shared<mcp_auth_loader_t>(*this); }

  http_jwt_t load_bearer(const session_data_ptr& in_handle) {
    const std::string l_auth{in_handle->req_header_[boost::beast::http::field::authorization]};
    if (!l_auth.starts_with("Bearer "))
      throw_exception(
          http_request_error{boost::beast::http::status::unauthorized, "请先登录"}
      );
    const std::string l_jwt = l_auth.substr(7);
    if (l_jwt.empty())
      throw_exception(
          http_request_error{boost::beast::http::status::unauthorized, "请先登录"}
      );
    auto& l_ctx       = g_kitsu_ctx();
    auto l_verifier   = jwt::verify().allow_algorithm(jwt::algorithm::hs256{l_ctx.secret_});
    std::string l_subject{};
    try {
      auto l_decoded = jwt::decode(l_jwt);
      l_verifier.verify(l_decoded);
      l_subject = l_decoded.get_subject();
    } catch (const std::exception&) {
      throw_exception(
          http_request_error{boost::beast::http::status::unauthorized, "登录令牌验证失败"}
      );
    }
    load_person(from_uuid_str(l_subject));
    return person_;
  }
};

std::optional<http_jwt_fun::http_jwt_t> try_authenticate(const session_data_ptr& in_handle) {
  try {
    mcp_auth_loader_t l_loader{};
    return l_loader.load_bearer(in_handle);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::string host_only(std::string_view in_value) {
  auto l_value = in_value;
  if (const auto l_scheme = l_value.find("://"); l_scheme != std::string_view::npos)
    l_value.remove_prefix(l_scheme + 3);
  if (const auto l_slash = l_value.find('/'); l_slash != std::string_view::npos) l_value = l_value.substr(0, l_slash);
  if (!l_value.empty() && l_value.front() == '[') {
    const auto l_end = l_value.find(']');
    return l_end == std::string_view::npos ? std::string{} : std::string{l_value.substr(0, l_end + 1)};
  }
  if (const auto l_colon = l_value.rfind(':'); l_colon != std::string_view::npos)
    l_value = l_value.substr(0, l_colon);
  return boost::algorithm::to_lower_copy(std::string{l_value});
}

bool is_origin_allowed(const session_data_ptr& in_handle, std::string_view in_origin) {
  auto l_origin = boost::urls::parse_uri(in_origin);
  if (!l_origin) return false;
  if (l_origin->scheme() != "http" && l_origin->scheme() != "https") return false;
  const std::string l_origin_host = boost::algorithm::to_lower_copy(std::string{l_origin->host()});
  if (l_origin_host.empty()) return false;
  if (l_origin_host == "localhost" || l_origin_host == "127.0.0.1" || l_origin_host == "::1" ||
      l_origin_host == "[::1]")
    return true;
  const std::string l_request_host{
      in_handle->req_header_[boost::beast::http::field::host]
  };
  if (!l_request_host.empty() && host_only(l_request_host) == l_origin_host) return true;
  const std::string l_config_host = host_only(g_kitsu_ctx().domain_name_);
  return !l_config_host.empty() && l_config_host == l_origin_host;
}

std::optional<std::uint64_t> parse_content_length(std::string_view in_value) {
  if (in_value.empty()) return std::nullopt;
  std::uint64_t l_value{};
  const auto [l_ptr, l_ec] = std::from_chars(in_value.data(), in_value.data() + in_value.size(), l_value);
  if (l_ec != std::errc{} || l_ptr != in_value.data() + in_value.size()) return std::nullopt;
  return l_value;
}

http_body_ptr make_mcp_body(boost::beast::http::status in_status, nlohmann::json in_body) {
  return std::make_unique<mcp_http_body_t>(std::move(in_body), in_status, true);
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, post) {
  const std::string l_origin{in_handle->req_header_[boost::beast::http::field::origin]};
  if (!l_origin.empty()) {
    if (!is_origin_allowed(in_handle, l_origin)) {
      in_handle->set_access_control_allow_origin("");
      co_return make_mcp_body(
          boost::beast::http::status::forbidden,
          mcp::make_mcp_error(nullptr, -32600, "Origin not allowed")
      );
    }
    in_handle->set_access_control_allow_origin(l_origin);
  }

  const std::string l_content_type{in_handle->req_header_[boost::beast::http::field::content_type]};
  if (!boost::algorithm::to_lower_copy(l_content_type).starts_with("application/json"))
    co_return make_mcp_body(
        boost::beast::http::status::unsupported_media_type,
        mcp::make_mcp_error(nullptr, -32600, "Content-Type must be application/json")
    );

  if (auto l_length = parse_content_length(in_handle->req_header_[boost::beast::http::field::content_length]);
      l_length && *l_length > k_max_mcp_body_bytes)
    co_return make_mcp_body(
        boost::beast::http::status::payload_too_large,
        mcp::make_mcp_error(nullptr, -32600, "Request body too large")
    );

  auto l_person = try_authenticate(in_handle);
  if (!l_person) {
    auto l_body = std::make_unique<mcp_http_body_t>(
        mcp::make_mcp_error(nullptr, -32001, "Unauthorized"), boost::beast::http::status::unauthorized, true
    );
    l_body->set_raw_header("WWW-Authenticate", "Bearer");
    co_return l_body;
  }

  nlohmann::json l_request{};
  try {
    l_request = in_handle->get_json();
  } catch (const std::exception&) {
    co_return make_mcp_body(
        boost::beast::http::status::bad_request,
        mcp::make_mcp_error(nullptr, -32700, "Parse error")
    );
  }
  if (l_request.dump().size() > k_max_mcp_body_bytes)
    co_return make_mcp_body(
        boost::beast::http::status::payload_too_large,
        mcp::make_mcp_error(nullptr, -32600, "Request body too large")
    );

  mcp::mcp_request_headers_t l_headers{};
  l_headers.protocol_version_ = std::string{in_handle->req_header_["MCP-Protocol-Version"]};
  l_headers.method_           = std::string{in_handle->req_header_["Mcp-Method"]};
  l_headers.name_             = std::string{in_handle->req_header_["Mcp-Name"]};
  auto l_response = mcp::handle_mcp_request(l_request, l_headers, *l_person);
  co_return std::make_unique<mcp_http_body_t>(
      std::move(l_response.body_), l_response.status_, l_response.has_body_
  );
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, options) {
  const std::string l_origin{in_handle->req_header_[boost::beast::http::field::origin]};
  if (!l_origin.empty() && is_origin_allowed(in_handle, l_origin))
    in_handle->set_access_control_allow_origin(l_origin);
  auto l_body = std::make_unique<mcp_http_body_t>(
      nlohmann::json{}, boost::beast::http::status::no_content, false
  );
  l_body->set_raw_header("Allow", "POST, OPTIONS");
  co_return l_body;
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, get) {
  auto l_body = std::make_unique<mcp_http_body_t>(
      mcp::make_mcp_error(nullptr, -32600, "Method not allowed"), boost::beast::http::status::method_not_allowed,
      true
  );
  l_body->set_raw_header("Allow", "POST, OPTIONS");
  co_return l_body;
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(mcp_endpoint, delete_) {
  auto l_body = std::make_unique<mcp_http_body_t>(
      mcp::make_mcp_error(nullptr, -32600, "Method not allowed"), boost::beast::http::status::method_not_allowed,
      true
  );
  l_body->set_raw_header("Allow", "POST, OPTIONS");
  co_return l_body;
}

}  // namespace doodle::http
