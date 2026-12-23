#pragma once

#include <doodle_core/metadata/seedance2/task.h>

#include <doodle_lib/core/http/http_body.h>

#include <boost/asio/awaitable.hpp>
#include <boost/beast/http/status.hpp>

#include <nlohmann/json.hpp>

#include <string>

namespace doodle::http {

struct gateway_billing_t {
  uuid person_id_{};
  uuid project_id_{};
  uuid entity_id_{};
  uuid ai_studio_id_{};
  std::string model_name_{};
  bool stream_{false};
  seedance2::task_backend backend_{seedance2::task_backend::seedance2};
  chrono::system_zoned_time started_at_{chrono::current_zone(), chrono::system_clock::now()};
};

DOODLELIB_API http_body_ptr make_gateway_error(
    boost::beast::http::status in_status, std::string in_code, std::string in_message
);

DOODLELIB_API boost::asio::awaitable<void> settle_gateway_billing(
    const gateway_billing_t& in_billing, const nlohmann::json& in_response
);

}  // namespace doodle::http
