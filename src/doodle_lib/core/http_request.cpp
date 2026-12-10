#include "http_request.h"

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
