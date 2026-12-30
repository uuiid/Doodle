#include "test_kling_client_route.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include "test_kling_client.h"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/use_future.hpp>

#include <functional>
#include <optional>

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

constexpr std::string_view k_text_target{"/text-to-video/kling-4.5-preview"};
constexpr std::string_view k_image_target{"/image-to-video/kling-4.5-preview"};
constexpr std::string_view k_draft_target{"/draft-to-video/kling-4.5-preview"};
constexpr std::string_view k_tasks_target{"/tasks"};
constexpr std::string_view k_mock_task_id{"893605946402811985"};
constexpr std::string_view k_mock_draft_id{"959936926239691806"};
constexpr std::string_view k_mock_video_url{"https://files.example.com/video.mp4?signature=example"};
constexpr std::string_view k_mock_ip{"203.0.113.7"};

http_response_t make_response(boost::beast::http::status in_status, nlohmann::json in_body) {
  http_response_t l_res{};
  l_res.result_ = in_status;
  l_res.body_   = std::move(in_body);
  return l_res;
}

http_response_t make_create_ok(std::string_view in_id = k_mock_task_id) {
  return make_response(
      boost::beast::http::status::ok,
      nlohmann::json{
          {"code", 0},
          {"message", ""},
          {"request_id", "req-create"},
          {"data",
           {{"id", std::string{in_id}},
            {"status", "submitted"},
            {"create_time", 1781080778802LL},
            {"update_time", 1781080794151LL},
            {"external_id", ""}}},
      }
  );
}

http_response_t make_kling_error(int in_code, std::string in_message, boost::beast::http::status in_status) {
  return make_response(
      in_status,
      nlohmann::json{
          {"code", in_code}, {"message", std::move(in_message)}, {"request_id", "req-error"}
      }
  );
}

nlohmann::json make_task_item(
    std::string_view in_status, bool in_with_video, std::optional<std::string> in_duration = std::string{"5"},
    bool in_numeric_duration = false
) {
  nlohmann::json l_item{
      {"id", std::string{k_mock_task_id}},
      {"status", std::string{in_status}},
      {"message", ""},
      {"create_time", 1795572000000LL},
      {"update_time", 1795572096000LL},
      {"external_id", ""},
  };
  if (in_with_video) {
    l_item["outputs"] = nlohmann::json::array(
        {nlohmann::json{
             {"type", "video"},
             {"id", std::string{k_mock_draft_id}},
             {"url", std::string{k_mock_video_url}},
             {"duration", "5"},
             {"expires_at", 1796781696000LL},
         }}
    );
  }
  if (in_duration.has_value()) {
    l_item["usage"] = nlohmann::json{{"input_duration", "0"}};
    if (in_numeric_duration)
      l_item["usage"]["output_duration"] = std::stod(*in_duration);
    else
      l_item["usage"]["output_duration"] = *in_duration;
  }
  return l_item;
}

http_response_t make_query_ok(nlohmann::json in_data) {
  return make_response(
      boost::beast::http::status::ok,
      nlohmann::json{
          {"code", 0}, {"message", ""}, {"request_id", "req-query"}, {"data", std::move(in_data)}
      }
  );
}

http_response_t make_file_ok() {
  http_response_t l_res{};
  l_res.result_ = boost::beast::http::status::ok;
  l_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-video.mp4"}};
  return l_res;
}

nlohmann::json make_text_request() {
  return nlohmann::json{
      {"model", "kling-4.5-preview"},
      {"content", nlohmann::json::array({{{"type", "text"}, {"text", "A cat walks on grass."}}})},
      {"resolution", "1080p"},
      {"ratio", "16:9"},
      {"duration", 5},
  };
}

nlohmann::json make_image_request() {
  return nlohmann::json{
      {"model", "kling-4.5-preview"},
      {"content",
       nlohmann::json::array(
           {
               nlohmann::json{{"type", "text"}, {"text", "first prompt"}},
               nlohmann::json{
                   {"type", "image_url"},
                   {"role", "first_frame"},
                   {"image_url", {{"url", "/api/seedance2/pictures/first.png"}}},
               },
               nlohmann::json{
                   {"type", "image_url"},
                   {"role", "last_frame"},
                   {"image_url", {{"url", "https://cdn.example.com/last.png"}}},
               },
           }
       )},
      {"resolution", "480p"},
      {"duration", 10},
  };
}

nlohmann::json make_draft_request(std::string in_resolution = {}) {
  nlohmann::json l_req{
      {"model", "kling-4.5-preview"},
      {"content", nlohmann::json::array(
                      {nlohmann::json{
                          {"type", "draft_task"},
                          {"draft_task", {{"id", std::string{k_mock_draft_id}}}},
                      }}
                  )},
  };
  if (!in_resolution.empty()) l_req["resolution"] = std::move(in_resolution);
  return l_req;
}

ai_run make_task(
    ai_run_status in_status, nlohmann::json in_request, std::string in_task_id = {}
) {
  ai_run l_task{};
  l_task.type_         = ai_run_type::video;
  l_task.backend_      = ai_backend::kling;
  l_task.status_       = in_status;
  l_task.provider_task_id_      = std::move(in_task_id);
  l_task.model_name_   = "kling-4.5-preview";
  l_task.data_request_ = std::move(in_request);
  return l_task;
}

