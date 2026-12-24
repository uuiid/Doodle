#include <doodle_core/configure/static_value.h>
#include <doodle_core/metadata/ai_studio.h>
#include <doodle_core/metadata/entity.h>
#include <doodle_core/metadata/kitsu_ctx_t.h>
#include <doodle_core/metadata/person.h>
#include <doodle_core/metadata/seedance2/task.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/global_function.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/http_client/ai_client_factory.h>
#include <doodle_lib/http_client/ai_client_base.h>
#include <doodle_lib/http_method/ai_gateway/gateway_billing.h>
#include <doodle_lib/http_method/ai_gateway/responses.h>
#include <doodle_lib/http_method/http_jwt_fun.h>
#include <doodle_lib/logger/logger.h>
#include <doodle_lib/sqlite_orm/orm/orm.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <boost/asio/experimental/coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/http.hpp>

#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <spdlog/spdlog.h>
#include <string>
#include <string_view>
#include <utility>

namespace doodle::http {

namespace sd2 = doodle::seedance2;

namespace {

void write_gateway_text_file(const FSys::path& in_path, std::string_view in_text) {
  if (auto l_parent = in_path.parent_path(); !l_parent.empty() && !FSys::exists(l_parent))
    FSys::create_directories(l_parent);
  FSys::ofstream l_file{in_path, std::ios::binary | std::ios::trunc};
  l_file.write(in_text.data(), static_cast<std::streamsize>(in_text.size()));
}

void write_gateway_json_file(const FSys::path& in_path, const nlohmann::json& in_json) {
  write_gateway_text_file(in_path, in_json.dump(2));
}

std::optional<uuid> try_from_uuid_str(const std::string& in_str) {
  uuid l_uuid{};
  std::istringstream l_stream{in_str};
  l_stream >> l_uuid;
  if (l_stream.fail()) return std::nullopt;
  return l_uuid;
}

void parse_sse_block(const std::string& in_block, std::string& out_event, std::string& out_data) {
  out_event.clear();
  out_data.clear();

  std::size_t l_start = 0;
  while (l_start <= in_block.size()) {
    auto l_end = in_block.find('\n', l_start);
    if (l_end == std::string::npos) l_end = in_block.size();
    std::string_view l_line{in_block.data() + l_start, l_end - l_start};
    if (!l_line.empty() && l_line.back() == '\r') l_line.remove_suffix(1);
    if (l_line.starts_with("event:")) {
      l_line.remove_prefix(6);
      if (!l_line.empty() && l_line.front() == ' ') l_line.remove_prefix(1);
      out_event.assign(l_line);
    } else if (l_line.starts_with("data:")) {
      l_line.remove_prefix(5);
      if (!l_line.empty() && l_line.front() == ' ') l_line.remove_prefix(1);
      if (!out_data.empty()) out_data.push_back('\n');
      out_data.append(l_line);
    }
    if (l_end == in_block.size()) break;
    l_start = l_end + 1;
  }
}

std::optional<nlohmann::json> parse_terminal_event(const std::string& in_block) {
  std::string l_event{};
  std::string l_data{};
  parse_sse_block(in_block, l_event, l_data);
  if (l_data.empty() || l_data == "[DONE]") return std::nullopt;
  nlohmann::json l_json{};
  try {
    l_json = nlohmann::json::parse(l_data);
  } catch (const nlohmann::json::exception&) {
    return std::nullopt;
  }
  if (!l_json.is_object()) return std::nullopt;

  std::string l_type = l_event;
  if (l_json.contains("type") && l_json.at("type").is_string()) l_type = l_json.at("type").get<std::string>();
  if (l_type != "response.completed" && l_type != "response.failed" && l_type != "response.incomplete")
    return std::nullopt;
  if (l_json.contains("response") && l_json.at("response").is_object()) return l_json.at("response");
  return l_json;
}

class ai_gateway_sse_body_t : public http_body_stream_t {
  using stream_type = boost::asio::experimental::generator<sse_event_t>;

  std::shared_ptr<ai_client_base> client_;
  stream_type stream_;
  gateway_billing_t billing_;
  uuid request_id_;
  std::string raw_response_;
  bool settled_{false};

 public:
  ai_gateway_sse_body_t(
      std::shared_ptr<ai_client_base> in_client, stream_type in_stream, gateway_billing_t in_billing, uuid in_request_id
  )
      : http_body_stream_t(),
        client_(std::move(in_client)),
        stream_(std::move(in_stream)),
        billing_(std::move(in_billing)),
        request_id_(std::move(in_request_id)) {}

  boost::asio::experimental::generator<std::string> next_chunk() override {
    return next_chunk_impl(boost::asio::any_io_executor{g_io_context().get_executor()}, this);
  }

