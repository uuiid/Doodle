#pragma once

#include <doodle_lib/http_client/seedance2_client.h>

#include "test_seedance2_request_sender.h"

#include <memory>

namespace doodle::http {

class test_seedance2_client_t final : public seedance2_client {
 public:
  test_seedance2_client_t() {
    main_sender_     = std::make_shared<test_seedance2_request_sender>();
    ip_sender_       = std::make_shared<test_seedance2_request_sender>();
    download_sender_ = std::make_shared<test_seedance2_request_sender>();
    sender_          = main_sender_;
  }

  [[nodiscard]] const std::shared_ptr<test_seedance2_request_sender>& main_sender() const { return main_sender_; }
  [[nodiscard]] const std::shared_ptr<test_seedance2_request_sender>& ip_sender() const { return ip_sender_; }
  [[nodiscard]] const std::shared_ptr<test_seedance2_request_sender>& download_sender() const {
    return download_sender_;
  }

 protected:
  std::shared_ptr<http_request_sender> make_ip_sender() const override { return ip_sender_; }
  std::shared_ptr<http_request_sender> make_download_sender(std::string_view) const override {
    return download_sender_;
  }

 private:
  std::shared_ptr<test_seedance2_request_sender> main_sender_{};
  std::shared_ptr<test_seedance2_request_sender> ip_sender_{};
  std::shared_ptr<test_seedance2_request_sender> download_sender_{};
};

}  // namespace doodle::http