test_kling_client_t make_client() {
  test_kling_client_t l_client{};
  l_client.set_token("mock-token");
  return l_client;
}

bool collect_throws(test_kling_client_t& in_client, const nlohmann::json& in_request) {
  try {
    (void)in_client.collect_request_info(in_request);
  } catch (const std::exception&) {
    return true;
  }
  return false;
}

bool await_throws(std::function<void()> in_fn) {
  try {
    in_fn();
  } catch (const std::exception&) {
    return true;
  }
  return false;
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_kling_client, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["submit_text_to_video_target_and_body"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target}, {make_create_ok()}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::queued, "提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_task_id, "task id 不匹配: {}", l_res.task_id_);
    DOODLE_CHICK(!l_res.need_retry_, "成功后不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("code", -1) == 0, "原始响应未保留: {}", l_res.data_response_.dump());
    DOODLE_CHICK(!l_client.main_sender()->received().empty(), "提交未发出请求");
    const auto& l_req = l_client.main_sender()->received().front();
    DOODLE_CHICK(l_req.method_ == boost::beast::http::verb::post, "提交方法不是 POST");
    DOODLE_CHICK(l_req.target_ == k_text_target, "文生视频 path 不匹配: {}", l_req.target_);
    DOODLE_CHICK(
        std::string{l_req.header_[boost::beast::http::field::authorization]} == "Bearer mock-token",
        "Authorization 头不匹配"
    );
    DOODLE_CHICK(
        std::string{l_req.header_[boost::beast::http::field::content_type]} == "application/json",
        "Content-Type 头不匹配"
    );
    const auto& l_body = std::get<nlohmann::json>(l_req.body_);
    DOODLE_CHICK(l_body.value("prompt", std::string{}) == "A cat walks on grass.", "prompt 不匹配");
    DOODLE_CHICK(!l_body.contains("model"), "上游请求体不应包含 model 字段");
    const auto& l_settings = l_body.at("settings");
    DOODLE_CHICK(l_settings.value("resolution", std::string{}) == "1080p", "resolution 不匹配");
    DOODLE_CHICK(l_settings.value("aspect_ratio", std::string{}) == "16:9", "aspect_ratio 不匹配");
    DOODLE_CHICK(l_settings.value("duration", 0) == 5, "duration 不匹配");
    DOODLE_CHICK(!l_settings.contains("prompt_mode"), "不应发送 prompt_mode");
    DOODLE_CHICK(!l_body.contains("options"), "未传 watermark 时不应发送 options");
    DOODLE_CHICK(l_client.ip_sender()->received().empty(), "文生视频不应请求 IP");
  });

  l_result["submit_text_prompt_joined_without_defaults"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target}, {make_create_ok()}
    );
    auto l_request = nlohmann::json{
        {"model", "kling-4.5-preview"},
        {"content",
         nlohmann::json::array(
             {nlohmann::json{{"type", "text"}, {"text", "line one"}},
              nlohmann::json{{"type", "text"}, {"text", "line two"}}}
         )},
    };
    await_sync(l_client.submit_task(make_task(ai_run_status::preparing, l_request)));
    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(l_body.value("prompt", std::string{}) == "line one\nline two", "多段文本拼接不匹配");
    DOODLE_CHICK(!l_body.contains("settings"), "未传可选字段时不应补 settings 默认值");
    DOODLE_CHICK(!l_body.contains("options"), "未传 watermark 时不应补 options");
  });

  l_result["submit_text_watermark_options"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target}, {make_create_ok()}
    );
    auto l_request = make_text_request();
    l_request["watermark"] = true;
    await_sync(l_client.submit_task(make_task(ai_run_status::preparing, l_request)));
    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(
        l_body.at("options").at("watermark_info").value("enabled", false), "watermark 未映射到 options.watermark_info.enabled"
    );
  });

  l_result["submit_image_to_video_signed"] = run_case([&] {
    auto l_client = make_client();
    l_client.set_url_sign_secret("test-secret");
    l_client.ip_sender()->add_rule(
        boost::beast::http::verb::get, "/ip",
        {make_response(boost::beast::http::status::ok, std::string{k_mock_ip})}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::queued, "图生视频提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    const auto& l_req = l_client.main_sender()->received().front();
    DOODLE_CHICK(l_req.target_ == k_image_target, "图生视频 path 不匹配: {}", l_req.target_);
    const auto& l_body = std::get<nlohmann::json>(l_req.body_);
    DOODLE_CHICK(!l_body.contains("model"), "上游请求体不应包含 model 字段");
    DOODLE_CHICK(!l_body.contains("prompt"), "上游请求体不应有顶层 prompt");
    const auto& l_contents = l_body.at("contents");
    DOODLE_CHICK(l_contents.size() == 3, "contents 数量不匹配: {}", l_contents.size());
    DOODLE_CHICK(l_contents.at(0).value("type", std::string{}) == "prompt", "contents[0] 不是 prompt");
    DOODLE_CHICK(l_contents.at(0).value("text", std::string{}) == "first prompt", "contents[0].text 不匹配");
    DOODLE_CHICK(l_contents.at(1).value("type", std::string{}) == "first_frame", "contents[1] 不是 first_frame");
    DOODLE_CHICK(!l_contents.at(1).contains("id"), "图片不应带 id 字段");
    const auto& l_first_url = l_contents.at(1).at("url").get_ref<const std::string&>();
    DOODLE_CHICK(l_first_url.find(k_mock_ip) != std::string::npos, "首帧 URL 未带公网 IP: {}", l_first_url);
    DOODLE_CHICK(l_first_url.find("sig=") != std::string::npos, "首帧 URL 未带签名: {}", l_first_url);
    DOODLE_CHICK(l_contents.at(2).value("type", std::string{}) == "last_frame", "contents[2] 不是 last_frame");
    DOODLE_CHICK(
        l_contents.at(2).at("url").get<std::string>() == "https://cdn.example.com/last.png",
        "绝对 URL 不应被改写: {}", l_contents.at(2).at("url").get<std::string>()
    );
    const auto& l_settings = l_body.at("settings");
    DOODLE_CHICK(l_settings.value("resolution", std::string{}) == "480p", "resolution 不匹配");
    DOODLE_CHICK(l_settings.value("duration", 0) == 10, "duration 不匹配");
    DOODLE_CHICK(!l_settings.contains("aspect_ratio"), "图生视频不应发送 aspect_ratio");
    DOODLE_CHICK(l_client.ip_sender()->received().size() == 1, "带图片时只应取一次 IP");
  });

  l_result["submit_image_order_and_no_prompt"] = run_case([&] {
    auto l_client = make_client();
    l_client.set_url_sign_secret("test-secret");
    l_client.ip_sender()->add_rule(
        boost::beast::http::verb::get, "/ip",
        {make_response(boost::beast::http::status::ok, std::string{k_mock_ip})}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_request = nlohmann::json{
        {"model", "kling-4.5-preview"},
        {"content",
         nlohmann::json::array(
             {nlohmann::json{
                  {"type", "image_url"},
                  {"role", "last_frame"},
                  {"image_url", {{"url", "/api/seedance2/pictures/last.png"}}},
              },
              nlohmann::json{
                  {"type", "image_url"},
                  {"role", "first_frame"},
                  {"image_url", {{"url", "/api/seedance2/pictures/first.png"}}},
              }}
         )},
    };
    auto l_res = await_sync(l_client.submit_task(make_task(ai_run_status::preparing, l_request)));
    DOODLE_CHICK(l_res.status_ == ai_run_status::queued, "无 prompt 图生视频提交失败");
    const auto& l_contents =
        std::get<nlohmann::json>(l_client.main_sender()->received().front().body_).at("contents");
    DOODLE_CHICK(l_contents.size() == 2, "无 prompt 时 contents 应只有两张图");
    DOODLE_CHICK(l_contents.at(0).value("type", std::string{}) == "first_frame", "首帧应排在尾帧前");
    DOODLE_CHICK(l_contents.at(1).value("type", std::string{}) == "last_frame", "尾帧顺序不对");
  });

  l_result["submit_draft_to_video_body"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_draft_target}, {make_create_ok()}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_draft_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::queued, "样片生正片提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    const auto& l_req = l_client.main_sender()->received().front();
    DOODLE_CHICK(l_req.target_ == k_draft_target, "样片生正片 path 不匹配: {}", l_req.target_);
    const auto& l_body = std::get<nlohmann::json>(l_req.body_);
    DOODLE_CHICK(l_body.value("draft_id", std::string{}) == k_mock_draft_id, "draft_id 不匹配");
    DOODLE_CHICK(!l_body.contains("prompt"), "样片生正片不应发送 prompt");
    DOODLE_CHICK(!l_body.contains("contents"), "样片生正片不应发送 contents");
    DOODLE_CHICK(!l_body.contains("model"), "上游请求体不应包含 model 字段");
    DOODLE_CHICK(!l_body.contains("settings"), "未传 resolution 时不应发送 settings");
    DOODLE_CHICK(!l_body.contains("options"), "未传 watermark 时不应发送 options");
    DOODLE_CHICK(l_client.ip_sender()->received().empty(), "样片生正片不应请求 IP");
  });

  l_result["submit_draft_to_video_with_1080p_and_watermark"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_draft_target}, {make_create_ok()}
    );
    auto l_request       = make_draft_request("1080p");
    l_request["watermark"] = false;
    await_sync(l_client.submit_task(make_task(ai_run_status::preparing, l_request)));
    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(l_body.at("settings").value("resolution", std::string{}) == "1080p", "1080p 未发送");
    DOODLE_CHICK(
        !l_body.at("options").at("watermark_info").value("enabled", true), "watermark=false 未映射"
    );
  });

  l_result["submit_picture_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_task   = make_task(ai_run_status::preparing, make_text_request());
    l_task.type_  = ai_run_type::picture;
    auto l_res    = await_sync(l_client.submit_task(l_task));
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "图片任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "图片任务不应发出网络请求");
  });

  l_result["submit_inference_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_task   = make_task(ai_run_status::preparing, make_text_request());
    l_task.type_  = ai_run_type::inference;
    auto l_res    = await_sync(l_client.submit_task(l_task));
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "推理任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "推理任务不应发出网络请求");
  });

  l_result["submit_business_error_non_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_kling_error(1201, "Invalid parameter: prompt", boost::beast::http::status::bad_request)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::failed, "1201 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_res.need_retry_, "1201 不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("code", -1) == 1201, "原始错误码未保留");
    DOODLE_CHICK(l_res.data_response_.value("message", std::string{}) == "Invalid parameter: prompt", "错误信息未保留");
  });

  l_result["submit_429_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_kling_error(1302, "rate limited", boost::beast::http::status::too_many_requests)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == ai_run_status::failed, "429 时状态应为 failed");
    DOODLE_CHICK(l_res.need_retry_, "429 时应标记 need_retry");
  });

  l_result["submit_500_business_code_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_kling_error(5000, "internal error", boost::beast::http::status::internal_server_error)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == ai_run_status::failed, "500 时状态应为 failed");
    DOODLE_CHICK(l_res.need_retry_, "5000 时应标记 need_retry");
  });

  l_result["submit_business_code_1302_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_kling_error(1302, "concurrency exceeds limit", boost::beast::http::status::bad_request)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.need_retry_, "业务码 1302 应标记 need_retry");
  });

  l_result["submit_missing_id_fails"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_response(boost::beast::http::status::ok, nlohmann::json{{"code", 0}, {"message", ""}, {"data", nlohmann::json::object()}})}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(ai_run_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == ai_run_status::failed, "缺少 data.id 应失败");
    DOODLE_CHICK(l_res.task_id_.empty(), "缺少 data.id 时 task_id 应为空");
    DOODLE_CHICK(!l_res.need_retry_, "缺少 data.id 不应重试");
  });

  l_result["collect_text_default_resolution"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = nlohmann::json{
        {"model", "kling-4.5-preview"},
        {"content",
         nlohmann::json::array(
             {nlohmann::json{{"type", "text"}, {"text", "line one"}},
              nlohmann::json{{"type", "text"}, {"text", "line two"}}}
         )},
    };
    auto l_info = l_client.collect_request_info(l_request);
    DOODLE_CHICK(l_info.model_ == "kling-4.5-preview", "model 不匹配: {}", l_info.model_);
    DOODLE_CHICK(l_info.resolution_ == "1080p", "缺省 resolution 应返回 1080p: {}", l_info.resolution_);
    DOODLE_CHICK(l_info.text_prompt_ == "line one\nline two", "text_prompt 不匹配: {}", l_info.text_prompt_);
  });

  l_result["collect_text_480p"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request();
    l_request["resolution"] = "480p";
    auto l_info = l_client.collect_request_info(l_request);
    DOODLE_CHICK(l_info.resolution_ == "480p", "resolution 应为 480p: {}", l_info.resolution_);
  });

  l_result["collect_image_info"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request.erase("resolution");
    auto l_info = l_client.collect_request_info(l_request);
    DOODLE_CHICK(l_info.model_ == "kling-4.5-preview", "model 不匹配");
    DOODLE_CHICK(l_info.resolution_ == "1080p", "图生视频缺省 resolution 应返回 1080p: {}", l_info.resolution_);
    DOODLE_CHICK(l_info.text_prompt_ == "first prompt", "图生视频 prompt 不匹配: {}", l_info.text_prompt_);
  });

  l_result["collect_draft_info"] = run_case([&] {
    auto l_client = make_client();
    auto l_info   = l_client.collect_request_info(make_draft_request());
    DOODLE_CHICK(l_info.model_ == "kling-4.5-preview", "model 不匹配");
    DOODLE_CHICK(l_info.resolution_ == "1080p", "样片生正片 resolution 应返回 1080p: {}", l_info.resolution_);
    DOODLE_CHICK(l_info.text_prompt_.empty(), "样片生正片 text_prompt 应为空");
  });

  l_result["invalid_model_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request();
    l_request["model"] = "kling-4.0";
    DOODLE_CHICK(collect_throws(l_client, l_request), "未登记模型应抛 bad_request");
  });

  l_result["invalid_resolution_throws"] = run_case([&] {
    auto l_client = make_client();
    for (const auto* l_resolution : {"720p", "4k"}) {
      auto l_request           = make_text_request();
      l_request["resolution"] = l_resolution;
      DOODLE_CHICK(collect_throws(l_client, l_request), "非法分辨率 {} 应抛 bad_request", l_resolution);
    }
  });

  l_result["invalid_duration_throws"] = run_case([&] {
    auto l_client = make_client();
    for (const auto l_duration : {0, 2, 46}) {
      auto l_request         = make_text_request();
      l_request["duration"] = l_duration;
      DOODLE_CHICK(collect_throws(l_client, l_request), "非法时长 {} 应抛 bad_request", l_duration);
    }
  });

  l_result["invalid_ratio_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request();
    l_request["ratio"] = "2:1";
    DOODLE_CHICK(collect_throws(l_client, l_request), "非法比例应抛 bad_request");
  });

  l_result["empty_prompt_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = nlohmann::json{
        {"model", "kling-4.5-preview"},
        {"content", nlohmann::json::array()},
    };
    DOODLE_CHICK(collect_throws(l_client, l_request), "空提示词应抛 bad_request");
  });

  l_result["i2v_ratio_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["ratio"] = "16:9";
    DOODLE_CHICK(collect_throws(l_client, l_request), "图生视频传 ratio 应抛 bad_request");
  });

  l_result["i2v_missing_first_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"] = nlohmann::json::array(
        {nlohmann::json{
            {"type", "image_url"},
            {"role", "last_frame"},
            {"image_url", {{"url", "https://cdn.example.com/last.png"}}},
        }}
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "仅尾帧应抛 bad_request");
  });

  l_result["i2v_two_first_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"] = nlohmann::json::array(
        {nlohmann::json{
             {"type", "image_url"},
             {"role", "first_frame"},
             {"image_url", {{"url", "https://cdn.example.com/first1.png"}}},
         },
         nlohmann::json{
             {"type", "image_url"},
             {"role", "first_frame"},
             {"image_url", {{"url", "https://cdn.example.com/first2.png"}}},
         }}
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "两个首帧应抛 bad_request");
  });

  l_result["i2v_two_last_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"] = nlohmann::json::array(
        {nlohmann::json{
             {"type", "image_url"},
             {"role", "first_frame"},
             {"image_url", {{"url", "https://cdn.example.com/first.png"}}},
         },
         nlohmann::json{
             {"type", "image_url"},
             {"role", "last_frame"},
             {"image_url", {{"url", "https://cdn.example.com/last1.png"}}},
         },
         nlohmann::json{
             {"type", "image_url"},
             {"role", "last_frame"},
             {"image_url", {{"url", "https://cdn.example.com/last2.png"}}},
         }}
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "两个尾帧应抛 bad_request");
  });

  l_result["submit_multi_reference_signed"] = run_case([&] {
    auto l_client = make_client();
    l_client.set_url_sign_secret("test-secret");
    l_client.ip_sender()->add_rule(
        boost::beast::http::verb::get, "/ip",
        {make_response(boost::beast::http::status::ok, std::string{k_mock_ip})}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_request = nlohmann::json{
        {"model", "kling-4.5-preview"},
        {"content",
         nlohmann::json::array(
             {
                 nlohmann::json{{"type", "text"}, {"text", "use @图1 and @图2"}},
                 nlohmann::json{
                     {"type", "image_url"},
                     {"role", "reference_image"},
                     {"image_url", {{"url", "/api/seedance2/pictures/first.png"}}},
                 },
                 nlohmann::json{
                     {"type", "image_url"},
                     {"image_url", {{"url", "https://cdn.example.com/second.png"}}},
                 },
             }
         )},
        {"resolution", "1080p"},
        {"ratio", "16:9"},
        {"duration", 10},
    };
    auto l_res = await_sync(l_client.submit_task(make_task(ai_run_status::preparing, l_request)));
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::queued, "多图参考提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    const auto& l_req = l_client.main_sender()->received().front();
    DOODLE_CHICK(l_req.target_ == k_image_target, "多图参考 path 不匹配: {}", l_req.target_);
    const auto& l_body     = std::get<nlohmann::json>(l_req.body_);
    const auto& l_contents = l_body.at("contents");
    DOODLE_CHICK(l_contents.size() == 3, "多图参考 contents 数量不匹配: {}", l_contents.size());
    DOODLE_CHICK(l_contents.at(0).value("type", std::string{}) == "prompt", "contents[0] 不是 prompt");
    DOODLE_CHICK(
        l_contents.at(0).value("text", std::string{}) == "use @图1 and @图2", "contents[0].text 不匹配"
    );
    DOODLE_CHICK(l_contents.at(1).value("type", std::string{}) == "refer_image", "contents[1] 不是 refer_image");
    DOODLE_CHICK(l_contents.at(1).value("id", std::string{}) == "图1", "contents[1].id 不匹配");
    const auto& l_first_url = l_contents.at(1).at("url").get_ref<const std::string&>();
    DOODLE_CHICK(l_first_url.find(k_mock_ip) != std::string::npos, "参考图 URL 未带公网 IP: {}", l_first_url);
    DOODLE_CHICK(l_first_url.find("sig=") != std::string::npos, "参考图 URL 未带签名: {}", l_first_url);
    DOODLE_CHICK(l_contents.at(2).value("type", std::string{}) == "refer_image", "contents[2] 不是 refer_image");
    DOODLE_CHICK(l_contents.at(2).value("id", std::string{}) == "图2", "contents[2].id 不匹配");
    DOODLE_CHICK(
        l_contents.at(2).at("url").get<std::string>() == "https://cdn.example.com/second.png",
        "绝对 URL 不应被改写: {}", l_contents.at(2).at("url").get<std::string>()
    );
    const auto& l_settings = l_body.at("settings");
    DOODLE_CHICK(l_settings.value("aspect_ratio", std::string{}) == "16:9", "多图参考 aspect_ratio 不匹配");
    DOODLE_CHICK(l_client.ip_sender()->received().size() == 1, "多图参考只应取一次 IP");
  });

  l_result["i2v_multi_reference_no_prompt_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"] = nlohmann::json::array(
        {nlohmann::json{
            {"type", "image_url"},
            {"role", "reference_image"},
            {"image_url", {{"url", "https://cdn.example.com/ref.png"}}},
        }}
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "多图参考缺提示词应抛 bad_request");
  });

  l_result["i2v_multi_reference_too_many_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    auto l_content = nlohmann::json::array(
        {nlohmann::json{{"type", "text"}, {"text", "use refs"}}}
    );
    for (int l_i = 0; l_i < 10; ++l_i)
      l_content.push_back(nlohmann::json{
          {"type", "image_url"},
          {"role", "reference_image"},
          {"image_url", {{"url", "https://cdn.example.com/ref" + std::to_string(l_i) + ".png"}}},
      });
    l_request["content"] = std::move(l_content);
    DOODLE_CHICK(collect_throws(l_client, l_request), "多图参考超过 9 张应抛 bad_request");
  });

  l_result["i2v_multi_reference_mixed_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"].push_back(nlohmann::json{
        {"type", "image_url"},
        {"role", "reference_image"},
        {"image_url", {{"url", "https://cdn.example.com/ref.png"}}},
    });
    DOODLE_CHICK(collect_throws(l_client, l_request), "多图参考与首尾帧混用应抛 bad_request");
  });

  l_result["i2v_multi_reference_bad_ratio_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"] = nlohmann::json::array(
        {
            nlohmann::json{{"type", "text"}, {"text", "use refs"}},
            nlohmann::json{
                {"type", "image_url"},
                {"role", "reference_image"},
                {"image_url", {{"url", "https://cdn.example.com/ref.png"}}},
            },
        }
    );
    l_request["ratio"] = "2:1";
    DOODLE_CHICK(collect_throws(l_client, l_request), "多图参考非法比例应抛 bad_request");
  });

  l_result["i2v_multi_reference_empty_url_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"] = nlohmann::json::array(
        {
            nlohmann::json{{"type", "text"}, {"text", "use refs"}},
            nlohmann::json{
                {"type", "image_url"},
                {"role", "reference_image"},
                {"image_url", {{"url", ""}}},
            },
        }
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "多图参考图片 URL 为空应抛 bad_request");
  });

  l_result["i2v_video_content_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"].push_back(nlohmann::json{
        {"type", "video_url"},
        {"video_url", {{"url", "https://cdn.example.com/ref.mp4"}}},
    });
    DOODLE_CHICK(collect_throws(l_client, l_request), "图生视频传视频内容应抛 bad_request");
  });

  l_result["i2v_empty_url_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"] = nlohmann::json::array(
        {nlohmann::json{
            {"type", "image_url"},
            {"role", "first_frame"},
            {"image_url", {{"url", ""}}},
        }}
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "首帧 URL 为空应抛 bad_request");
  });

  l_result["draft_480p_throws"] = run_case([&] {
    auto l_client = make_client();
    DOODLE_CHICK(collect_throws(l_client, make_draft_request("480p")), "样片生正片传 480p 应抛 bad_request");
  });

  l_result["draft_extra_content_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_draft_request();
    l_request["content"].push_back(nlohmann::json{{"type", "text"}, {"text", "extra"}});
    DOODLE_CHICK(collect_throws(l_client, l_request), "样片生正片夹带文本应抛 bad_request");
  });

  l_result["draft_ratio_duration_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_ratio  = make_draft_request();
    l_ratio["ratio"] = "16:9";
    DOODLE_CHICK(collect_throws(l_client, l_ratio), "样片生正片传 ratio 应抛 bad_request");
    auto l_duration      = make_draft_request();
    l_duration["duration"] = 5;
    DOODLE_CHICK(collect_throws(l_client, l_duration), "样片生正片传 duration 应抛 bad_request");
  });

  l_result["draft_empty_id_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_draft_request();
    l_request["content"][0]["draft_task"]["id"] = "";
    DOODLE_CHICK(collect_throws(l_client, l_request), "draft_id 为空应抛 bad_request");
  });

  l_result["query_target_and_headers"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({make_task_item("submitted", false)}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::queued, "submitted 应映射为 queued: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_task_id, "task_id 丢失");
    const auto& l_req = l_client.main_sender()->received().front();
    DOODLE_CHICK(l_req.method_ == boost::beast::http::verb::get, "查询方法不是 GET");
    DOODLE_CHICK(
        l_req.target_ == std::string{k_tasks_target} + "?task_ids=" + std::string{k_mock_task_id},
        "查询 target 不匹配: {}", l_req.target_
    );
    DOODLE_CHICK(
        std::string{l_req.header_[boost::beast::http::field::authorization]} == "Bearer mock-token",
        "查询 Authorization 头不匹配"
    );
  });

  l_result["query_processing_running"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({make_task_item("processing", false)}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::running, "processing 应映射为 running: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_succeeded_1080p_tokens"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({make_task_item("succeeded", true, std::string{"10"})}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(
        l_res.status_ == ai_run_status::succeeded, "应成功: {}", static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_files_.size() == 1, "未取到视频 url");
    DOODLE_CHICK(l_res.result_files_.front() == k_mock_video_url, "视频 url 不匹配");
    DOODLE_CHICK(l_res.completion_tokens_ == 155844, "1080p 10 秒 token 应为 155844, 实际 {}", l_res.completion_tokens_);
    DOODLE_CHICK(l_res.data_response_.at("data").is_array(), "查询原始响应 data 应保留为数组");
  });

  l_result["query_succeeded_480p_tokens"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({make_task_item("succeeded", true, std::string{"10"})}))}
    );
    auto l_request = make_text_request();
    l_request["resolution"] = "480p";
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, l_request, std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::succeeded, "应成功");
    DOODLE_CHICK(l_res.completion_tokens_ == 38961, "480p 10 秒 token 应为 38961, 实际 {}", l_res.completion_tokens_);
  });

  l_result["query_succeeded_default_resolution_tokens"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({make_task_item("succeeded", true, std::string{"5"})}))}
    );
    auto l_request = make_text_request();
    l_request.erase("resolution");
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, l_request, std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::succeeded, "应成功");
    DOODLE_CHICK(l_res.completion_tokens_ == 77922, "缺省分辨率应按 1080p 计 77922, 实际 {}", l_res.completion_tokens_);
  });

  l_result["query_succeeded_draft_tokens"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({make_task_item("succeeded", true, std::string{"6"})}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_draft_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::succeeded, "应成功");
    DOODLE_CHICK(l_res.completion_tokens_ == 93506, "样片生正片 6 秒 token 应为 93506, 实际 {}", l_res.completion_tokens_);
  });

  l_result["query_succeeded_numeric_duration"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(
            nlohmann::json::array({make_task_item("succeeded", true, std::string{"10"}, true)})
        )}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::succeeded, "应成功");
    DOODLE_CHICK(l_res.completion_tokens_ == 155844, "数值型 output_duration 应正常结算: {}", l_res.completion_tokens_);
  });

  l_result["query_succeeded_missing_usage_uses_prededuct"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({make_task_item("succeeded", true, std::nullopt)}))}
    );
    auto l_task              = make_task(
        ai_run_status::running, make_text_request(), std::string{k_mock_task_id}
    );
    l_task.completion_tokens_ = 701299;
    auto l_res                = await_sync(l_client.query_task(l_task));
    DOODLE_CHICK(l_res.status_ == ai_run_status::succeeded, "应成功");
    DOODLE_CHICK(l_res.completion_tokens_ == 701299, "缺 usage 时应按预扣 token 结算: {}", l_res.completion_tokens_);
    DOODLE_CHICK(l_res.result_files_.size() == 1, "缺 usage 时仍应取到视频 url");
  });

  l_result["query_succeeded_no_video_fails"] = run_case([&] {
    auto l_client = make_client();
    auto l_item   = make_task_item("succeeded", false, std::string{"5"});
    l_item["outputs"] = nlohmann::json::array({nlohmann::json{{"type", "image"}, {"url", "https://cdn.example.com/a.png"}}});
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({l_item}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::failed, "无视频输出应判失败");
    DOODLE_CHICK(l_res.completion_tokens_ == 0, "无视频输出不应计费");
    DOODLE_CHICK(l_res.result_files_.empty(), "无视频输出不应有结果文件");
  });

  l_result["query_failed_status"] = run_case([&] {
    auto l_client = make_client();
    auto l_item   = make_task_item("failed", false, std::nullopt);
    l_item["message"] = "triggered content policy";
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({l_item}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::failed, "failed 应映射为 failed");
    DOODLE_CHICK(l_res.completion_tokens_ == 0, "失败不应计费");
    DOODLE_CHICK(l_res.result_files_.empty(), "失败不应有结果文件");
    DOODLE_CHICK(
        l_res.data_response_.at("data").at(0).value("message", std::string{}) == "triggered content policy",
        "失败原因未保留在 data_response"
    );
  });

  l_result["query_picks_matching_id"] = run_case([&] {
    auto l_client = make_client();
    auto l_other  = make_task_item("failed", false, std::nullopt);
    l_other["id"] = "other-task-id";
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({l_other, make_task_item("succeeded", true, std::string{"5"})}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::succeeded, "应按 id 匹配任务项");
  });

  l_result["query_missing_matching_id_fails"] = run_case([&] {
    auto l_client = make_client();
    auto l_other  = make_task_item("succeeded", true, std::string{"5"});
    l_other["id"] = "other-task-id";
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_query_ok(nlohmann::json::array({l_other}))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::failed, "响应中没有目标任务应失败");
  });

  l_result["query_empty_task_id_fails"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(
        l_client.query_task(make_task(ai_run_status::queued, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == ai_run_status::failed, "空 task_id 应失败");
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "空 task_id 不应发出请求");
    DOODLE_CHICK(l_res.data_response_.contains("error"), "空 task_id 应写 error");
  });

  l_result["query_401_keeps_running"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(1000, "auth failed", boost::beast::http::status::unauthorized)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::running, "401 应保持 running");
    DOODLE_CHICK(!l_res.need_retry_, "查询失败不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("code", -1) == 1000, "401 原始错误未保留");
  });

  l_result["query_403_keeps_queued"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(1305, "ip not in whitelist", boost::beast::http::status::forbidden)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::queued, "403 应保持 queued");
    DOODLE_CHICK(!l_res.need_retry_, "查询 403 不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("code", -1) == 1305, "403 原始错误未保留");
  });

  l_result["query_429_keeps_running_no_resubmit"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(1302, "rate limited", boost::beast::http::status::too_many_requests)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::running, "查询 429 应保持 running");
    DOODLE_CHICK(!l_res.need_retry_, "查询 429 不应标记 need_retry, 否则会重复提交");
    DOODLE_CHICK(l_res.data_response_.value("code", -1) == 1302, "429 原始错误未保留");
  });

  l_result["query_404_keeps_queued"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(1203, "resource not found", boost::beast::http::status::not_found)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::queued, "查询 404 应保持 queued 不抛异常");
    DOODLE_CHICK(!l_res.need_retry_, "查询 404 不应标记 need_retry");
  });

  l_result["query_500_keeps_running"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(5000, "internal error", boost::beast::http::status::internal_server_error)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::running, "查询 500 应保持 running");
    DOODLE_CHICK(!l_res.need_retry_, "查询 500 不应标记 need_retry");
  });

  l_result["query_503_keeps_queued"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(5001, "service unavailable", boost::beast::http::status::service_unavailable)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::queued, "查询 503 应保持 queued");
    DOODLE_CHICK(!l_res.need_retry_, "查询 503 不应标记 need_retry");
  });

  l_result["query_200_business_error_keeps_state"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(1201, "Invalid parameter: task_ids", boost::beast::http::status::ok)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::running, "HTTP 200 + code=1201 应保持 running");
    DOODLE_CHICK(!l_res.need_retry_, "业务错误不应标记 need_retry");
    DOODLE_CHICK(
        l_res.data_response_.value("message", std::string{}) == "Invalid parameter: task_ids", "业务错误信息未保留"
    );
  });

  l_result["query_200_retryable_business_code_keeps_state"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_tasks_target},
        {make_kling_error(1302, "rate limited", boost::beast::http::status::ok)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(ai_run_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == ai_run_status::queued, "业务码 1302 应保持 queued");
    DOODLE_CHICK(!l_res.need_retry_, "查询阶段业务码 1302 也不应标记 need_retry");
  });

  l_result["cancel_throws"] = run_case([&] {
    auto l_client = make_client();
    DOODLE_CHICK(
        await_throws([&] { await_sync(l_client.cancel_task(std::string{k_mock_task_id})); }),
        "cancel_task 未实现, 应抛异常"
    );
  });

  l_result["download_result"] = run_case([&] {
    auto l_client = make_client();
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {make_file_ok()});
    ai_client_base::run_task_result_t l_data{};
    l_data.result_files_.push_back(std::string{k_mock_video_url});
    await_sync(l_client.download_result(l_data));
    DOODLE_CHICK(l_data.result_file_paths_.size() == 1, "下载未记录文件路径");
    DOODLE_CHICK(!l_client.download_sender()->received().empty(), "下载未经过 download sender");
    DOODLE_CHICK(
        l_data.result_file_paths_.front() == FSys::path{"mock-video.mp4"}, "下载路径不匹配"
    );
  });

  l_result["download_result_skips_empty"] = run_case([&] {
    auto l_client = make_client();
    http_response_t l_failed{};
    l_failed.result_ = boost::beast::http::status::internal_server_error;
    l_failed.body_   = nlohmann::json{{"error", "download failed"}};
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {l_failed});
    ai_client_base::run_task_result_t l_data{};
    l_data.result_files_.push_back(std::string{k_mock_video_url});
    await_sync(l_client.download_result(l_data));
    DOODLE_CHICK(l_data.result_file_paths_.empty(), "下载失败不应写入空路径");
  });

  l_result["default_tokens_video"] = run_case([&] {
    auto l_client = make_client();
    auto l_tokens = l_client.default_consumed_tokens(ai_run_type::video);
    DOODLE_CHICK(l_tokens == 701299, "视频预扣 token 应为 1080p×45s=701299, 实际 {}", l_tokens);
  });

  l_result["default_tokens_non_video_throws"] = run_case([&] {
    auto l_client = make_client();
    DOODLE_CHICK(
        await_throws(
            [&] { (void)l_client.default_consumed_tokens(ai_run_type::picture); }
        ),
        "picture 预扣应抛异常"
    );
    DOODLE_CHICK(
        await_throws(
            [&] { (void)l_client.default_consumed_tokens(ai_run_type::inference); }
        ),
        "inference 预扣应抛异常"
    );
  });

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
