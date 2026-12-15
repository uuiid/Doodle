#include "test_kmt_image_client_route.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include "test_kmt_image_client.h"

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

constexpr std::string_view k_generations_target{"/v1/images/generations"};
constexpr std::string_view k_tasks_target{"/v1/images/tasks/"};
constexpr std::string_view k_mock_task_id{"imgt_mock_1"};
constexpr std::string_view k_mock_image_url{"https://mock.local/result.png"};

http_response_t make_response(boost::beast::http::status in_status, nlohmann::json in_body) {
  http_response_t l_res{};
  l_res.result_ = in_status;
  l_res.body_   = std::move(in_body);
  return l_res;
}

http_response_t make_submit_async_ok() {
  return make_response(
      boost::beast::http::status::ok,
      nlohmann::json{{"id", std::string{k_mock_task_id}}, {"status", "queued"}}
  );
}

http_response_t make_task_response(std::string_view in_status, bool in_with_data) {
  nlohmann::json l_body{{"id", std::string{k_mock_task_id}}, {"status", std::string{in_status}}};
  if (in_with_data) l_body["data"] = nlohmann::json::array({{{"url", std::string{k_mock_image_url}}}});
  return make_response(boost::beast::http::status::ok, std::move(l_body));
}

http_response_t make_kmt_error(boost::beast::http::status in_status, std::string in_message) {
  return make_response(
      in_status,
      nlohmann::json{
          {"error", {{"message", std::move(in_message)}, {"type", "invalid_request_error"}, {"code", ""}}}
      }
  );
}

http_response_t make_file_ok() {
  http_response_t l_res{};
  l_res.result_ = boost::beast::http::status::ok;
  l_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-image.png"}};
  return l_res;
}

nlohmann::json make_image_request() {
  return nlohmann::json{
      {"model", "gpt-image-2"},
      {"prompt", "mock prompt"},
      {"imageSize", "1K"},
  };
}

doodle::seedance2::task make_task(
    doodle::seedance2::task_status in_status, doodle::seedance2::task_type in_type, std::string in_task_id = {}
) {
  doodle::seedance2::task l_task{};
  l_task.type_         = in_type;
  l_task.backend_      = doodle::seedance2::task_backend::kmt_image;
  l_task.status_       = in_status;
  l_task.task_id_      = std::move(in_task_id);
  l_task.model_name_   = "gpt-image-2";
  l_task.data_request_ = make_image_request();
  return l_task;
}

test_kmt_image_client_t make_client() {
  test_kmt_image_client_t l_client{};
  l_client.set_token("mock-token");
  return l_client;
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_kmt_image_client, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["submit_queued"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_submit_async_ok()}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::picture)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "异步提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_task_id, "task_id 不匹配: {}", l_res.task_id_);
  });

  l_result["submit_request_body"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_submit_async_ok()}
    );
    await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::picture)
    ));
    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(l_body.value("async", false), "请求体未带 async=true");
    DOODLE_CHICK(l_body.value("response_format", std::string{}) == "url", "请求体未带 response_format=url");
    DOODLE_CHICK(l_body.value("model", std::string{}) == "gpt-image-2", "model 不匹配");
    DOODLE_CHICK(l_body.value("size", std::string{}) == "1K", "size 不匹配: {}", l_body.value("size", ""));
  });

  l_result["submit_401"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_kmt_error(boost::beast::http::status::unauthorized, "无效的令牌")}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::picture)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "401 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_res.need_retry_, "401 时不应标记 need_retry");
  });

  l_result["submit_429"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_kmt_error(boost::beast::http::status::too_many_requests, "您已达到请求数限制")}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::picture)
    ));
    DOODLE_CHICK(l_res.need_retry_, "429 时应标记 need_retry");
  });

  l_result["submit_503"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_kmt_error(boost::beast::http::status::service_unavailable, "分组下模型无可用渠道")}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::picture)
    ));
    DOODLE_CHICK(l_res.need_retry_, "503 时应标记 need_retry");
  });

  l_result["submit_video_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "视频任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "视频任务不应发出网络请求");
  });

  l_result["submit_inference_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::inference)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "推理任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "推理任务不应发出网络请求");
  });

  l_result["query_queued"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target}, {make_task_response("queued", false)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::running, "queued 应映射为 running: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_in_progress"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target}, {make_task_response("in_progress", false)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::running, "in_progress 应映射为 running: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_completed"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target}, {make_task_response("completed", true)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::succeeded, "completed 应映射为 succeeded: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_files_.size() == 1, "completed 未取到图片 url");
    DOODLE_CHICK(l_res.result_files_.front() == k_mock_image_url, "图片 url 不匹配: {}", l_res.result_files_.front());
    DOODLE_CHICK(l_res.completion_tokens_ == 600, "计费点数不匹配: {}", l_res.completion_tokens_);
  });

  l_result["query_completed_no_url"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target}, {make_task_response("completed", false)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "completed 但没有 url 时应判为 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.completion_tokens_ == 0, "无 url 时不应计费: {}", l_res.completion_tokens_);
  });

  l_result["query_failed"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target}, {make_task_response("failed", false)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "failed 应映射为 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.completion_tokens_ == 0, "失败不应计费: {}", l_res.completion_tokens_);
  });

  l_result["query_target_contains_id"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target}, {make_task_response("queued", false)}
    );
    await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(!l_client.main_sender()->received().empty(), "查询未发出请求");
    const auto& l_target = l_client.main_sender()->received().front().target_;
    DOODLE_CHICK(
        l_target == std::string{k_tasks_target} + std::string{k_mock_task_id}, "查询路径不匹配: {}", l_target
    );
  });

  l_result["download_result"] = run_case([&] {
    auto l_client = make_client();
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {make_file_ok()});
    ai_client_base::run_task_result_t l_data{};
    l_data.result_files_.push_back(std::string{k_mock_image_url});
    await_sync(l_client.download_result(l_data));
    DOODLE_CHICK(l_data.result_file_paths_.size() == 1, "下载未记录文件路径");
    DOODLE_CHICK(!l_client.download_sender()->received().empty(), "下载未经过 download sender");
  });

  l_result["query_500_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kmt_error(boost::beast::http::status::internal_server_error, "偶发 500")}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "500 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.need_retry_, "500 时应标记 need_retry");
  });

  l_result["query_502_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kmt_error(boost::beast::http::status::bad_gateway, "持续 502")}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(l_res.need_retry_, "502 时应标记 need_retry");
  });

  l_result["query_504_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kmt_error(boost::beast::http::status::gateway_timeout, "504 超时")}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
            std::string{k_mock_task_id}
        )
    ));
    DOODLE_CHICK(l_res.need_retry_, "504 时应标记 need_retry");
  });

  l_result["query_400_not_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kmt_error(boost::beast::http::status::bad_request, "模型不存在")}
    );
    bool l_threw = false;
    try {
      await_sync(l_client.query_task(
          make_task(
              doodle::seedance2::task_status::queued, doodle::seedance2::task_type::picture,
              std::string{k_mock_task_id}
          )
      ));
    } catch (const std::exception&) {
      l_threw = true;
    }
    DOODLE_CHICK(l_threw, "400 时应抛异常(不可重试)");
  });

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
