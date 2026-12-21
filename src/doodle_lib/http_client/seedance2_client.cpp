#include "seedance2_client.h"

#include "doodle_core/configure/static_value.h"
#include <doodle_core/exception/exception.h>
#include <doodle_core/lib_warp/boost_uuid_warp.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/ffmpeg_video.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/lib_warp/boost_fmt_beast.h>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/deferred.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <fmt/format.h>

namespace doodle::http {

namespace {
constexpr std::string_view g_generations_path{"/api/v3/contents/generations/tasks"};
constexpr std::string_view g_responses_path{"/api/v3/responses"};
constexpr std::string_view k_pictures{"/api/seedance2/pictures/"};
constexpr std::string_view k_pictures_8n_1{"/api/seedance2/pictures_8n_1/"};

constexpr std::size_t k_max_text_items{1};
constexpr std::size_t k_max_first_frame{1};
constexpr std::size_t k_max_last_frame{1};
constexpr std::size_t k_max_reference_image{30};
constexpr std::size_t k_max_reference_video{10};
constexpr std::size_t k_max_reference_audio{10};
constexpr std::int32_t k_min_duration{4};
constexpr std::int32_t k_max_duration{30};
constexpr std::int32_t k_auto_duration{-1};

constexpr std::string_view k_supported_resolutions[]{"480p", "720p", "1080p", "4k"};
constexpr std::string_view k_supported_ratios[]{"16:9", "4:3", "1:1", "3:4", "9:16", "21:9", "adaptive"};
}  // namespace

// ─── 工具方法 ────────────────────────────────────────────────────────────────

doodle::seedance2::task_status seedance2_client::parse_status(const nlohmann::json& in_body) {
  return in_body.contains("status") ? in_body.at("status").get<doodle::seedance2::task_status>()
                                    : doodle::seedance2::task_status::failed;
}

bool seedance2_client::is_retryable_error(const nlohmann::json& in_body) {
  if (!in_body.is_object()) return false;
  if (!in_body.contains("error")) return false;
  const auto& l_error = in_body.at("error");
  if (!l_error.is_object()) return false;
  auto l_message = l_error.value("message", std::string{});
  return l_message.find("timeout while fetching resource") != std::string::npos;
}

// ─── 子类方法 ─────────────────────────────────────────────────────────────────

ai_client_base::request_info_t seedance2_client::collect_request_info(const nlohmann::json& in_request) const {
  request_info_t l_info{};
  if (in_request.contains("model")) l_info.model_ = in_request.at("model").get<std::string>();
  if (in_request.contains("resolution")) l_info.resolution_ = in_request.at("resolution").get<std::string>();
  if (in_request.contains("instructions"))
    l_info.text_prompt_ += in_request.at("instructions").get<std::string>() + "\n";
  if (in_request.contains("input_text")) l_info.text_prompt_ += in_request.at("input_text").get<std::string>() + "\n";
  if (in_request.contains("content") && in_request.at("content").is_array())
    for (const auto& l_value : in_request.at("content"))
      if (l_value.contains("type") && l_value.at("type").get<std::string>() == "text" && l_value.contains("text"))
        l_info.text_prompt_ += l_value.at("text").get<std::string>() + "\n";

  if (!in_request.contains("content")) return l_info;
  const auto l_req          = in_request.get<doodle::seedance2::video_request_t>();

  const auto l_first_frames     = l_req.image_urls(doodle::seedance2::video_image_role::first_frame);
  const auto l_last_frames      = l_req.image_urls(doodle::seedance2::video_image_role::last_frame);
  const auto l_references       = l_req.image_urls(doodle::seedance2::video_image_role::reference_image);
  const auto l_reference_videos = l_req.count(doodle::seedance2::video_content_type::video);
  const auto l_reference_audios = l_req.count(doodle::seedance2::video_content_type::audio);
  DOODLE_CHICK_HTTP(
      l_first_frames.size() <= k_max_first_frame && l_last_frames.size() <= k_max_last_frame, bad_request,
      "首帧最多 {} 张、尾帧最多 {} 张, 收到 {} 张首帧、{} 张尾帧", k_max_first_frame, k_max_last_frame,
      l_first_frames.size(), l_last_frames.size()
  );
  DOODLE_CHICK_HTTP(
      l_references.size() <= k_max_reference_image, bad_request, "参考图最多 {} 张, 收到 {} 张", k_max_reference_image,
      l_references.size()
  );
  DOODLE_CHICK_HTTP(
      l_first_frames.empty() || (l_references.empty() && l_reference_videos == 0 && l_reference_audios == 0),
      bad_request, "首帧生视频与全模态参考生视频互斥, 不可同时传入首帧与参考图/参考视频/参考音频"
  );
  DOODLE_CHICK_HTTP(l_last_frames.empty() || !l_first_frames.empty(), bad_request, "传入尾帧时必须同时传入首帧");
  DOODLE_CHICK_HTTP(
      l_reference_videos <= k_max_reference_video, bad_request, "参考视频最多 {} 个, 收到 {}", k_max_reference_video,
      l_reference_videos
  );
  DOODLE_CHICK_HTTP(
      l_reference_audios <= k_max_reference_audio, bad_request, "参考音频最多 {} 段, 收到 {}", k_max_reference_audio,
      l_reference_audios
  );
  DOODLE_CHICK_HTTP(
      l_req.text_items().size() <= k_max_text_items, bad_request, "文本项最多 {} 条, 收到 {}", k_max_text_items,
      l_req.text_items().size()
  );
  const auto l_resolution = l_req.resolution_.value_or(std::string{});
  DOODLE_CHICK_HTTP(
      l_resolution.empty() ||
          std::ranges::find(k_supported_resolutions, l_resolution) != std::end(k_supported_resolutions),
      bad_request, "分辨率只支持 480p / 720p / 1080p / 4k, 收到 {}", l_resolution
  );
  const auto l_ratio = l_req.ratio_.value_or(std::string{});
  DOODLE_CHICK_HTTP(
      l_ratio.empty() || std::ranges::find(k_supported_ratios, l_ratio) != std::end(k_supported_ratios), bad_request,
      "宽高比只支持 16:9 / 4:3 / 1:1 / 3:4 / 9:16 / 21:9 / adaptive, 收到 {}", l_ratio
  );
  if (l_req.duration_) {
    DOODLE_CHICK_HTTP(
        *l_req.duration_ == k_auto_duration ||
            (*l_req.duration_ >= k_min_duration && *l_req.duration_ <= k_max_duration),
        bad_request, "时长必须为 {} 或在 [{}, {}] 秒内, 收到 {}", k_auto_duration, k_min_duration, k_max_duration,
        *l_req.duration_
    );
  }
  return l_info;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> seedance2_client::submit_task(
    const doodle::seedance2::task& in_task
) {
  auto l_ip          = co_await get_ip_str();

  auto l_gen_request = in_task.data_request_.get<generation_request_t>();
  if (l_gen_request.model_.starts_with("doubao-seedance-2-5")) {
    for (auto& l_content : l_gen_request.content_) {
      if (l_content.type_ != doodle::seedance2::video_content_type::video) continue;
      auto& l_url           = l_content.url_;
      const auto l_is_video = l_url.ends_with(".mp4") || l_url.ends_with(".mov") || l_url.ends_with(".avi");
      if (!l_is_video || !l_url.starts_with(k_pictures)) continue;
      const auto l_path =
          std::string_view{l_url}.substr(l_url.size() < k_pictures.size() ? l_url.size() : k_pictures.size());
      l_url = fmt::format("{}{}", k_pictures_8n_1, l_path);
    }
  }

  const auto l_uid = in_task.user_id_.is_nil() ? std::string{} : boost::uuids::to_string(in_task.user_id_);
  for (auto& l_content : l_gen_request.content_)
    if (l_content.type_ != doodle::seedance2::video_content_type::draft_task && !l_content.url_.empty())
      l_content.url_ = to_public_url(l_content.url_, l_ip, url_sign_secret_, l_uid);

  auto l_req = nlohmann::json{} = l_gen_request;

  http_request_t l_request_body{};
  l_request_body.method_             = boost::beast::http::verb::post;
  l_request_body.target_             = std::string{g_generations_path};
  l_request_body.body_               = l_req;
  l_request_body.response_body_type_ = http_response_body_type::json;
  l_request_body.timeout_            = 300s;
  l_request_body.header_.set(boost::beast::http::field::content_type, "application/json");
  l_request_body.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_request_body.header_.set(boost::beast::http::field::accept, "application/json");
  l_request_body.header_.set(
      boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle"
  );

  http_response_t l_res{};
  l_res = co_await sender_->send(l_request_body);

  run_task_result_t l_result;
  l_result.data_response_ = std::get<nlohmann::json>(l_res.body_);
  if (l_result.data_response_.contains("id") && l_res.result_ == boost::beast::http::status::ok &&
      !l_result.data_response_.at("id").get<std::string>().empty())
    l_result.task_id_ = l_result.data_response_.at("id").get<std::string>();

  l_result.status_ =
      l_result.task_id_.empty() ? doodle::seedance2::task_status::failed : doodle::seedance2::task_status::queued;
  l_result.need_retry_ = is_retryable_error(l_result.data_response_);

  co_return l_result;
}

// ─── 推理 (Responses API) ────────────────────────────────────────────────────

ai_client_base::run_task_result_t seedance2_client::parse_inference_response(
    const nlohmann::json& in_body, int in_status_code
) {
  run_task_result_t l_result{};
  l_result.data_response_ = in_body;
  l_result.need_retry_    = is_retryable_error(in_body);

  if (in_body.contains("id") && in_body.at("id").is_string()) l_result.task_id_ = in_body.at("id").get<std::string>();

  const bool l_http_ok = in_status_code >= 200 && in_status_code < 300;
  if (l_http_ok && !in_body.contains("error")) {
    const auto l_status =
        in_body.contains("status") && in_body.at("status").is_string() ? in_body.at("status").get<std::string>() : "";
    // 没有 status 字段的兼容实现: 有 output 就当作成功
    l_result.status_ = (l_status == "completed" || (l_status.empty() && in_body.contains("output")))
                           ? doodle::seedance2::task_status::succeeded
                           : doodle::seedance2::task_status::failed;
  } else {
    l_result.status_ = doodle::seedance2::task_status::failed;
  }
  if (in_body.contains("usage") && in_body.at("usage").is_object()) {
    const auto& l_usage     = in_body.at("usage");
    l_result.input_tokens_  = l_usage.value("input_tokens", std::int64_t{0});
    l_result.output_tokens_ = l_usage.value("output_tokens", std::int64_t{0});
    l_result.total_tokens_  = l_usage.value("total_tokens", std::int64_t{0});
  }
  return l_result;
}

boost::asio::experimental::generator<ai_client_base::run_infer_task_result_t> seedance2_client::run_infer_task(
    const doodle::seedance2::task& in_task
) {
  return run_infer_task_impl(boost::asio::any_io_executor{g_io_context().get_executor()}, this, in_task);
}

boost::asio::experimental::generator<ai_client_base::run_infer_task_result_t> seedance2_client::run_infer_task_impl(
    boost::asio::any_io_executor in_executor, seedance2_client* in_self, doodle::seedance2::task in_task
) {
  const auto l_uid = in_task.user_id_.is_nil() ? std::string{} : boost::uuids::to_string(in_task.user_id_);

  auto l_body      = in_task.data_request_;
  l_body["store"]  = false;
  l_body["stream"] = true;

  // 每次尝试都重新取 IP 并**重新签名**
  auto l_ip       = co_await boost::asio::co_spawn(in_executor, in_self->get_ip_str(), boost::asio::deferred);
  auto l_req_json = add_ip_to_req(l_body, l_ip, in_self->url_sign_secret_, l_uid);

  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::post;
  l_request.target_             = std::string{g_responses_path};
  l_request.body_               = l_req_json;
  l_request.timeout_            = doodle_config::g_ark_inference_timeout;
  l_request.header_.set(boost::beast::http::field::content_type, "application/json");
  l_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", in_self->token_));
  l_request.header_.set(boost::beast::http::field::accept, "text/event-stream");
  l_request.header_.set(boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle");

  nlohmann::json l_usage{};
  auto l_stream = in_self->sender_->send_stream(l_request);
  while (auto l_event = co_await l_stream) {
    if ((l_event->event_ == "response.completed" || l_event->event_ == "response.incomplete" ||
         l_event->event_ == "response.failed") &&
        !l_event->data_.empty()) {
      auto l_json = nlohmann::json::parse(l_event->data_);
      if (l_json.contains("response") && l_json.at("response").is_object() &&
          l_json.at("response").contains("usage") && l_json.at("response").at("usage").is_object())
        l_usage = l_json.at("response").at("usage");
    }
    co_yield run_infer_task_result_t{.event_ = std::move(*l_event), .usage_ = l_usage};
  }
}

boost::asio::awaitable<ai_client_base::run_task_result_t> seedance2_client::query_task(
    const doodle::seedance2::task& in_task
) {
  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::get;
  l_request.target_             = fmt::format("/api/v3/contents/generations/tasks/{}", in_task.task_id_);
  l_request.response_body_type_ = http_response_body_type::json;
  l_request.header_.set(boost::beast::http::field::content_type, "application/json");
  l_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_request.header_.set(boost::beast::http::field::accept, "application/json");
  l_request.header_.set(boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle");

  const auto l_res = co_await sender_->send(l_request);
  DOODLE_CHICK(
      l_res.result_ == boost::beast::http::status::ok, "query_task error: {} {}", l_res.result_,
      std::get<nlohmann::json>(l_res.body_).dump()
  );

  run_task_result_t l_result;
  l_result.data_response_ = std::get<nlohmann::json>(l_res.body_);
  l_result.status_        = parse_status(l_result.data_response_);
  l_result.need_retry_    = is_retryable_error(l_result.data_response_);

  if (l_result.data_response_.contains("content") && l_result.data_response_.at("content").contains("video_url"))
    l_result.result_files_.push_back(l_result.data_response_.at("content").at("video_url").get<std::string>());
  if (l_result.data_response_.contains("usage") && l_result.data_response_.at("usage").contains("completion_tokens"))
    l_result.completion_tokens_ = l_result.data_response_.at("usage").at("completion_tokens").get<std::int64_t>();

  co_return l_result;
}

boost::asio::awaitable<void> seedance2_client::cancel_task(const std::string& in_task_id) {
  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::delete_;
  l_request.target_             = fmt::format("/api/v3/contents/generations/tasks/{}", in_task_id);
  l_request.response_body_type_ = http_response_body_type::empty;
  l_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_request.header_.set(boost::beast::http::field::accept, "application/json");
  l_request.header_.set(boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle");
  const auto l_res = co_await sender_->send(l_request);
  DOODLE_CHICK(l_res.result_ == boost::beast::http::status::ok, "cancel_task error: {}", l_res.result_);
}

boost::asio::awaitable<void> seedance2_client::download_result(run_task_result_t& in_data) {
  for (auto& l_url : in_data.result_files_) {
    auto l_raw_file = co_await download_raw_file(l_url);
    if (l_raw_file.empty()) continue;  // 下载失败, 但不抛异常, 让调用方自己处理
    auto l_adj_file =
        l_raw_file.parent_path() / (l_raw_file.stem().string() + "_adj" + l_raw_file.extension().string());
    ffmpeg_video_resize{l_raw_file, l_adj_file, core_set::get_set().get_uuid()}.process();
    FSys::remove(l_raw_file);
    in_data.result_file_paths_.push_back(l_adj_file);
  }
}

std::size_t seedance2_client::default_consumed_tokens(const doodle::seedance2::task_type& in_task_type) const {
  switch (in_task_type) {
    case doodle::seedance2::task_type::video:
      return doodle_config::g_max_task_completion_tokens;
    case doodle::seedance2::task_type::inference:
      return doodle_config::g_ark_inference_default_consumed_tokens;
    default:
      return 5000;
  }
}

}  // namespace doodle::http
