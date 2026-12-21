#pragma once

#include <doodle_lib/core/http_request.h>
#include <doodle_lib/core/http_request_sender.h>
#include <doodle_lib/http_client/kling_client.h>

#include <boost/asio/awaitable.hpp>

#include <deque>
#include <vector>

namespace doodle::http {

class test_kling_request_sender final : public http_request_sender {
 public:
  struct rule_t {
    boost::beast::http::verb method_{boost::beast::http::verb::get};
    std::string target_prefix_{};
    std::deque<http_response_t> responses_{};
    http_response_t fallback_{};
  };

  void add_rule(
      boost::beast::http::verb in_method, std::string in_target_prefix, std::deque<http_response_t> in_responses,
      http_response_t in_fallback = {}
  );

  boost::asio::awaitable<http_response_t> send(const http_request_t& in_request) override;

  [[nodiscard]] const std::vector<http_request_t>& received() const { return received_; }
  void clear_received() { received_.clear(); }

 private:
  std::vector<rule_t> rules_;
  std::vector<http_request_t> received_;
};

class test_kling_client_t final : public kling_client {
 public:
  test_kling_client_t() {
    main_sender_     = std::make_shared<test_kling_request_sender>();
    download_sender_ = std::make_shared<test_kling_request_sender>();
    ip_sender_       = std::make_shared<test_kling_request_sender>();
  }

  [[nodiscard]] const std::shared_ptr<test_kling_request_sender>& main_sender() const { return main_sender_; }
  [[nodiscard]] const std::shared_ptr<test_kling_request_sender>& download_sender() const { return download_sender_; }
  [[nodiscard]] const std::shared_ptr<test_kling_request_sender>& ip_sender() const { return ip_sender_; }

 protected:
  [[nodiscard]] std::shared_ptr<http_request_sender> make_sender() const override { return main_sender_; }
  [[nodiscard]] std::shared_ptr<http_request_sender> make_ip_sender() const override { return ip_sender_; }
  std::shared_ptr<http_request_sender> make_download_sender(std::string_view) const override {
    return download_sender_;
  }

 private:
  std::shared_ptr<test_kling_request_sender> main_sender_{};
  std::shared_ptr<test_kling_request_sender> download_sender_{};
  std::shared_ptr<test_kling_request_sender> ip_sender_{};
};

}  // namespace doodle::http
