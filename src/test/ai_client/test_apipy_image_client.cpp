#include "test_apipy_image_client_route.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include "test_apipy_image_client.h"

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

constexpr std::string_view k_generations_target{"/v1/images/generations"};
constexpr std::string_view k_edits_target{"/v1/images/edits"};
constexpr std::string_view k_mock_image_url{"https://mock.local/image.png"};
constexpr std::string_view k_mock_request_id{"mock-req-1"};
constexpr std::string_view k_png_b64{
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP4z8DwHwAFAAH/VscvDQAAAABJRU5ErkJggg=="
};

http_response_t make_response(boost::beast::http::status in_status, nlohmann::json in_body) {
  http_response_t l_res{};
  l_res.result_ = in_status;
  l_res.body_   = std::move(in_body);
  return l_res;
}

http_response_t make_image_ok(std::string in_url) {
  return make_response(
      boost::beast::http::status::ok,
      nlohmann::json{
          {"created", 1765764000},
          {"data", nlohmann::json::array({{{"url", std::move(in_url)}}})},
          {"usage", {{"input_tokens", 848}, {"output_tokens", 196}, {"total_tokens", 1044}}},
      }
  );
}

http_response_t make_b64_ok() {
  return make_response(
      boost::beast::http::status::ok,
      nlohmann::json{
          {"created", 1765764000},
          {"data", nlohmann::json::array({{{"b64_json", std::string{k_png_b64}}}})},
          {"usage", {{"input_tokens", 848}, {"output_tokens", 196}, {"total_tokens", 1044}}},
      }
  );
}

http_response_t make_api_error(boost::beast::http::status in_status, std::string in_code) {
  return make_response(
      in_status,
      nlohmann::json{
          {"error", {{"message", "mock error"}, {"type", "invalid_request_error"}, {"code", std::move(in_code)}}}
      }
  );
}

ai_run make_task(
    ai_run_type in_type, nlohmann::json in_request
) {
  ai_run l_task{};
  l_task.type_         = in_type;
  l_task.backend_      = ai_backend::apipy_image;
  l_task.status_       = ai_run_status::preparing;
  l_task.data_request_ = std::move(in_request);
  return l_task;
}

nlohmann::json make_image_request() {
  return nlohmann::json{
      {"model", "gpt-image-2"},
      {"prompt", "mock prompt"},
      {"imageSize", "1024x1024"},
      {"quality", "medium"},
  };
}

http_response_t make_file_ok() {
  http_response_t l_res{};
  l_res.result_ = boost::beast::http::status::ok;
  l_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-image.png"}};
  return l_res;
}

