#pragma once

#include <doodle_lib/core/http_request.h>
#include <doodle_lib/core/http_request_sender.h>

#include <boost/asio/awaitable.hpp>

#include <deque>
#include <memory>
#include <vector>

namespace doodle::http {

class DOODLELIB_API scripted_request_sender final : public http_request_sender {
  struct rule_t {
    boost::beast::http::verb method_{boost::beast::http::verb::get};
    std::string target_prefix_{};
    std::deque<http_response_t> responses_{};
    http_response_t fallback_{};

    [[nodiscard]] bool match(const http_request_t& in_request) const;
    [[nodiscard]] http_response_t next();
  };

  std::vector<rule_t> rules_;
  std::vector<http_request_t> received_;

 public:
  void add_rule(
      boost::beast::http::verb in_method, std::string in_target_prefix, std::deque<http_response_t> in_responses,
      http_response_t in_fallback = {}
  );

  boost::asio::awaitable<http_response_t> send(const http_request_t& in_request) override;

  [[nodiscard]] const std::vector<http_request_t>& received() const { return received_; }
  void clear_received() { received_.clear(); }
};

}  // namespace doodle::http
