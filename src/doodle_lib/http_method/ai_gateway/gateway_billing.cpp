#include <doodle_lib/http_method/ai_gateway/gateway_billing.h>

#include <doodle_core/configure/static_value.h>
#include <doodle_core/metadata/seedance2/task.h>

#include <doodle_lib/core/global_function.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/http_method/seedance2/reg.h>
#include <doodle_lib/logger/logger.h>
#include <doodle_lib/sqlite_orm/orm/orm.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <boost/exception/diagnostic_information.hpp>

#include <spdlog/spdlog.h>

#include <cstdint>
#include <utility>

namespace doodle::http {

namespace {

std::int64_t usage_tokens(const nlohmann::json& in_usage) {
  if (!in_usage.is_object()) return 0;
  std::int64_t l_total = 0;
  if (in_usage.contains("total_tokens") && in_usage.at("total_tokens").is_number_integer())
    l_total = in_usage.at("total_tokens").get<std::int64_t>();
  if (l_total > 0) return l_total;
  std::int64_t l_input  = 0;
  std::int64_t l_output = 0;
  if (in_usage.contains("input_tokens") && in_usage.at("input_tokens").is_number_integer())
    l_input = in_usage.at("input_tokens").get<std::int64_t>();
  if (in_usage.contains("output_tokens") && in_usage.at("output_tokens").is_number_integer())
    l_output = in_usage.at("output_tokens").get<std::int64_t>();
  return l_input + l_output;
}

}  // namespace

http_body_ptr make_gateway_error(
    boost::beast::http::status in_status, std::string in_code, std::string in_message
) {
  nlohmann::json l_error = nlohmann::json::object();
  l_error["message"]     = std::move(in_message);
  l_error["type"]        = static_cast<std::uint16_t>(in_status) >= 500 ? "api_error" : "invalid_request_error";
  l_error["code"]        = std::move(in_code);
  nlohmann::json l_body  = nlohmann::json::object();
  l_body["error"]        = std::move(l_error);
  return std::make_unique<http_body_json_t>(std::move(l_body), in_status);
}

boost::asio::awaitable<void> settle_gateway_billing(
    const gateway_billing_t& in_billing, const nlohmann::json& in_response
) {
  const bool l_ok = in_response.is_object() && in_response.contains("status") &&
                    in_response.at("status").is_string() && in_response.at("status").get<std::string>() == "completed" &&
                    !in_response.contains("error");

  nlohmann::json l_usage = nlohmann::json::object();
  if (in_response.is_object() && in_response.contains("usage") && in_response.at("usage").is_object())
    l_usage = in_response.at("usage");

  const auto l_tokens = usage_tokens(l_usage);
  const std::int64_t l_charge =
      l_ok ? (l_tokens > 0 ? l_tokens
                           : static_cast<std::int64_t>(doodle_config::g_ark_inference_default_consumed_tokens))
           : std::int64_t{0};

  seedance2::task l_task{};
  l_task.type_                = seedance2::task_type::inference;
  l_task.backend_             = seedance2::task_backend::seedance2;
  l_task.status_              = l_ok ? seedance2::task_status::succeeded : seedance2::task_status::failed;
  l_task.user_id_             = in_billing.person_id_;
  l_task.project_uuid_id_     = in_billing.project_id_;
  l_task.entity_id_           = in_billing.entity_id_;
  l_task.ai_studio_id_        = in_billing.ai_studio_id_;
  l_task.model_name_          = in_billing.model_name_;
  l_task.created_at_          = in_billing.started_at_;
  l_task.ended_at_            = chrono::system_zoned_time{chrono::current_zone(), chrono::system_clock::now()};
  l_task.completion_tokens_   = l_charge;
  l_task.archived_            = false;
  if (in_response.is_object() && in_response.contains("model") && in_response.at("model").is_string())
    l_task.model_name_ = in_response.at("model").get<std::string>();
  if (in_response.is_object() && in_response.contains("id") && in_response.at("id").is_string())
    l_task.task_id_ = in_response.at("id").get<std::string>();
  nlohmann::json l_request = nlohmann::json::object();
  l_request["model"]       = in_billing.model_name_;
  l_request["stream"]      = in_billing.stream_;
  l_task.data_request_     = std::move(l_request);
  nlohmann::json l_response = nlohmann::json::object();
  if (!l_usage.empty()) l_response["usage"] = std::move(l_usage);
  l_task.data_response_ = std::move(l_response);

  auto l_sql = get_sqlite_database();
  try {
    using namespace orm;
    sql_modify_statement_vector_t l_sqls{};
    l_sqls.emplace_back(insert(l_sql).into<seedance2::task>().values(l_task));
    if (l_charge > 0)
      l_sqls.emplace_back(add_remaining_tokens_for_person(l_sql, in_billing.person_id_, -l_charge));
    co_await l_sql.run_sql(std::move(l_sqls));
  } catch (...) {
    SPDLOG_LOGGER_ERROR(
        g_logger_ctrl().get_http(), "网关结算失败: {}", boost::current_exception_diagnostic_information()
    );
  }
}

}  // namespace doodle::http