 private:
  static boost::asio::experimental::generator<std::string> next_chunk_impl(
      boost::asio::any_io_executor in_executor, ai_gateway_sse_body_t* in_self
  ) {
    while (auto l_item = co_await in_self->stream_) {
      if (!std::holds_alternative<std::string>(l_item->data_)) continue;
      auto l_block = std::get<std::string>(std::move(l_item->data_));
      if (l_block.empty()) continue;
      in_self->raw_response_ += l_block;
      if (auto l_response = parse_terminal_event(l_block); l_response && !in_self->settled_) {
        in_self->settled_ = true;
        (void)co_await boost::asio::co_spawn(
            in_executor, settle_gateway_billing(in_self->billing_, *l_response), boost::asio::deferred
        );
      }
      co_yield std::move(l_block);
    }
    if (!in_self->raw_response_.empty())
      write_gateway_text_file(
          g_kitsu_ctx().get_ai_gateway_response_sse_file(in_self->request_id_), in_self->raw_response_
      );
    if (!in_self->settled_) {
      in_self->settled_ = true;
      (void)co_await boost::asio::co_spawn(
          in_executor, settle_gateway_billing(in_self->billing_, nlohmann::json::object()), boost::asio::deferred
      );
      SPDLOG_LOGGER_ERROR(
          g_logger_ctrl().get_http(), "网关上游流在终态事件前结束: person {} entity {}", in_self->billing_.person_id_,
          in_self->billing_.entity_id_
      );
    }
  }
};

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(ai_gateway_responses, post) {
  using namespace orm;
  const std::string l_entity_id_str{in_handle->req_header_["X-Doodle-Entity-Id"]};
  if (l_entity_id_str.empty()) {
    co_return make_gateway_error(
        boost::beast::http::status::bad_request, "missing_entity_id", "缺少请求头 X-Doodle-Entity-Id"
    );
  }
  const auto l_entity_id = try_from_uuid_str(l_entity_id_str);
  if (!l_entity_id.has_value()) {
    co_return make_gateway_error(
        boost::beast::http::status::bad_request, "invalid_entity_id", "请求头 X-Doodle-Entity-Id 不是合法 UUID"
    );
  }

  auto l_sql = get_sqlite_database();
  if (l_sql.uuid_to_id<entity>(*l_entity_id) == 0) {
    co_return make_gateway_error(
        boost::beast::http::status::forbidden, "entity_not_accessible", "实体不存在或没有访问权限"
    );
  }
  auto l_entity = l_sql.get_by_uuid<entity>(*l_entity_id);
  if (!person_.is_in_project(l_entity.project_id_)) {
    co_return make_gateway_error(
        boost::beast::http::status::forbidden, "entity_not_accessible", "实体不存在或没有访问权限"
    );
  }

  const uuid l_owner_id = person_.person_.uuid_id_;
  if (person_.person_.ai_studio_id_.is_nil()) {
    co_return make_gateway_error(
        boost::beast::http::status::bad_request, "ai_studio_not_configured", "触发人未关联 AI 工作室"
    );
  }
  auto l_studio = select(l_sql)
                      .columns(object<ai_studio>())
                      .from<ai_studio>()
                      .where(c(&ai_studio::uuid_id_) == person_.person_.ai_studio_id_)()
                      .to_optional();
  if (!l_studio.has_value()) {
    co_return make_gateway_error(
        boost::beast::http::status::bad_request, "ai_studio_not_configured", "AI 工作室不存在或已被删除"
    );
  }
  if (person_.person_.remaining_completion_tokens_ <= 0) {
    co_return make_gateway_error(
        boost::beast::http::status::too_many_requests, "insufficient_quota", "剩余 token 余额不足"
    );
  }

  auto l_body = in_handle->get_json();
  if (!l_body.is_object()) {
    co_return make_gateway_error(boost::beast::http::status::bad_request, "invalid_request", "请求体必须是 JSON 对象");
  }
  const uuid l_gateway_request_id = core_set::get_set().get_uuid();
  write_gateway_json_file(g_kitsu_ctx().get_ai_gateway_request_file(l_gateway_request_id), l_body);
  if (l_body.contains("previous_response_id") && !l_body.at("previous_response_id").is_null()) {
    co_return make_gateway_error(
        boost::beast::http::status::bad_request, "unsupported_parameter", "不支持 previous_response_id"
    );
  }

  const auto l_backend = l_body.at("backend").get<sd2::task_backend>();
  l_body.erase("backend");

  const bool l_stream        = l_body.at("stream").get<bool>();
  const std::string l_model  = l_body.at("model").get<std::string>();
  if (l_model.empty()) {
    co_return make_gateway_error(boost::beast::http::status::bad_request, "invalid_request", "缺少 model");
  }

  l_body["store"]  = false;
  l_body["stream"] = true;

  sd2::task l_client_task{};
  l_client_task.type_            = sd2::task_type::inference;
  l_client_task.backend_         = l_backend;
  l_client_task.user_id_         = l_owner_id;
  l_client_task.ai_studio_id_    = l_studio->uuid_id_;
  l_client_task.project_uuid_id_ = l_entity.project_id_;
  l_client_task.entity_id_       = l_entity.uuid_id_;
  l_client_task.model_name_      = l_model;
  l_client_task.data_request_    = std::move(l_body);
  l_client_task.archived_        = false;

  auto l_client = core_set::get_set().ai_client_factory_->get_client(l_client_task, *l_studio);

  gateway_billing_t l_billing{};
  l_billing.person_id_    = l_owner_id;
  l_billing.project_id_   = l_entity.project_id_;
  l_billing.entity_id_    = l_entity.uuid_id_;
  l_billing.ai_studio_id_ = l_studio->uuid_id_;
  l_billing.model_name_   = l_model;
  l_billing.stream_       = l_stream;
  l_billing.backend_      = l_backend;

  auto l_upstream         = l_client->run_infer_task(l_client_task);
  auto l_head             = co_await l_upstream.async_resume(boost::asio::use_awaitable);
  if (!l_head) {
    co_await settle_gateway_billing(l_billing, nlohmann::json::object());
    co_return make_gateway_error(boost::beast::http::status::bad_gateway, "upstream_error", "上游未返回响应");
  }

  if (!std::holds_alternative<sse_event_t::res_header>(l_head->data_)) {
    co_await settle_gateway_billing(l_billing, nlohmann::json::object());
    co_return make_gateway_error(boost::beast::http::status::bad_gateway, "upstream_error", "上游响应缺少状态头");
  }
  const auto l_res_header = std::get<sse_event_t::res_header>(std::move(l_head->data_));
  if (!l_res_header.status_.has_value() || !l_res_header.header_.has_value()) {
    co_await settle_gateway_billing(l_billing, nlohmann::json::object());
    co_return make_gateway_error(boost::beast::http::status::bad_gateway, "upstream_error", "上游响应缺少状态头");
  }
  const auto l_status = *l_res_header.status_;
  const std::string l_content_type{(*l_res_header.header_)[boost::beast::http::field::content_type]};
  if (static_cast<std::uint16_t>(l_status) < 200 || static_cast<std::uint16_t>(l_status) >= 300) {
    std::string l_error_body{};
    while (auto l_item = co_await l_upstream.async_resume(boost::asio::use_awaitable)) {
      if (std::holds_alternative<std::string>(l_item->data_)) l_error_body += std::get<std::string>(l_item->data_);
    }
    co_await settle_gateway_billing(l_billing, nlohmann::json::object());
    write_gateway_text_file(g_kitsu_ctx().get_ai_gateway_response_file(l_gateway_request_id), l_error_body);
    co_return std::make_unique<http_body_string_t>(
        std::move(l_error_body),
        l_content_type.empty() ? std::string_view{"application/json; charset=utf-8"} : std::string_view{l_content_type},
        l_status
    );
  }

  if (l_stream) {
    co_return std::make_unique<ai_gateway_sse_body_t>(
        l_client, std::move(l_upstream), std::move(l_billing), l_gateway_request_id
    );
  }

  const bool l_is_sse = l_content_type.find("text/event-stream") != std::string::npos;
  std::string l_raw{};
  std::optional<nlohmann::json> l_terminal{};
  while (auto l_item = co_await l_upstream.async_resume(boost::asio::use_awaitable)) {
    if (!std::holds_alternative<std::string>(l_item->data_)) continue;
    auto l_block = std::get<std::string>(std::move(l_item->data_));
    l_raw += l_block;
    if (l_is_sse) {
      if (auto l_response = parse_terminal_event(l_block)) l_terminal = std::move(*l_response);
    }
  }

  if (l_is_sse) {
    if (!l_terminal.has_value()) {
      co_await settle_gateway_billing(l_billing, nlohmann::json::object());
      if (!l_raw.empty())
        write_gateway_text_file(g_kitsu_ctx().get_ai_gateway_response_sse_file(l_gateway_request_id), l_raw);
      co_return make_gateway_error(boost::beast::http::status::bad_gateway, "upstream_error", "上游流在终态事件前结束");
    }
    auto l_response = std::move(*l_terminal);
    write_gateway_json_file(g_kitsu_ctx().get_ai_gateway_response_file(l_gateway_request_id), l_response);
    co_await settle_gateway_billing(l_billing, l_response);
    co_return std::make_unique<http_body_json_t>(std::move(l_response));
  }

  auto l_response = nlohmann::json::parse(l_raw);
  if (!l_response.is_object()) {
    co_await settle_gateway_billing(l_billing, nlohmann::json::object());
    co_return make_gateway_error(boost::beast::http::status::bad_gateway, "upstream_error", "上游响应不是合法 JSON");
  }
  write_gateway_json_file(g_kitsu_ctx().get_ai_gateway_response_file(l_gateway_request_id), l_response);
  co_await settle_gateway_billing(l_billing, l_response);
  co_return std::make_unique<http_body_json_t>(std::move(l_response));
}

}  // namespace doodle::http
