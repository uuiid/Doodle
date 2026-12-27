#include "test_pai_client_route.h"

#include <doodle_core/exception/exception.h>
#include <doodle_core/metadata/kitsu_ctx_t.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include "test_pai_client.h"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/use_future.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <cctype>
#include <filesystem>
#include <fstream>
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

constexpr std::string_view k_text_target{"/openapi/v2/video/text/generate"};
constexpr std::string_view k_image_target{"/openapi/v2/video/img/generate"};
constexpr std::string_view k_result_target{"/openapi/v2/video/result/"};
constexpr std::string_view k_upload_target{"/openapi/v2/image/upload"};
constexpr std::string_view k_mock_task_id{"123456789"};
constexpr std::string_view k_mock_video_url{"https://media.example.com/video.mp4"};

http_response_t make_json_response(boost::beast::http::status in_status, nlohmann::json in_body) {
  http_response_t l_res{};
  l_res.result_ = in_status;
  l_res.body_   = std::move(in_body);
  return l_res;
}

http_response_t make_create_ok(std::int64_t in_video_id = 123456789) {
  return make_json_response(
      boost::beast::http::status::ok,
      nlohmann::json{
          {"ErrCode", 0},
          {"ErrMsg", "Success"},
          {"Resp", nlohmann::json{{"video_id", in_video_id}, {"credits", 60}}},
      }
  );
}

http_response_t make_upload_ok(std::int64_t in_img_id) {
  return make_json_response(
      boost::beast::http::status::ok,
      nlohmann::json{
          {"ErrCode", 0},
          {"ErrMsg", "Success"},
          {"Resp", nlohmann::json{{"img_id", in_img_id}, {"img_url", "https://media.example.com/uploaded.png"}}},
      }
  );
}

http_response_t make_pai_error(int in_code, std::string in_message, boost::beast::http::status in_status) {
  return make_json_response(
      in_status,
      nlohmann::json{{"ErrCode", in_code}, {"ErrMsg", std::move(in_message)}, {"Resp", nullptr}}
  );
}

http_response_t make_query_ok(nlohmann::json in_resp) {
  return make_json_response(
      boost::beast::http::status::ok,
      nlohmann::json{{"ErrCode", 0}, {"ErrMsg", "Success"}, {"Resp", std::move(in_resp)}}
  );
}

nlohmann::json make_query_resp(
    nlohmann::json in_status, bool in_with_url = false,
    std::optional<nlohmann::json> in_credits = nlohmann::json(60)
) {
  nlohmann::json l_resp{
      {"id", 123456789},
      {"status", std::move(in_status)},
      {"duration", 5},
      {"outputWidth", 960},
      {"outputHeight", 540},
  };
  if (in_with_url) l_resp["url"] = std::string{k_mock_video_url};
  if (in_credits) l_resp["credits"] = std::move(*in_credits);
  return l_resp;
}

http_response_t make_file_ok() {
  http_response_t l_res{};
  l_res.result_ = boost::beast::http::status::ok;
  l_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-video.mp4"}};
  return l_res;
}

std::string header_value(const http_request_t& in_request, std::string_view in_name) {
  const auto l_it = in_request.header_.find(in_name);
  if (l_it == in_request.header_.end()) return {};
  return std::string{l_it->value()};
}

bool is_uuid_like(std::string_view in_value) {
  if (in_value.size() != 36) return false;
  for (std::size_t i = 0; i < in_value.size(); ++i) {
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (in_value[i] != '-') return false;
    } else if (!std::isxdigit(static_cast<unsigned char>(in_value[i]))) {
      return false;
    }
  }
  return true;
}

std::string make_picture_url(std::string in_ext = ".png") {
  const auto l_id   = core_set::get_set().get_uuid();
  const auto l_path = g_kitsu_ctx().get_sd2_pictures_file(l_id, in_ext);
  FSys::create_directories(l_path.parent_path());
  std::ofstream l_file{l_path, std::ios::binary | std::ios::trunc};
  l_file << "mock-picture";
  l_file.close();
  return "/api/seedance2/pictures/" + boost::uuids::to_string(l_id) + in_ext;
}

nlohmann::json make_text_request(
    std::string in_model = "v6-max", std::string in_resolution = "720p", std::int32_t in_duration = 5
) {
  return nlohmann::json{
      {"model", std::move(in_model)},
      {"content", nlohmann::json::array({{{"type", "text"}, {"text", "A cat walks on grass."}}})},
      {"resolution", std::move(in_resolution)},
      {"ratio", "16:9"},
      {"duration", in_duration},
  };
}

nlohmann::json make_image_request(
    std::string in_model = "v6-max", std::string in_resolution = "720p", std::int32_t in_duration = 5
) {
  return nlohmann::json{
      {"model", std::move(in_model)},
      {"content",
       nlohmann::json::array(
           {
               nlohmann::json{{"type", "text"}, {"text", "first prompt"}},
               nlohmann::json{
                   {"type", "image_url"},
                   {"role", "reference_image"},
                   {"image_url", {{"url", make_picture_url(".png")}}},
               },
           }
       )},
      {"resolution", std::move(in_resolution)},
      {"duration", in_duration},
  };
}

