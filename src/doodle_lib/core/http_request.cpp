#include "http_request.h"

#include <doodle_core/exception/exception.h>

#include <boost/beast/core/file_base.hpp>
#include <boost/beast/http/file_body.hpp>
#include <boost/beast/version.hpp>

namespace doodle::http {

std::string http_request_t::body_as_string() const {
  if (const auto* l_json = std::get_if<nlohmann::json>(&body_)) return l_json->dump();
  if (const auto* l_text = std::get_if<std::string>(&body_)) return *l_text;
  return {};
}

bool http_request_t::has_body() const {
  if (const auto* l_json = std::get_if<nlohmann::json>(&body_)) return !l_json->is_null();
  if (const auto* l_text = std::get_if<std::string>(&body_)) return !l_text->empty();
  return !std::get<http_file_body_t>(body_).path_.empty();
}

boost::beast::http::request_header<> http_request_t::make_request_header(const std::string& in_host) const {
  using boost::beast::http::field;

  auto l_header = header_;
  l_header.method(method_);
  l_header.target(target_);
  l_header.version(11);
  if (l_header.find(field::host) == l_header.end()) l_header.set(field::host, in_host);
  if (l_header.find(field::user_agent) == l_header.end()) l_header.set(field::user_agent, BOOST_BEAST_VERSION_STRING);
  return l_header;
}

boost::beast::http::request<boost::beast::http::string_body> http_request_t::make_string_request(
    const std::string& in_host
) const {
  return boost::beast::http::request<boost::beast::http::string_body>{make_request_header(in_host), body_as_string()};
}

boost::beast::http::request<boost::beast::http::file_body> http_request_t::make_file_request(
    const std::string& in_host
) const {
  const auto* l_file = std::get_if<http_file_body_t>(&body_);
  DOODLE_CHICK(l_file != nullptr && !l_file->path_.empty(), "发送文件请求时未给出文件路径");

  boost::beast::http::request<boost::beast::http::file_body> l_req{make_request_header(in_host)};
  boost::beast::error_code l_ec{};
  l_req.body().open(l_file->path_.generic_string().c_str(), boost::beast::file_mode::scan, l_ec);
  DOODLE_CHICK(!l_ec, "打开发送文件失败: {} ({})", l_file->path_.generic_string(), l_ec.message());
  return l_req;
}

bool http_response_t::ok() const { return error_.empty() && result_ >= boost::beast::http::status::ok && result_ < boost::beast::http::status::multiple_choices; }

std::string http_response_t::body_as_string() const {
  if (const auto* l_json = std::get_if<nlohmann::json>(&body_)) return l_json->dump();
  if (const auto* l_text = std::get_if<std::string>(&body_)) return *l_text;
  return {};
}

std::string http_response_t::header_value(boost::beast::http::field in_field) const {
  if (const auto l_it = header_.find(in_field); l_it != header_.end()) return std::string{l_it->value()};
  return {};
}

std::string http_response_t::header_value(std::string_view in_name) const {
  if (const auto l_it = header_.find(in_name); l_it != header_.end()) return std::string{l_it->value()};
  return {};
}

}  // namespace doodle::http
