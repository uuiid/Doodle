#include "test_seedance2_client_route.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include "test_seedance2_client.h"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/use_future.hpp>

#include <functional>

namespace doodle::http {

namespace {

class case_result_t {
 public:
  bool pass_{false};
  std::string detail_{};

  friend void to_json(nlohmann::json& j, const case_result_t& p) {
    j = nlohmann::json{{"pass", p.pass_}, {"detail", p.detail_}};
  }
};

case_result_t run_case(const std::function<void()>& in_case) {
  case_result_t l_result{.pass_ = true};
  try {
    in_case();
  } catch (const std::exception& e) {
    l_result.pass_   = false;
    l_result.detail_ = e.what();
  }
  return l_result;
}

template <typename T>
T await_sync(boost::asio::awaitable<T>&& in_awaitable) {
  return boost::asio::co_spawn(g_io_context(), std::move(in_awaitable), boost::asio::use_future).get();
}

void await_sync(boost::asio::awaitable<void>&& in_awaitable) {
  boost::asio::co_spawn(g_io_context(), std::move(in_awaitable), boost::asio::use_future).get();
}

constexpr std::string_view k_submit_target{"/api/v3/contents/generations/tasks"};
constexpr std::string_view k_mock_task_id{"cgt-mock-task-1"};
constexpr std::string_view k_mock_video_url{"https://mock.local/video.mp4"};
constexpr std::string_view k_mock_ip{"203.0.113.7"};
constexpr std::string_view k_retryable_message{"timeout while fetching resource"};

http_response_t make_response(boost::beast::http::status in_status, nlohmann::json in_body) {
  http_response_t l_res{};
  l_res.result_ = in_status;
  l_res.body_   = std::move(in_body);
  return l_res;
}

http_response_t make_submit_ok() {
  return make_response(boost::beast::http::status::ok, nlohmann::json{{"id", std::string{k_mock_task_id}}});
}

http_response_t make_ark_error(boost::beast::http::status in_status, std::string in_code, std::string in_message) {
  return make_response(
      in_status,
      nlohmann::json{
          {"error", {{"code", std::move(in_code)}, {"message", std::move(in_message)}, {"type", "MockError"}}}
      }
  );
}

http_response_t make_ip_ok() {
  return make_response(boost::beast::http::status::ok, std::string{k_mock_ip} + "\n");
}

http_response_t make_query_response(std::string_view in_status) {
  nlohmann::json l_body{
      {"id", std::string{k_mock_task_id}},
      {"model", "doubao-seedance-2-0-260128"},
      {"status", std::string{in_status}},
      {"content", nullptr},
      {"error", nullptr},
      {"created_at", 1765764000},
  };
  if (in_status == "succeeded") {
    l_body["content"] = nlohmann::json{{"video_url", std::string{k_mock_video_url}}};
    l_body["usage"]   = nlohmann::json{{"completion_tokens", 12345}, {"total_tokens", 12345}};
  }
  if (in_status == "failed")
    l_body["error"] = nlohmann::json{{"code", "OutputVideoSensitiveContentDetected"}, {"message", "mock failed"}};
  return make_response(boost::beast::http::status::ok, std::move(l_body));
}

doodle::seedance2::task make_task(doodle::seedance2::task_status in_status, std::string in_task_id = {}) {
  doodle::seedance2::task l_task{};
  l_task.type_         = doodle::seedance2::task_type::video;
  l_task.backend_      = doodle::seedance2::task_backend::seedance2;
  l_task.status_       = in_status;
  l_task.task_id_      = std::move(in_task_id);
  l_task.model_name_   = "doubao-seedance-2-0-260128";
  l_task.data_request_ = nlohmann::json{
      {"model", "doubao-seedance-2-0-260128"},
      {"content", nlohmann::json::array({{{"type", "text"}, {"text", "mock prompt"}}})},
      {"resolution", "720p"},
      {"ratio", "16:9"},
      {"duration", 5},
      {"watermark", false},
  };
  return l_task;
}

test_seedance2_client_t make_client() {
  test_seedance2_client_t l_client{};
  l_client.ip_sender()->add_rule(boost::beast::http::verb::get, "/ip", {make_ip_ok()});
  return l_client;
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_seedance2_client, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["submit_ok"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_submit_target}, {make_submit_ok()});

