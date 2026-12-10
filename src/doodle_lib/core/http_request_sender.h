#pragma once

#include <doodle_lib/core/http_request.h>

#include <boost/asio/awaitable.hpp>

#include <memory>
#include <string>
#include <variant>

namespace doodle::http {

class http_client_ssl;
class http_client;

class DOODLELIB_API http_request_sender {
 public:
  virtual ~http_request_sender()                                             = default;

  virtual boost::asio::awaitable<http_response_t> send(const http_request_t& in_request) = 0;
};

class DOODLELIB_API beast_request_sender final : public http_request_sender {
  using client_ptr_t = std::variant<std::shared_ptr<http_client_ssl>, std::shared_ptr<http_client>>;

  std::string server_url_;
  client_ptr_t client_{};

 public:
  explicit beast_request_sender(std::string in_server_url);

  boost::asio::awaitable<http_response_t> send(const http_request_t& in_request) override;

  [[nodiscard]] bool is_ssl() const { return std::holds_alternative<std::shared_ptr<http_client_ssl>>(client_); }
  [[nodiscard]] const std::string& server_url() const { return server_url_; }
};

}  // namespace doodle::http