test_apipy_image_client_t make_client() {
  return test_apipy_image_client_t{};
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_apipy_image_client, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["submit_url_ok"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_image_ok(std::string{k_mock_image_url})}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::succeeded, "url 响应时状态不是 succeeded: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_files_.size() == 1, "url 响应未记录图片 URL");
    DOODLE_CHICK(l_res.result_files_.front() == k_mock_image_url, "图片 URL 不匹配: {}", l_res.result_files_.front());
    DOODLE_CHICK(l_res.input_tokens_ == 848, "input_tokens 不匹配: {}", l_res.input_tokens_);
    DOODLE_CHICK(l_res.output_tokens_ == 196, "output_tokens 不匹配: {}", l_res.output_tokens_);
    DOODLE_CHICK(l_res.total_tokens_ == 1044, "total_tokens 不匹配: {}", l_res.total_tokens_);
  });

  l_result["submit_url_downloaded"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_image_ok(std::string{k_mock_image_url})}
    );
    http_response_t l_file_res{};
    l_file_res.result_ = boost::beast::http::status::ok;
    l_file_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-image.png"}};
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {l_file_res});

    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::succeeded, "url 响应时状态不是 succeeded: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_client.download_sender()->received().empty(), "url 响应时未经过下载 sender");
  });

  l_result["submit_b64_ok"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_generations_target}, {make_b64_ok()});
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::succeeded, "b64 响应时状态不是 succeeded: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_file_paths_.size() == 1, "b64 响应未落盘");
    const auto& l_path = l_res.result_file_paths_.front();
    DOODLE_CHICK(FSys::exists(l_path), "b64 落盘文件不存在: {}", l_path.generic_string());
    DOODLE_CHICK(FSys::file_size(l_path) > 0, "b64 落盘文件为空: {}", l_path.generic_string());
    boost::system::error_code l_ec{};
    FSys::remove(l_path, l_ec);
  });

  l_result["submit_multiple_outputs"] = run_case([&] {
    auto l_client = make_client();
    auto l_body   = make_b64_ok();
    auto& l_data  = std::get<nlohmann::json>(l_body.body_).at("data");
    l_data.push_back({{"b64_json", std::string{"data:image/png;base64,"} + std::string{k_png_b64}}});
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_generations_target}, {l_body});
    const auto l_res = await_sync(l_client.submit_task(make_task(ai_run_type::picture, make_image_request())));
    DOODLE_CHICK(l_res.result_file_paths_.size() == 2 && l_res.result_file_paths_[0] != l_res.result_file_paths_[1],
                 "多图响应未生成两个独立文件");
    for (const auto& l_path : l_res.result_file_paths_) {
      DOODLE_CHICK(FSys::file_size(l_path) > 0, "输出为空");
      FSys::remove(l_path);
    }
    for (const auto& l_item : l_res.data_response_.at("data"))
      DOODLE_CHICK(!l_item.contains("b64_json"), "多图响应残留 b64_json");
  });

  l_result["submit_b64_stripped"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_generations_target}, {make_b64_ok()});
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    const auto& l_item = l_res.data_response_.at("data").at(0);
    DOODLE_CHICK(!l_item.contains("b64_json"), "data_response_ 里的 b64_json 未被剥离");
    if (!l_res.result_file_paths_.empty()) {
      boost::system::error_code l_ec{};
      FSys::remove(l_res.result_file_paths_.front(), l_ec);
    }
  });

  l_result["submit_b64_data_uri"] = run_case([&] {
    auto l_client = make_client();
    auto l_body    = make_response(
        boost::beast::http::status::ok,
        nlohmann::json{
               {"data", nlohmann::json::array(
                            {{{"b64_json", std::string{"data:image/png;base64,"} + std::string{k_png_b64}}}}
                        )},
        }
    );
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_generations_target}, {l_body});
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::succeeded, "data URI 响应时状态不是 succeeded: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_file_paths_.size() == 1, "data URI 响应未落盘");
    boost::system::error_code l_ec{};
    FSys::remove(l_res.result_file_paths_.front(), l_ec);
  });

  l_result["submit_empty_data"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_response(boost::beast::http::status::ok, nlohmann::json{{"data", nlohmann::json::array()}})}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "空 data 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["submit_401"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_api_error(boost::beast::http::status::unauthorized, "invalid_api_key")}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "401 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_res.need_retry_, "401 时不应标记 need_retry");
  });

  l_result["submit_429"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_api_error(boost::beast::http::status::too_many_requests, "rate_limit_exceeded")}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "429 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.need_retry_, "429 时应标记 need_retry");
  });

  l_result["submit_x_request_id"] = run_case([&] {
    auto l_client = make_client();
    auto l_body    = make_image_ok(std::string{k_mock_image_url});
    l_body.header_.set("x-request-id", std::string{k_mock_request_id});
    l_client.main_sender()->add_rule(boost::beast::http::verb::post, std::string{k_generations_target}, {l_body});
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {make_file_ok()});
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_type::picture, make_image_request()))
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_request_id, "task_id 未取到 x-request-id: {}", l_res.task_id_);
  });

  l_result["submit_video_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(
        l_client.submit_task(make_task(ai_run_type::video, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "视频任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(
        l_client.main_sender()->received().empty(), "视频任务不应发出网络请求"
    );
  });

  l_result["submit_inference_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(
        l_client.submit_task(make_task(ai_run_type::inference, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "推理任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "推理任务不应发出网络请求");
  });

  l_result["submit_request_body"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_image_ok(std::string{k_mock_image_url})}
    );
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {make_file_ok()});
    await_sync(l_client.submit_task(make_task(ai_run_type::picture, make_image_request())));

    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(!l_received.empty(), "未捕获到提交请求");
    const auto& l_body = std::get<nlohmann::json>(l_received.front().body_);
    DOODLE_CHICK(l_body.contains("model"), "请求体缺少 model");
    DOODLE_CHICK(l_body.contains("prompt"), "请求体缺少 prompt");
    DOODLE_CHICK(l_body.contains("size"), "请求体缺少 size");
    DOODLE_CHICK(l_body.value("size", std::string{}) == "1024x1024", "size 不匹配: {}", l_body.value("size", ""));
    DOODLE_CHICK(!l_body.contains("n"), "请求体不应包含 n 字段");
  });

  l_result["submit_no_response_format"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_image_ok(std::string{k_mock_image_url})}
    );
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {make_file_ok()});
    await_sync(l_client.submit_task(make_task(ai_run_type::picture, make_image_request())));
    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(!l_body.contains("response_format"), "官转模型请求体不应包含 response_format");
  });

  l_result["edit_missing_reference_fails"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["images"] = nlohmann::json::array({"/api/seedance2/pictures/00000000-0000-0000-0000-000000000001.png"});
    bool l_threw   = false;
    try {
      await_sync(l_client.submit_task(make_task(ai_run_type::picture, std::move(l_request))));
    } catch (const std::exception&) {
      l_threw = true;
    }
    DOODLE_CHICK(l_threw, "参考图不存在时应抛异常");
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "参考图加载失败时不应发出网络请求");
  });

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
