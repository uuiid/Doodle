//
// Created by TD on 2025/10/26.
//
#pragma once

#include <doodle_core/doodle_core_fwd.h>

#include <doodle_lib/configure/doodle_lib_export.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/experimental/coro.hpp>
#include <boost/beast.hpp>
#include <boost/beast/http/message_fwd.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace doodle::http {

namespace detail {
class session_data;
}

struct DOODLELIB_API http_body_base_t {
 private:
  boost::beast::http::status status_{boost::beast::http::status::ok};
  std::string mine_type_{"application/json; charset=utf-8"};
  bool has_cache_control_{false};
  bool is_deflate_{false};
  bool is_keep_status_{false};
  bool is_attachment_{false};
  std::string attachment_filename_{};

 protected:
  http_body_base_t() = default;
  http_body_base_t(boost::beast::http::status in_status, std::string_view in_mine_type);

  http_body_base_t(const http_body_base_t&)            = delete;
  http_body_base_t& operator=(const http_body_base_t&) = delete;
  http_body_base_t(http_body_base_t&&)                 = default;
  http_body_base_t& operator=(http_body_base_t&&)      = default;

  boost::beast::http::status body_status(const detail::session_data& in_session_data) const;
  [[nodiscard]] boost::beast::http::response_header<> make_response_header(
      const detail::session_data& in_session_data, boost::beast::http::status in_status
  ) const;

  boost::beast::http::response_header<> headers_{};

 public:
  virtual ~http_body_base_t() = default;

  static std::string zlib_compress(const std::string& in_str);

  http_body_base_t& set_status(boost::beast::http::status in_status);
  http_body_base_t& set_mine_type(std::string_view in_mine_type);
  http_body_base_t& set_deflate(bool in_deflate = true);
  http_body_base_t& set_keep_status(bool in_enable = true);
  http_body_base_t& set_cache_control(bool in_enable = true);
  http_body_base_t& set_attachment(std::string in_filename = {});
  http_body_base_t& set_header(boost::beast::http::field in_field, std::string in_value);
  http_body_base_t& add_header(boost::beast::http::field in_field, std::string in_value);

  [[nodiscard]] boost::beast::http::status get_status() const;
  [[nodiscard]] const std::string& get_mine_type() const;
  [[nodiscard]] bool has_cache_control() const;
  [[nodiscard]] bool is_deflate() const;
  [[nodiscard]] bool is_keep_status() const;
  [[nodiscard]] bool is_attachment() const;
  [[nodiscard]] const std::string& get_attachment_filename() const;
  [[nodiscard]] const boost::beast::http::response_header<>& get_headers() const;

  virtual boost::beast::http::message_generator make_message(const detail::session_data& in_session_data) const;
  virtual boost::asio::awaitable<void> send(detail::session_data& io_session);
};

using http_body_ptr = std::unique_ptr<http_body_base_t>;

struct DOODLELIB_API http_body_json_t : http_body_base_t {
  nlohmann::json body_{};

  http_body_json_t() = default;
  explicit http_body_json_t(
      nlohmann::json in_body, boost::beast::http::status in_status = boost::beast::http::status::ok
  );

  boost::beast::http::message_generator make_message(const detail::session_data& in_session_data) const override;
};

struct http_body_string_t : http_body_base_t {
  std::string body_{};

  http_body_string_t() = default;
  explicit http_body_string_t(
      std::string in_body, std::string_view in_mime_type = "text/plain; charset=utf-8",
      boost::beast::http::status in_status = boost::beast::http::status::ok
  );

  boost::beast::http::message_generator make_message(const detail::session_data& in_session_data) const override;
};

struct http_body_binary_t : http_body_base_t {
  std::vector<std::byte> body_{};

  http_body_binary_t() = default;
  explicit http_body_binary_t(
      std::vector<std::byte> in_body, std::string_view in_mime_type = "application/octet-stream",
      boost::beast::http::status in_status = boost::beast::http::status::ok
  );
  explicit http_body_binary_t(
      std::vector<unsigned char> in_body, std::string_view in_mime_type = "application/octet-stream",
      boost::beast::http::status in_status = boost::beast::http::status::ok
  );

  boost::beast::http::message_generator make_message(const detail::session_data& in_session_data) const override;
};

struct http_body_file_t : http_body_base_t {
 private:
  [[nodiscard]] std::string generate_etag() const;
  [[nodiscard]] boost::beast::http::response_header<> make_file_header(const detail::session_data& in_session_data) const;

 public:
  FSys::path path_{};

  http_body_file_t() = default;
  explicit http_body_file_t(
      FSys::path in_path, std::string_view in_mime_type,
      boost::beast::http::status in_status = boost::beast::http::status::ok
  );

  boost::beast::http::message_generator make_message(const detail::session_data& in_session_data) const override;
};

struct http_body_empty_t : http_body_base_t {
  http_body_empty_t();
  explicit http_body_empty_t(boost::beast::http::status in_status);

  boost::beast::http::message_generator make_message(const detail::session_data& in_session_data) const override;
};

struct http_body_error_t : http_body_base_t {
  std::string message_{};
  std::int32_t code_{-1};

  explicit http_body_error_t(boost::beast::http::status in_status, std::string in_message, std::int32_t in_code = -1);

  boost::beast::http::message_generator make_message(const detail::session_data& in_session_data) const override;
};

struct DOODLELIB_API http_body_stream_t : http_body_base_t {
  http_body_stream_t();
  explicit http_body_stream_t(
      std::string_view in_mime_type, boost::beast::http::status in_status = boost::beast::http::status::ok
  );

  virtual boost::asio::experimental::generator<std::string> next_chunk() = 0;
  boost::asio::awaitable<void> send(detail::session_data& io_session) override;
};

using http_body_variant = std::variant<
    http_body_json_t, http_body_string_t, http_body_binary_t, http_body_file_t, http_body_empty_t, http_body_error_t>;
}  // namespace doodle::http
