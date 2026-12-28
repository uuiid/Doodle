#pragma once

#include <doodle_core/configure/static_value.h>
#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/lib_warp/json_warp.h>

#include <doodle_lib/core/http/sse_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include <boost/beast/http.hpp>

#include <chrono>
#include <cstdint>
#include <deque>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace doodle::http {

struct DOODLELIB_API http_file_body_t {
  FSys::path path_{};

  friend bool operator==(const http_file_body_t& in_left, const http_file_body_t& in_right) {
    return in_left.path_ == in_right.path_;
  }
};

using http_body_variant_t          = std::variant<std::string, nlohmann::json, http_file_body_t>;
using http_response_body_variant_t =
    std::variant<std::string, nlohmann::json, http_file_body_t, std::deque<sse_event_t>>;

enum class http_response_body_type {
  string,
  json,
  file,
  empty,
  sse,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    http_response_body_type, {
                                 {http_response_body_type::string, "string"},
                                 {http_response_body_type::json, "json"},
                                 {http_response_body_type::file, "file"},
                                 {http_response_body_type::empty, "empty"},
                                 {http_response_body_type::sse, "sse"},
                             }
)

struct DOODLELIB_API http_request_t {
  boost::beast::http::verb method_{boost::beast::http::verb::get};
  std::string target_{};
  http_body_variant_t body_{std::string{}};
  boost::beast::http::request_header<> header_{};
  http_response_body_type response_body_type_{http_response_body_type::json};
  std::string response_file_extension_{};
  std::chrono::seconds timeout_{doodle_config::g_timeout};
  std::optional<std::size_t> body_limit_{};

  [[nodiscard]] std::string body_as_string() const;
  [[nodiscard]] bool has_body() const;
  [[nodiscard]] boost::beast::http::request<boost::beast::http::string_body> make_string_request(
      const std::string& in_host
  ) const;
  [[nodiscard]] boost::beast::http::request<boost::beast::http::file_body> make_file_request(
      const std::string& in_host
  ) const;

 private:
  [[nodiscard]] boost::beast::http::request_header<> make_request_header(const std::string& in_host) const;
};

struct DOODLELIB_API http_response_t {
  boost::beast::http::status result_{boost::beast::http::status::ok};
  http_response_body_variant_t body_{std::string{}};
  boost::beast::http::response_header<boost::beast::http::fields> header_{};
  std::string error_{};

  [[nodiscard]] bool ok() const;
  [[nodiscard]] std::string body_as_string() const;
  [[nodiscard]] std::string header_value(boost::beast::http::field in_field) const;
  [[nodiscard]] std::string header_value(std::string_view in_name) const;
};

}  // namespace doodle::http