nlohmann::json make_template_request(bool in_multi = true, bool in_with_prompt = false) {
  nlohmann::json l_content = nlohmann::json::array();
  if (in_with_prompt) l_content.push_back(nlohmann::json{{"type", "text"}, {"text", "template prompt"}});
  l_content.push_back(
      nlohmann::json{
          {"type", "image_url"},
          {"role", "reference_image"},
          {"image_url", {{"url", make_picture_url(".png")}}},
      }
  );
  if (in_multi)
    l_content.push_back(
        nlohmann::json{
            {"type", "image_url"},
            {"role", "reference_image"},
            {"image_url", {{"url", make_picture_url(".jpg")}}},
        }
    );
  return nlohmann::json{
      {"model", "v6"},
      {"content", std::move(l_content)},
      {"resolution", "720p"},
      {"duration", 5},
      {"template_id", 10001LL},
  };
}

doodle::seedance2::task make_task(
    doodle::seedance2::task_status in_status, nlohmann::json in_request, std::string in_task_id = {}
) {
  doodle::seedance2::task l_task{};
  l_task.type_         = doodle::seedance2::task_type::video;
  l_task.backend_      = doodle::seedance2::task_backend::pai;
  l_task.status_       = in_status;
  l_task.task_id_      = std::move(in_task_id);
  l_task.model_name_   = "v6-max";
  l_task.data_request_ = std::move(in_request);
  return l_task;
}

test_pai_client_t make_client() {
  test_pai_client_t l_client{};
  l_client.set_token("mock-token");
  return l_client;
}

bool collect_throws(test_pai_client_t& in_client, const nlohmann::json& in_request) {
  try {
    (void)in_client.collect_request_info(in_request);
  } catch (const std::exception&) {
    return true;
  }
  return false;
}