    auto l_res = await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing)));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "提交成功时状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_task_id, "提交成功时 task_id 不匹配: {}", l_res.task_id_);
    DOODLE_CHICK(!l_client.ip_sender()->received().empty(), "提交时未经过 ip sender");
    DOODLE_CHICK(!l_client.main_sender()->received().empty(), "提交时未经过主 sender");
  });

  l_result["submit_unauthorized"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_submit_target},
        {make_ark_error(boost::beast::http::status::unauthorized, "AuthenticationError", "The API key is invalid.")}
    );

    auto l_res = await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing)));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "401 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_res.need_retry_, "401 时不应标记 need_retry");
  });

  l_result["submit_rate_limited"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_submit_target},
        {make_ark_error(
            boost::beast::http::status::too_many_requests, "RateLimitExceeded.EndpointRPMExceeded",
            "RPM limit exceeded."
        )}
    );

    auto l_res = await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing)));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "429 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_res.need_retry_, "429 的错误文案不含重试关键字时不应标记 need_retry");
  });

  l_result["submit_retryable_error"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_submit_target},
        {make_ark_error(boost::beast::http::status::bad_request, "InvalidParameter", std::string{k_retryable_message})}
    );

    auto l_res = await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing)));
    DOODLE_CHICK(l_res.need_retry_, "错误文案包含重试关键字时应标记 need_retry");
  });

  l_result["submit_network_error"] = run_case([&] {
    auto l_client = make_client();
    http_response_t l_network_error{};
    l_network_error.result_ = boost::beast::http::status::ok;
    l_network_error.body_   = nlohmann::json::object();
    l_network_error.error_  = "模拟网络中断";
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_submit_target}, {l_network_error});

    auto l_res = await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing)));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "网络失败时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["submit_request_body"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_submit_target}, {make_submit_ok()});

    await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing)));

    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(!l_received.empty(), "未捕获到提交请求");
    const auto& l_body = std::get<nlohmann::json>(l_received.front().body_);
    DOODLE_CHICK(l_body.contains("model"), "提交请求体缺少 model");
    DOODLE_CHICK(l_body.contains("content") && l_body.at("content").is_array(), "提交请求体缺少 content 数组");
  });

  l_result["query_running"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_submit_target}, {make_query_response("running")}
    );
    auto l_res = await_sync(
        l_client.query_task(make_task(doodle::seedance2::task_status::queued, std::string{k_mock_task_id}))
    );
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::running, "查询 running 时状态不是 running: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_succeeded"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_submit_target}, {make_query_response("succeeded")}
    );
    auto l_res = await_sync(
        l_client.query_task(make_task(doodle::seedance2::task_status::queued, std::string{k_mock_task_id}))
    );
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::succeeded, "查询成功时状态不是 succeeded: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_files_.size() == 1, "查询成功时未取到视频 URL");
    DOODLE_CHICK(l_res.result_files_.front() == k_mock_video_url, "视频 URL 不匹配: {}", l_res.result_files_.front());
    DOODLE_CHICK(l_res.completion_tokens_ == 12345, "completion_tokens 不匹配: {}", l_res.completion_tokens_);
  });

  l_result["query_null_error"] = run_case([&] {
    auto l_client = make_client();
    nlohmann::json l_body{
        {"id", std::string{k_mock_task_id}},
        {"status", "queued"},
        {"content", nullptr},
        {"error", nullptr},
    };
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_submit_target},
        {make_response(boost::beast::http::status::ok, std::move(l_body))}
    );
    auto l_res = await_sync(
        l_client.query_task(make_task(doodle::seedance2::task_status::queued, std::string{k_mock_task_id}))
    );
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "error 为 null 时状态不应改变: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_res.need_retry_, "error 为 null 时不应标记 need_retry");
  });

  l_result["query_failed"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_submit_target}, {make_query_response("failed")}
    );
    auto l_res = await_sync(
        l_client.query_task(make_task(doodle::seedance2::task_status::queued, std::string{k_mock_task_id}))
    );
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "查询失败时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["cancel_ok"] = run_case([&] {
    auto l_client = make_client();
    http_response_t l_ok{};
    l_ok.result_ = boost::beast::http::status::ok;
    l_ok.body_   = std::string{};
    l_client.main_sender()->add_rule(boost::beast::http::verb::delete_, std::string{k_submit_target}, {l_ok});
    await_sync(l_client.cancel_task(std::string{k_mock_task_id}));
  });

  l_result["submit_draft_task_passthrough"] = run_case([&] {
    auto l_client = make_client();
    l_client.ip_sender()->add_rule(
        boost::beast::http::verb::get, "/ip", {make_response(boost::beast::http::status::ok, std::string{k_mock_ip})}
    );
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_submit_target}, {make_submit_ok()});

    auto l_task          = make_task(doodle::seedance2::task_status::preparing);
    l_task.data_request_ = nlohmann::json{
        {"model", "doubao-seedance-2-5-pro"},
        {"content",
         nlohmann::json::array(
             {{{"type", "text"}, {"text", "基于样片继续"}},
                     {{"type", "draft_task"}, {"draft_task", {{"id", "cgt-20261109154702-oyf6i"}}}}}
         )},
        {"omni_reference_task_type", "extend"},
        {"draft", true},
    };

    await_sync(l_client.submit_task(l_task));

    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(
        l_body.value("omni_reference_task_type", std::string{}) == "extend", "omni_reference_task_type 未透传"
    );
    DOODLE_CHICK(l_body.value("draft", false), "draft 未透传");
    DOODLE_CHICK(!l_body.contains("ratio"), "未传的 ratio 不应被凭空补上");
    DOODLE_CHICK(!l_body.contains("duration"), "未传的 duration 不应被凭空补上");
    DOODLE_CHICK(!l_body.contains("generate_audio"), "未传的 generate_audio 不应被凭空补上");
    DOODLE_CHICK(!l_body.contains("watermark"), "未传的 watermark 不应被凭空补上");

    const auto& l_content = l_body.at("content");
    DOODLE_CHICK(l_content.size() == 2, "content 项数不匹配: {}", l_content.size());
    DOODLE_CHICK(l_content.at(1).at("type") == "draft_task", "draft_task 项类型丢失");
    DOODLE_CHICK(
        l_content.at(1).at("draft_task").value("id", std::string{}) == "cgt-20261109154702-oyf6i",
        "draft_task.id 未透传"
    );
    DOODLE_CHICK(!l_content.at(1).contains("role"), "draft_task 项不应被补上 role");
  });

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