bool await_throws(const std::function<void()>& in_fn) {
  try {
    in_fn();
  } catch (const std::exception&) {
    return true;
  }
  return false;
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_pai_client, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["submit_text_target_headers_and_body"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target}, {make_create_ok()}
    );
    auto l_request            = make_text_request();
    l_request["seed"]         = 42;
    l_request["generate_audio"] = true;
    auto l_res                = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, l_request))
    );
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_task_id, "task id 不匹配: {}", l_res.task_id_);
    DOODLE_CHICK(!l_res.need_retry_, "成功后不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("ErrCode", -1) == 0, "原始响应未保留: {}", l_res.data_response_.dump());
    DOODLE_CHICK(!l_client.main_sender()->received().empty(), "提交未发出请求");
    const auto& l_req = l_client.main_sender()->received().front();
    DOODLE_CHICK(l_req.method_ == boost::beast::http::verb::post, "提交方法不是 POST");
    DOODLE_CHICK(l_req.target_ == k_text_target, "文生视频 path 不匹配: {}", l_req.target_);
    DOODLE_CHICK(header_value(l_req, "API-KEY") == "mock-token", "API-KEY 头不匹配");
    DOODLE_CHICK(is_uuid_like(header_value(l_req, "Ai-trace-id")), "Ai-trace-id 不是 UUID: {}", header_value(l_req, "Ai-trace-id"));
    DOODLE_CHICK(
        std::string{l_req.header_[boost::beast::http::field::content_type]} == "application/json",
        "Content-Type 头不匹配"
    );
    const auto& l_body = std::get<nlohmann::json>(l_req.body_);
    DOODLE_CHICK(l_body.value("model", std::string{}) == "v6-max", "model 不匹配");
    DOODLE_CHICK(l_body.value("prompt", std::string{}) == "A cat walks on grass.", "prompt 不匹配");
    DOODLE_CHICK(l_body.value("duration", 0) == 5, "duration 不匹配");
    DOODLE_CHICK(l_body.value("quality", std::string{}) == "720p", "quality 不匹配");
    DOODLE_CHICK(l_body.value("aspect_ratio", std::string{}) == "16:9", "aspect_ratio 不匹配");
    DOODLE_CHICK(l_body.value("seed", 0) == 42, "seed 不匹配");
    DOODLE_CHICK(l_body.value("generate_audio_switch", false), "generate_audio_switch 未映射");
    DOODLE_CHICK(!l_body.contains("img_url") && !l_body.contains("img_urls"), "文生视频不应带图片字段");
    DOODLE_CHICK(l_client.ip_sender()->received().empty(), "文生视频不应请求 IP");
  });

  l_result["submit_text_no_optional_fields"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target}, {make_create_ok()}
    );
    auto l_request       = make_text_request("v7", "2k", 60);
    l_request["ratio"]   = "21:9";
    l_request["content"] = nlohmann::json::array(
        {nlohmann::json{{"type", "text"}, {"text", "line one"}},
         nlohmann::json{{"type", "text"}, {"text", "line two"}}}
    );
    await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, l_request)));
    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(l_body.value("prompt", std::string{}) == "line one\nline two", "多段文本拼接不匹配");
    DOODLE_CHICK(l_body.value("quality", std::string{}) == "2k", "v7 2k 未发送");
    DOODLE_CHICK(l_body.value("duration", 0) == 60, "v7 60 秒未发送");
    DOODLE_CHICK(l_body.value("aspect_ratio", std::string{}) == "21:9", "v7 画幅未发送");
    DOODLE_CHICK(!l_body.contains("seed"), "未传 seed 不应发送");
    DOODLE_CHICK(!l_body.contains("template_id"), "未传 template_id 不应发送");
    DOODLE_CHICK(!l_body.contains("generate_audio_switch"), "未传 generate_audio 不应发送");
  });

  l_result["submit_image_uploads_then_uses_id"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target}, {make_upload_ok(111222)}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_image_request()))
    );
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "图生视频提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(l_received.size() == 2, "应先上传图片再提交生成, 实际请求数 {}", l_received.size());
    const auto& l_upload_req = l_received.at(0);
    DOODLE_CHICK(l_upload_req.target_ == k_upload_target, "上传图片 path 不匹配: {}", l_upload_req.target_);
    DOODLE_CHICK(l_upload_req.method_ == boost::beast::http::verb::post, "上传图片方法不是 POST");
    DOODLE_CHICK(header_value(l_upload_req, "API-KEY") == "mock-token", "上传图片 API-KEY 头不匹配");
    DOODLE_CHICK(is_uuid_like(header_value(l_upload_req, "Ai-trace-id")), "上传图片 Ai-trace-id 不是 UUID");
    DOODLE_CHICK(
        header_value(l_upload_req, "Content-Type").starts_with("multipart/form-data; boundary="),
        "上传图片 Content-Type 不是 multipart"
    );
    DOODLE_CHICK(
        std::holds_alternative<http_file_body_t>(l_upload_req.body_), "上传图片应为文件表单请求"
    );
    const auto& l_req = l_received.at(1);
    DOODLE_CHICK(l_req.target_ == k_image_target, "图生视频 path 不匹配: {}", l_req.target_);
    const auto& l_body = std::get<nlohmann::json>(l_req.body_);
    DOODLE_CHICK(l_body.value("model", std::string{}) == "v6-max", "model 不匹配");
    DOODLE_CHICK(l_body.value("prompt", std::string{}) == "first prompt", "prompt 不匹配");
    DOODLE_CHICK(l_body.value("quality", std::string{}) == "720p", "quality 不匹配");
    DOODLE_CHICK(l_body.value("duration", 0) == 5, "duration 不匹配");
    DOODLE_CHICK(!l_body.contains("aspect_ratio"), "图生视频不应发送 aspect_ratio");
    DOODLE_CHICK(l_body.value("img_id", 0LL) == 111222LL, "单图应使用上传返回的 img_id");
    DOODLE_CHICK(!l_body.contains("img_ids"), "单图不应发送 img_ids");
    DOODLE_CHICK(!l_body.contains("img_url") && !l_body.contains("img_urls"), "生成请求不应携带图片 URL");
    DOODLE_CHICK(l_client.ip_sender()->received().empty(), "上传流程不应请求 IP");
  });

  l_result["submit_image_upload_http_error_fails"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target},
        {make_pai_error(400017, "Invalid image", boost::beast::http::status::bad_request)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_image_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "上传失败时任务应失败");
    DOODLE_CHICK(!l_res.need_retry_, "上传失败不应自动重提");
    DOODLE_CHICK(l_res.data_response_.value("ErrCode", -1) == 400017, "上传错误响应未保留");
    DOODLE_CHICK(l_res.data_response_.value("stage", std::string{}) == "upload_image", "缺少 upload_image 阶段标记");
    DOODLE_CHICK(l_res.data_response_.value("image_index", -1) == 0, "缺少 image_index");
    DOODLE_CHICK(l_res.data_response_.value("http_status", 0) == 400, "缺少 http_status");
    DOODLE_CHICK(l_client.main_sender()->received().size() == 1, "上传失败后不应继续提交生成");
  });

  l_result["submit_image_upload_business_error_fails"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target},
        {make_pai_error(500090, "Insufficient balance", boost::beast::http::status::ok)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_image_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "上传业务错误时任务应失败");
    DOODLE_CHICK(l_res.data_response_.value("ErrCode", -1) == 500090, "上传业务错误未保留");
    DOODLE_CHICK(l_res.data_response_.value("stage", std::string{}) == "upload_image", "缺少 upload_image 阶段标记");
    DOODLE_CHICK(l_client.main_sender()->received().size() == 1, "上传业务错误后不应继续提交生成");
  });

  l_result["submit_image_upload_missing_id_fails"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target},
        {make_json_response(
            boost::beast::http::status::ok,
            nlohmann::json{{"ErrCode", 0}, {"ErrMsg", "Success"}, {"Resp", nlohmann::json::object()}}
        )}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_image_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "上传缺少 img_id 应失败");
    DOODLE_CHICK(l_res.data_response_.value("stage", std::string{}) == "upload_image", "缺少 upload_image 阶段标记");
  });

  l_result["submit_image_audio_false_mapping"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target}, {make_upload_ok(444)}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_request             = make_image_request();
    l_request["generate_audio"] = false;
    l_request["seed"] = 0;
    await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, l_request)));
    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(l_received.size() == 2, "应先上传再生成, 实际请求数 {}", l_received.size());
    const auto& l_body = std::get<nlohmann::json>(l_received.back().body_);
    DOODLE_CHICK(
        l_body.value("img_id", 0LL) == 444LL, "生成请求应使用上传返回的 img_id: {}", l_body.dump()
    );
    DOODLE_CHICK(l_body.contains("generate_audio_switch"), "generate_audio=false 应发送");
    DOODLE_CHICK(!l_body.at("generate_audio_switch").get<bool>(), "generate_audio_switch 应为 false");
    DOODLE_CHICK(l_body.value("seed", -1) == 0, "seed=0 应发送");
  });

  l_result["submit_template_multi_images"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target},
        {make_upload_ok(111), make_upload_ok(222)}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_request            = make_template_request(true, false);
    l_request["model"]        = "v5.6";
    l_request["resolution"]   = "1080p";
    l_request["duration"]     = 10;
    auto l_res = await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, l_request)));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::queued, "视频模板提交失败");
    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(l_received.size() == 3, "多图模板应上传 2 次再生成, 实际请求数 {}", l_received.size());
    DOODLE_CHICK(l_received.at(0).target_ == k_upload_target, "第一次不是上传图片");
    DOODLE_CHICK(l_received.at(1).target_ == k_upload_target, "第二次不是上传图片");
    const auto& l_req = l_received.at(2);
    DOODLE_CHICK(l_req.target_ == k_image_target, "视频模板 path 不匹配");
    const auto& l_body = std::get<nlohmann::json>(l_req.body_);
    DOODLE_CHICK(l_body.value("model", std::string{}) == "v5.6", "模板 model 不匹配");
    DOODLE_CHICK(l_body.value("quality", std::string{}) == "1080p", "模板 quality 不匹配");
    DOODLE_CHICK(l_body.value("duration", 0) == 10, "模板 duration 不匹配");
    DOODLE_CHICK(l_body.value("template_id", 0LL) == 10001LL, "template_id 不匹配");
    DOODLE_CHICK(!l_body.contains("prompt"), "无文本时不应发送 prompt");
    DOODLE_CHICK(!l_body.contains("aspect_ratio"), "模板不应发送 aspect_ratio");
    DOODLE_CHICK(!l_body.contains("img_id"), "多图模板不应发送 img_id");
    DOODLE_CHICK(!l_body.contains("img_url"), "多图模板不应发送 img_url");
    DOODLE_CHICK(!l_body.contains("img_urls"), "多图模板不应发送 img_urls");
    const auto& l_ids = l_body.at("img_ids");
    DOODLE_CHICK(l_ids.is_array() && l_ids.size() == 2, "多图模板 img_ids 数量不匹配");
    DOODLE_CHICK(l_ids.at(0).get<std::int64_t>() == 111LL, "多图模板第一张 img_id 不匹配");
    DOODLE_CHICK(l_ids.at(1).get<std::int64_t>() == 222LL, "多图模板第二张 img_id 不匹配");
    DOODLE_CHICK(l_client.ip_sender()->received().empty(), "上传流程不应请求 IP");
  });

  l_result["submit_template_single_image"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target}, {make_upload_ok(333)}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_request            = make_template_request(false, true);
    await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, l_request)));
    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(l_received.size() == 2, "单图模板应先上传再生成, 实际请求数 {}", l_received.size());
    const auto& l_body = std::get<nlohmann::json>(l_received.back().body_);
    DOODLE_CHICK(l_body.value("template_id", 0LL) == 10001LL, "单图模板 template_id 不匹配");
    DOODLE_CHICK(l_body.value("prompt", std::string{}) == "template prompt", "单图模板 prompt 不匹配");
    DOODLE_CHICK(l_body.value("img_id", 0LL) == 333LL, "单图模板应使用 img_id");
    DOODLE_CHICK(!l_body.contains("img_ids"), "单图模板不应发送 img_ids");
    DOODLE_CHICK(!l_body.contains("img_url") && !l_body.contains("img_urls"), "单图模板不应发送图片 URL");
    DOODLE_CHICK(!l_body.contains("aspect_ratio"), "单图模板不应发送 aspect_ratio");
  });

  l_result["submit_template_duplicate_images_uploads_once"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_upload_target}, {make_upload_ok(555)}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_image_target}, {make_create_ok()}
    );
    auto l_request = make_template_request(false, false);
    const auto l_url = l_request.at("content").at(0).at("image_url").at("url").get<std::string>();
    l_request["content"].push_back(
        nlohmann::json{
            {"type", "image_url"},
            {"role", "reference_image"},
            {"image_url", {{"url", l_url}}},
        }
    );
    auto l_res = await_sync(l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, l_request)));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::queued, "重复图片模板提交失败");
    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(l_received.size() == 2, "同一图片 URL 只应上传一次, 实际请求数 {}", l_received.size());
    const auto& l_body = std::get<nlohmann::json>(l_received.back().body_);
    const auto& l_ids  = l_body.at("img_ids");
    DOODLE_CHICK(l_ids.is_array() && l_ids.size() == 2, "重复图片仍应按顺序发送两个 img_ids");
    DOODLE_CHICK(l_ids.at(0) == 555 && l_ids.at(1) == 555, "重复图片 img_ids 不匹配");
  });

  l_result["submit_business_error_non_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_pai_error(400017, "Invalid parameter: prompt", boost::beast::http::status::bad_request)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "400017 应失败");
    DOODLE_CHICK(!l_res.need_retry_, "400017 不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("ErrCode", -1) == 400017, "原始错误码未保留");
    DOODLE_CHICK(
        l_res.data_response_.value("ErrMsg", std::string{}) == "Invalid parameter: prompt", "原始错误信息未保留"
    );
  });

  l_result["submit_429_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_pai_error(712008, "rate limited", boost::beast::http::status::too_many_requests)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "429 应失败");
    DOODLE_CHICK(l_res.need_retry_, "429 应标记 need_retry");
  });

  l_result["submit_500_business_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_pai_error(500069, "high load", boost::beast::http::status::internal_server_error)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "500 应失败");
    DOODLE_CHICK(l_res.need_retry_, "500069 应标记 need_retry");
  });

  l_result["submit_200_business_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_pai_error(712008, "Request too fast", boost::beast::http::status::ok)}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "业务码错误应失败");
    DOODLE_CHICK(l_res.need_retry_, "200 + 712008 应标记 need_retry");
  });

  l_result["submit_missing_video_id_fails"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_json_response(
            boost::beast::http::status::ok,
            nlohmann::json{{"ErrCode", 0}, {"ErrMsg", "Success"}, {"Resp", nlohmann::json::object()}}
        )}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "缺少 video_id 应失败");
    DOODLE_CHICK(l_res.task_id_.empty(), "缺少 video_id 时 task_id 应为空");
    DOODLE_CHICK(!l_res.need_retry_, "缺少 video_id 不应重试");
  });

  l_result["submit_resp_null_fails"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_text_target},
        {make_json_response(
            boost::beast::http::status::ok,
            nlohmann::json{{"ErrCode", 0}, {"ErrMsg", "Success"}, {"Resp", nullptr}}
        )}
    );
    auto l_res = await_sync(
        l_client.submit_task(make_task(doodle::seedance2::task_status::preparing, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "Resp 为空应失败");
    DOODLE_CHICK(!l_res.need_retry_, "Resp 为空不应重试");
  });

  l_result["submit_picture_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_task   = make_task(doodle::seedance2::task_status::preparing, make_text_request());
    l_task.type_  = doodle::seedance2::task_type::picture;
    auto l_res    = await_sync(l_client.submit_task(l_task));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "图片任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "图片任务不应发出网络请求");
  });

  l_result["submit_inference_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_task   = make_task(doodle::seedance2::task_status::preparing, make_text_request());
    l_task.type_  = doodle::seedance2::task_type::inference;
    auto l_res    = await_sync(l_client.submit_task(l_task));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "推理任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "推理任务不应发出网络请求");
  });

  l_result["collect_text_info"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request();
    l_request["content"] = nlohmann::json::array(
        {nlohmann::json{{"type", "text"}, {"text", "line one"}},
         nlohmann::json{{"type", "text"}, {"text", "line two"}}}
    );
    auto l_info = l_client.collect_request_info(l_request);
    DOODLE_CHICK(l_info.model_ == "v6-max", "model 不匹配: {}", l_info.model_);
    DOODLE_CHICK(l_info.resolution_ == "720p", "resolution 不匹配: {}", l_info.resolution_);
    DOODLE_CHICK(l_info.text_prompt_ == "line one\nline two", "text_prompt 不匹配: {}", l_info.text_prompt_);
  });

  l_result["collect_image_info"] = run_case([&] {
    auto l_client = make_client();
    auto l_info   = l_client.collect_request_info(make_image_request());
    DOODLE_CHICK(l_info.model_ == "v6-max", "model 不匹配");
    DOODLE_CHICK(l_info.resolution_ == "720p", "resolution 不匹配: {}", l_info.resolution_);
    DOODLE_CHICK(l_info.text_prompt_ == "first prompt", "text_prompt 不匹配: {}", l_info.text_prompt_);
  });

  l_result["collect_template_info"] = run_case([&] {
    auto l_client           = make_client();
    auto l_request          = make_template_request(true, false);
    l_request["model"]      = "v5.6";
    l_request["resolution"] = "1080p";
    l_request["duration"]   = 10;
    auto l_info             = l_client.collect_request_info(l_request);
    DOODLE_CHICK(l_info.model_ == "v5.6", "model 不匹配");
    DOODLE_CHICK(l_info.resolution_ == "1080p", "resolution 不匹配");
    DOODLE_CHICK(l_info.text_prompt_.empty(), "无文本模板 text_prompt 应为空");
  });

  l_result["invalid_model_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request();
    l_request["model"] = "v8";
    DOODLE_CHICK(collect_throws(l_client, l_request), "未登记模型应抛 bad_request");
    l_request["model"] = "";
    DOODLE_CHICK(collect_throws(l_client, l_request), "空模型应抛 bad_request");
  });

  l_result["invalid_resolution_throws"] = run_case([&] {
    auto l_client = make_client();
    for (const auto* l_resolution : {"2k", "4k"}) {
      auto l_request           = make_text_request("v6-max");
      l_request["resolution"] = l_resolution;
      DOODLE_CHICK(collect_throws(l_client, l_request), "v6-max 非法分辨率 {} 应抛 bad_request", l_resolution);
    }
    for (const auto* l_resolution : {"360p", "540p"}) {
      auto l_request           = make_text_request("v7", "480p");
      l_request["resolution"] = l_resolution;
      DOODLE_CHICK(collect_throws(l_client, l_request), "v7 非法分辨率 {} 应抛 bad_request", l_resolution);
    }
    auto l_missing_res = make_text_request();
    l_missing_res.erase("resolution");
    DOODLE_CHICK(collect_throws(l_client, l_missing_res), "缺少 resolution 应抛 bad_request");
  });

  l_result["invalid_duration_throws"] = run_case([&] {
    auto l_client = make_client();
    for (const auto l_duration : {0, 16}) {
      auto l_request         = make_text_request("v6-max", "720p", l_duration);
      DOODLE_CHICK(collect_throws(l_client, l_request), "v6-max 非法时长 {} 应抛 bad_request", l_duration);
    }
    for (const auto l_duration : {6, 10}) {
      auto l_request = make_text_request("v5", "720p", l_duration);
      DOODLE_CHICK(collect_throws(l_client, l_request), "v5 非法时长 {} 应抛 bad_request", l_duration);
    }
    auto l_v56_6 = make_text_request("v5.6", "720p", 6);
    DOODLE_CHICK(collect_throws(l_client, l_v56_6), "v5.6 非法时长 6 应抛 bad_request");
    auto l_v56_10_1080 = make_text_request("v5.6", "1080p", 10);
    DOODLE_CHICK(collect_throws(l_client, l_v56_10_1080), "v5.6 1080p 不支持 10 秒");
    auto l_v7_61 = make_text_request("v7", "720p", 61);
    DOODLE_CHICK(collect_throws(l_client, l_v7_61), "v7 超过 60 秒应抛 bad_request");
  });

  l_result["invalid_ratio_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request();
    l_request["ratio"] = "2:1";
    DOODLE_CHICK(collect_throws(l_client, l_request), "非法比例应抛 bad_request");
    auto l_v5_ratio = make_text_request("v5");
    l_v5_ratio["ratio"] = "21:9";
    DOODLE_CHICK(collect_throws(l_client, l_v5_ratio), "v5 不支持 21:9 应抛 bad_request");
    auto l_missing_ratio = make_text_request();
    l_missing_ratio.erase("ratio");
    DOODLE_CHICK(collect_throws(l_client, l_missing_ratio), "文生视频缺少 ratio 应抛 bad_request");
  });

  l_result["invalid_seed_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request();
    l_request["seed"] = -1;
    DOODLE_CHICK(collect_throws(l_client, l_request), "负 seed 应抛 bad_request");
  });

  l_result["empty_prompt_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = nlohmann::json{
        {"model", "v6-max"},
        {"content", nlohmann::json::array()},
        {"resolution", "720p"},
        {"ratio", "16:9"},
        {"duration", 5},
    };
    DOODLE_CHICK(collect_throws(l_client, l_request), "空提示词应抛 bad_request");
  });

  l_result["i2v_missing_prompt_non_v7_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"].erase(0);
    DOODLE_CHICK(collect_throws(l_client, l_request), "非 v7 图生视频缺少提示词应抛 bad_request");
  });

  l_result["i2v_v7_without_prompt_ok"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request("v7");
    l_request["content"].erase(0);
    auto l_info = l_client.collect_request_info(l_request);
    DOODLE_CHICK(l_info.model_ == "v7", "model 不匹配");
    DOODLE_CHICK(l_info.text_prompt_.empty(), "v7 无提示词时 text_prompt 应为空");
  });

  l_result["i2v_ratio_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["ratio"] = "16:9";
    DOODLE_CHICK(collect_throws(l_client, l_request), "图生视频传 ratio 应抛 bad_request");
  });

  l_result["i2v_multi_without_template_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"].push_back(
        nlohmann::json{
            {"type", "image_url"},
            {"role", "reference_image"},
            {"image_url", {{"url", make_picture_url(".jpg")}}},
        }
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "无 template_id 的多图应抛 bad_request");
  });

  l_result["i2v_external_url_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"][1]["image_url"]["url"] = "https://cdn.example.com/first.png";
    DOODLE_CHICK(collect_throws(l_client, l_request), "外部图片 URL 应抛 bad_request");
  });

  l_result["i2v_bad_image_ext_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"][1]["image_url"]["url"] = make_picture_url(".gif");
    DOODLE_CHICK(collect_throws(l_client, l_request), "不支持的图片扩展名应抛 bad_request");
  });

  l_result["i2v_unsupported_content_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"].push_back(
        nlohmann::json{{"type", "video_url"}, {"video_url", {{"url", "https://cdn.example.com/ref.mp4"}}}}
    );
    DOODLE_CHICK(collect_throws(l_client, l_request), "图生视频传视频内容应抛 bad_request");
    auto l_audio = make_text_request();
    l_audio["content"].push_back(
        nlohmann::json{{"type", "audio_url"}, {"audio_url", {{"url", "https://cdn.example.com/ref.mp3"}}}}
    );
    DOODLE_CHICK(collect_throws(l_client, l_audio), "文生视频传音频内容应抛 bad_request");
  });

  l_result["i2v_empty_url_throws"] = run_case([&] {
    auto l_client  = make_client();
    auto l_request = make_image_request();
    l_request["content"][1]["image_url"]["url"] = "";
    DOODLE_CHICK(collect_throws(l_client, l_request), "空图片 URL 应抛 bad_request");
  });

  l_result["template_validation_throws"] = run_case([&] {
    auto l_client = make_client();
    for (const auto* l_model : {"v7", "v6-max"}) {
      auto l_request     = make_template_request(true, true);
      l_request["model"] = l_model;
      DOODLE_CHICK(collect_throws(l_client, l_request), "模型 {} 不支持模板应抛 bad_request", l_model);
    }
    auto l_bad_id = make_template_request();
    l_bad_id["template_id"] = 0;
    DOODLE_CHICK(collect_throws(l_client, l_bad_id), "template_id=0 应抛 bad_request");
    auto l_audio = make_template_request();
    l_audio["generate_audio"] = true;
    DOODLE_CHICK(collect_throws(l_client, l_audio), "模板开启 generate_audio 应抛 bad_request");
  });

  l_result["audio_v5_throws"] = run_case([&] {
    auto l_client = make_client();
    auto l_request = make_text_request("v5", "720p", 5);
    l_request["generate_audio"] = true;
    DOODLE_CHICK(collect_throws(l_client, l_request), "v5 开启音频应抛 bad_request");
    l_request["generate_audio"] = false;
    auto l_info = l_client.collect_request_info(l_request);
    DOODLE_CHICK(l_info.model_ == "v5", "v5 关闭音频应允许");
  });

  l_result["query_target_and_headers"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_query_ok(make_query_resp(9))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "status=9 应映射为 queued: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_task_id, "task_id 丢失");
    const auto& l_req = l_client.main_sender()->received().front();
    DOODLE_CHICK(l_req.method_ == boost::beast::http::verb::get, "查询方法不是 GET");
    DOODLE_CHICK(
        l_req.target_ == std::string{k_result_target} + std::string{k_mock_task_id}, "查询 target 不匹配: {}",
        l_req.target_
    );
    DOODLE_CHICK(header_value(l_req, "API-KEY") == "mock-token", "查询 API-KEY 头不匹配");
    DOODLE_CHICK(is_uuid_like(header_value(l_req, "Ai-trace-id")), "查询 Ai-trace-id 不是 UUID");
  });

  l_result["query_trace_id_unique"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_query_ok(make_query_resp(9)), make_query_ok(make_query_resp(3))}
    );
    auto l_task = make_task(doodle::seedance2::task_status::queued, make_text_request(), std::string{k_mock_task_id});
    await_sync(l_client.query_task(l_task));
    await_sync(l_client.query_task(l_task));
    DOODLE_CHICK(l_client.main_sender()->received().size() == 2, "应发出两次查询请求");
    const auto l_first  = header_value(l_client.main_sender()->received().at(0), "Ai-trace-id");
    const auto l_second = header_value(l_client.main_sender()->received().at(1), "Ai-trace-id");
    DOODLE_CHICK(is_uuid_like(l_first) && is_uuid_like(l_second), "trace id 格式不对");
    DOODLE_CHICK(l_first != l_second, "每次请求的 Ai-trace-id 应唯一");
  });

  l_result["query_status_mapping"] = run_case([&] {
    auto l_client = make_client();
    struct status_case_t {
      int status_;
      doodle::seedance2::task_status expected_;
    };
    const status_case_t l_cases[] = {
        {9, doodle::seedance2::task_status::queued},
        {5, doodle::seedance2::task_status::queued},
        {3, doodle::seedance2::task_status::running},
        {4, doodle::seedance2::task_status::running},
        {10, doodle::seedance2::task_status::running},
        {7, doodle::seedance2::task_status::violation},
        {8, doodle::seedance2::task_status::failed},
        {0, doodle::seedance2::task_status::cancelled},
    };
    for (const auto& l_case : l_cases) {
      auto l_case_client = make_client();
      l_case_client.main_sender()->add_rule(
          boost::beast::http::verb::get, std::string{k_result_target},
          {make_query_ok(make_query_resp(l_case.status_))}
      );
      auto l_res = await_sync(l_case_client.query_task(
          make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
      ));
      DOODLE_CHICK(
          l_res.status_ == l_case.expected_, "status={} 映射错误, 实际 {}",
          l_case.status_, static_cast<int>(l_res.status_)
      );
      if (l_case.expected_ != doodle::seedance2::task_status::queued &&
          l_case.expected_ != doodle::seedance2::task_status::running) {
        DOODLE_CHICK(l_res.completion_tokens_ == 0, "失败/违规/取消状态不应计费");
        DOODLE_CHICK(l_res.result_files_.empty(), "失败/违规/取消状态不应有结果文件");
      }
    }
  });

  l_result["query_succeeded_credits_tokens"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_query_ok(make_query_resp(1, true, nlohmann::json(60)))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::succeeded, "应成功: {}", static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_files_.size() == 1, "未取到视频 url");
    DOODLE_CHICK(l_res.result_files_.front() == k_mock_video_url, "视频 url 不匹配");
    DOODLE_CHICK(l_res.completion_tokens_ == 22857, "60 credits 应折算 22857 token, 实际 {}", l_res.completion_tokens_);
    DOODLE_CHICK(l_res.data_response_.at("Resp").is_object(), "查询原始响应 Resp 未保留");
  });

  l_result["query_succeeded_credits_string"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_query_ok(make_query_resp(1, true, nlohmann::json("60")))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::succeeded, "应成功");
    DOODLE_CHICK(l_res.completion_tokens_ == 22857, "字符串 credits 应正常结算: {}", l_res.completion_tokens_);
  });

  l_result["query_succeeded_missing_credits_uses_prededuct"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_query_ok(make_query_resp(1, true, std::nullopt))}
    );
    auto l_task = make_task(
        doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id}
    );
    l_task.completion_tokens_ = 1371429;
    auto l_res                = await_sync(l_client.query_task(l_task));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::succeeded, "应成功");
    DOODLE_CHICK(l_res.completion_tokens_ == 1371429, "缺 credits 应按预扣结算: {}", l_res.completion_tokens_);
    DOODLE_CHICK(l_res.result_files_.size() == 1, "缺 credits 时仍应取到视频 url");
  });

  l_result["query_succeeded_no_url_fails"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_query_ok(make_query_resp(1, false, nlohmann::json(60)))}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "无视频输出应判失败");
    DOODLE_CHICK(l_res.completion_tokens_ == 0, "无视频输出不应计费");
    DOODLE_CHICK(l_res.result_files_.empty(), "无视频输出不应有结果文件");
  });

  l_result["query_business_failed_zero_tokens"] = run_case([&] {
    auto l_client = make_client();
    auto l_resp   = make_query_resp(8, false, nlohmann::json(60));
    l_resp["customer_paths"] = nlohmann::json{{"reason", "moderation"}};
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target}, {make_query_ok(l_resp)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "status=8 应映射为 failed");
    DOODLE_CHICK(l_res.completion_tokens_ == 0, "失败不应计费");
    DOODLE_CHICK(l_res.result_files_.empty(), "失败不应有结果文件");
    DOODLE_CHICK(
        l_res.data_response_.at("Resp").at("customer_paths").value("reason", std::string{}) == "moderation",
        "失败原始响应未保留"
    );
  });

  l_result["query_empty_task_id_fails"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(
        l_client.query_task(make_task(doodle::seedance2::task_status::queued, make_text_request()))
    );
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::failed, "空 task_id 应失败");
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "空 task_id 不应发出请求");
    DOODLE_CHICK(l_res.data_response_.contains("error"), "空 task_id 应写 error");
  });

  l_result["query_401_keeps_queued"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_pai_error(10005, "apiKey is not registered", boost::beast::http::status::unauthorized)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::queued, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::queued, "401 应保持 queued");
    DOODLE_CHICK(!l_res.need_retry_, "查询失败不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("ErrCode", -1) == 10005, "401 原始错误未保留");
  });

  l_result["query_500_keeps_running"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_pai_error(500069, "High load", boost::beast::http::status::internal_server_error)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::running, "查询 500 应保持 running");
    DOODLE_CHICK(!l_res.need_retry_, "查询 500 不应标记 need_retry");
  });

  l_result["query_429_keeps_running_no_resubmit"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_pai_error(712008, "Request too fast", boost::beast::http::status::too_many_requests)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::running, "查询 429 应保持 running");
    DOODLE_CHICK(!l_res.need_retry_, "查询 429 不应标记 need_retry, 否则会重复提交");
    DOODLE_CHICK(l_res.data_response_.value("ErrCode", -1) == 712008, "429 原始错误未保留");
  });

  l_result["query_200_business_error_keeps_state"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_result_target},
        {make_pai_error(400017, "Invalid parameter", boost::beast::http::status::ok)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(doodle::seedance2::task_status::running, make_text_request(), std::string{k_mock_task_id})
    ));
    DOODLE_CHICK(l_res.status_ == doodle::seedance2::task_status::running, "HTTP 200 + ErrCode 应保持 running");
    DOODLE_CHICK(!l_res.need_retry_, "查询业务错误不应标记 need_retry");
    DOODLE_CHICK(l_res.data_response_.value("ErrMsg", std::string{}) == "Invalid parameter", "业务错误信息未保留");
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
    DOODLE_CHICK(l_data.result_file_paths_.front() == FSys::path{"mock-video.mp4"}, "下载路径不匹配");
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
    auto l_tokens = l_client.default_consumed_tokens(doodle::seedance2::task_type::video);
    DOODLE_CHICK(l_tokens == 1371429, "视频预扣 token 应为 1371429, 实际 {}", l_tokens);
  });

  l_result["default_tokens_non_video_throws"] = run_case([&] {
    auto l_client = make_client();
    DOODLE_CHICK(
        await_throws([&] { (void)l_client.default_consumed_tokens(doodle::seedance2::task_type::picture); }),
        "picture 预扣应抛异常"
    );
    DOODLE_CHICK(
        await_throws([&] { (void)l_client.default_consumed_tokens(doodle::seedance2::task_type::inference); }),
        "inference 预扣应抛异常"
    );
  });

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
