#include "kling_client.h"

#include <doodle_core/configure/static_value.h>
#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/lib_warp/boost_fmt_beast.h>
#include <doodle_lib/logger/logger.h>

#include <boost/uuid/uuid_io.hpp>

#include <cmath>
#include <cstdlib>
#include <fmt/format.h>

namespace doodle::http {

namespace {

constexpr std::string_view g_tasks_path{"/tasks"};
constexpr std::chrono::seconds g_request_timeout{300};
constexpr std::int32_t g_min_duration{3};
constexpr std::int32_t g_max_duration{45};
constexpr std::string_view g_hd_resolution{"480p"};
constexpr std::string_view g_full_resolution{"1080p"};
constexpr std::string_view g_default_resolution{"1080p"};
constexpr std::string_view g_draft_resolution{"1080p"};

struct model_info {
  std::string_view model_;
  std::string_view text_to_video_;
  std::string_view image_to_video_;
  std::string_view draft_to_video_;
  double cny_480p_per_second_;
  double cny_1080p_per_second_;
  double cny_draft_per_second_;
};

constexpr model_info g_model_infos[] = {
    {"kling-4.5-preview",
     "/text-to-video/kling-4.5-preview",
     "/image-to-video/kling-4.5-preview",
     "/draft-to-video/kling-4.5-preview",
     0.3,
     1.2,
     1.2},
};

const model_info& find_model_info(std::string_view in_model) {
  for (const auto& l_info : g_model_infos)
    if (l_info.model_ == in_model) return l_info;
  throw_exception(
      http_request_error{
          boost::beast::http::status::bad_request,
          fmt::format("Kling 后端不支持的模型 {}, 仅支持 kling-4.5-preview", in_model)
      }
  );
}

bool is_valid_resolution(std::string_view in_resolution) {
  return in_resolution == g_hd_resolution || in_resolution == g_full_resolution;
}

bool is_valid_aspect_ratio(std::string_view in_ratio) {
  constexpr std::string_view g_aspect_ratios[]{"21:9", "16:9", "4:3", "1:1", "3:4", "9:16", "adaptive"};
  for (const auto l_ratio : g_aspect_ratios)
    if (l_ratio == in_ratio) return true;
  return false;
}

bool is_retryable_http_status(boost::beast::http::status in_status) {
  using boost::beast::http::status;
  return in_status == status::too_many_requests || in_status == status::internal_server_error ||
         in_status == status::bad_gateway || in_status == status::service_unavailable ||
         in_status == status::gateway_timeout;
}

bool is_retryable_business_code(int in_code) {
  return in_code == 1302 || in_code == 1303 || in_code == 5000 || in_code == 5001 || in_code == 5002;
}

std::int64_t tokens_of_cny(double in_cny) {
  const double l_tokens = in_cny / static_cast<double>(doodle_config::g_cny_per_million_tokens) *
                          static_cast<double>(doodle_config::g_tokens_per_million);
  return static_cast<std::int64_t>(std::llround(l_tokens));
}

std::int64_t tokens_of_seconds(double in_cny_per_second, double in_seconds) {
  return tokens_of_cny(in_cny_per_second * in_seconds);
}

std::optional<double> parse_output_duration(const nlohmann::json& in_item) {
  if (!in_item.contains("usage") || !in_item.at("usage").is_object()) return std::nullopt;
  const auto& l_usage = in_item.at("usage");
  if (!l_usage.contains("output_duration")) return std::nullopt;
  const auto& l_value = l_usage.at("output_duration");
  double l_seconds{};
  if (l_value.is_number()) {
    l_seconds = l_value.get<double>();
  } else if (l_value.is_string()) {
    const auto l_str = l_value.get<std::string>();
    char* l_end      = nullptr;
    l_seconds        = std::strtod(l_str.c_str(), &l_end);
    if (l_end == l_str.c_str() || l_end != l_str.c_str() + l_str.size()) return std::nullopt;
  } else {
    return std::nullopt;
  }
  if (!std::isfinite(l_seconds) || l_seconds <= 0.0) return std::nullopt;
  return l_seconds;
}

std::optional<int> response_code(const nlohmann::json& in_body) {
  if (!in_body.is_object() || !in_body.contains("code") || !in_body.at("code").is_number_integer())
    return std::nullopt;
  return in_body.at("code").get<int>();
}

nlohmann::json extract_body(const http_response_t& in_response) {
  if (const auto* l_json = std::get_if<nlohmann::json>(&in_response.body_); l_json != nullptr) return *l_json;
  return nlohmann::json{{"error", in_response.body_as_string()}};
}

void append_prompt(std::string& in_prompt, const std::string& in_text) {
  if (!in_prompt.empty()) in_prompt += '\n';
  in_prompt += in_text;
}

}  // namespace

void to_json(nlohmann::json& j, const kling_client::settings_t& in_settings) {
  j = nlohmann::json::object();
  if (in_settings.resolution_) j["resolution"] = *in_settings.resolution_;
  if (in_settings.aspect_ratio_) j["aspect_ratio"] = *in_settings.aspect_ratio_;
  if (in_settings.duration_) j["duration"] = *in_settings.duration_;
}

void to_json(nlohmann::json& j, const kling_client::options_t& in_options) {
  j = nlohmann::json::object();
  if (in_options.watermark_enabled_)
    j["watermark_info"] = nlohmann::json{{"enabled", *in_options.watermark_enabled_}};
}

void to_json(nlohmann::json& j, const kling_client::content_t& in_content) {
  j = nlohmann::json::object();
  switch (in_content.type_) {
    case kling_client::content_t::type::prompt:
      j["type"] = "prompt";
      j["text"] = in_content.text_;
      break;
    case kling_client::content_t::type::first_frame:
      j["type"] = "first_frame";
      j["url"]  = in_content.url_;
      break;
    case kling_client::content_t::type::last_frame:
      j["type"] = "last_frame";
      j["url"]  = in_content.url_;
      break;
    case kling_client::content_t::type::refer_image:
      j["type"] = "refer_image";
      j["url"]  = in_content.url_;
      j["id"]   = in_content.id_;
      break;
  }
}

void to_json(nlohmann::json& j, const kling_client::request_t& in_req) {
  j = nlohmann::json::object();
  switch (in_req.mode_) {
    case kling_client::request_t::mode::text_to_video: {
      j["prompt"] = in_req.prompt_;
      nlohmann::json l_settings = in_req.settings_;
      if (!l_settings.empty()) j["settings"] = std::move(l_settings);
      break;
    }
    case kling_client::request_t::mode::image_to_video: {
      j["contents"] = in_req.contents_;
      nlohmann::json l_settings = in_req.settings_;
      if (!l_settings.empty()) j["settings"] = std::move(l_settings);
      break;
    }
    case kling_client::request_t::mode::draft_to_video: {
      j["draft_id"] = in_req.draft_id_;
      nlohmann::json l_settings = in_req.settings_;
      if (!l_settings.empty()) j["settings"] = std::move(l_settings);
      break;
    }
  }
  if (in_req.options_.watermark_enabled_) {
    nlohmann::json l_options = in_req.options_;
    if (!l_options.empty()) j["options"] = std::move(l_options);
  }
}

kling_client::request_t::request_t(const doodle::seedance2::video_request_t& in_req) : model_(in_req.model_) {
  find_model_info(model_);

  if (in_req.resolution_ && !in_req.resolution_->empty()) {
    DOODLE_CHICK_HTTP(
        is_valid_resolution(*in_req.resolution_), bad_request, "Kling 后端不支持分辨率 {}, 可选 480p / 1080p",
        *in_req.resolution_
    );
    settings_.resolution_ = *in_req.resolution_;
  }
  if (in_req.duration_) {
    DOODLE_CHICK_HTTP(
        *in_req.duration_ >= g_min_duration && *in_req.duration_ <= g_max_duration, bad_request,
        "Kling 时长必须是 {} 到 {} 之间的整数秒, 收到 {}", g_min_duration, g_max_duration, *in_req.duration_
    );
    settings_.duration_ = *in_req.duration_;
  }
  if (in_req.watermark_) options_.watermark_enabled_ = *in_req.watermark_;

  bool l_has_draft{false};
  bool l_has_image{false};
  for (const auto& l_content : in_req.content_) {
    if (l_content.type_ == doodle::seedance2::video_content_type::draft_task) l_has_draft = true;
    if (l_content.type_ == doodle::seedance2::video_content_type::image) l_has_image = true;
  }

  if (l_has_draft) {
    DOODLE_CHICK_HTTP(
        in_req.content_.size() == 1 &&
            in_req.content_.front().type_ == doodle::seedance2::video_content_type::draft_task,
        bad_request, "Kling 样片生正片只接受一个 draft_task 内容"
    );
    draft_id_ = in_req.content_.front().draft_task_id_;
    DOODLE_CHICK_HTTP(!draft_id_.empty(), bad_request, "Kling 样片生正片缺少 draft_id");
    DOODLE_CHICK_HTTP(!in_req.ratio_.has_value(), bad_request, "Kling 样片生正片不支持设置画面比例");
    DOODLE_CHICK_HTTP(!in_req.duration_.has_value(), bad_request, "Kling 样片生正片不支持设置时长");
    if (in_req.resolution_ && !in_req.resolution_->empty())
      DOODLE_CHICK_HTTP(
          *in_req.resolution_ == g_draft_resolution, bad_request, "Kling 样片生正片仅支持 1080p, 收到 {}",
          *in_req.resolution_
      );
    mode_ = mode::draft_to_video;
    return;
  }

  if (l_has_image) {
    std::string l_prompt{};
    std::string l_first_url{};
    std::string l_last_url{};
    std::size_t l_first_count{0};
    std::size_t l_last_count{0};
    std::vector<std::string> l_reference_urls{};
    for (const auto& l_content : in_req.content_) {
      using doodle::seedance2::video_content_type;
      using doodle::seedance2::video_image_role;
      if (l_content.type_ == video_content_type::text) {
        append_prompt(l_prompt, l_content.text_);
        continue;
      }
      DOODLE_CHICK_HTTP(
          l_content.type_ == video_content_type::image, bad_request, "Kling 图生视频不支持该内容类型"
      );
      const auto l_role = l_content.role_.value_or(video_image_role::reference_image);
      if (l_role == video_image_role::reference_image) {
        l_reference_urls.push_back(l_content.url_);
        continue;
      }
      DOODLE_CHICK_HTTP(
          l_role == video_image_role::first_frame || l_role == video_image_role::last_frame, bad_request,
          "Kling 图生视频仅支持 first_frame / last_frame / reference_image 图片"
      );
      if (l_role == video_image_role::first_frame) {
        ++l_first_count;
        DOODLE_CHICK_HTTP(l_first_count == 1, bad_request, "Kling 图生视频首帧图只能有 1 张");
        l_first_url = l_content.url_;
      } else {
        ++l_last_count;
        DOODLE_CHICK_HTTP(l_last_count == 1, bad_request, "Kling 图生视频尾帧图最多 1 张");
        l_last_url = l_content.url_;
      }
    }
    prompt_ = std::move(l_prompt);
    if (!l_reference_urls.empty()) {
      DOODLE_CHICK_HTTP(
          l_first_count == 0 && l_last_count == 0, bad_request, "Kling 多图参考与首尾帧不可同时使用"
      );
      DOODLE_CHICK_HTTP(
          l_reference_urls.size() <= 9, bad_request, "Kling 多图参考最多 9 张参考图, 收到 {}",
          l_reference_urls.size()
      );
      DOODLE_CHICK_HTTP(!prompt_.empty(), bad_request, "Kling 多图参考必须提供提示词");
      for (const auto& l_url : l_reference_urls)
        DOODLE_CHICK_HTTP(!l_url.empty(), bad_request, "Kling 多图参考图片地址不能为空");
      if (in_req.ratio_ && !in_req.ratio_->empty()) {
        DOODLE_CHICK_HTTP(
            is_valid_aspect_ratio(*in_req.ratio_), bad_request,
            "Kling 后端不支持画面比例 {}, 可选 21:9 / 16:9 / 4:3 / 1:1 / 3:4 / 9:16 / adaptive", *in_req.ratio_
        );
        settings_.aspect_ratio_ = *in_req.ratio_;
      }
      contents_.push_back(content_t{.type_ = content_t::type::prompt, .text_ = prompt_});
      for (std::size_t l_index = 0; l_index < l_reference_urls.size(); ++l_index)
        contents_.push_back(content_t{
            .type_ = content_t::type::refer_image,
            .url_  = std::move(l_reference_urls[l_index]),
            .id_   = fmt::format("图{}", l_index + 1),
        });
      mode_ = mode::image_to_video;
      return;
    }
    DOODLE_CHICK_HTTP(!in_req.ratio_.has_value(), bad_request, "Kling 图生视频不支持设置画面比例");
    DOODLE_CHICK_HTTP(l_first_count == 1, bad_request, "Kling 图生视频必须包含 1 张 first_frame 首帧图");
    DOODLE_CHICK_HTTP(!l_first_url.empty(), bad_request, "Kling 图生视频首帧图地址不能为空");
    if (l_last_count == 1) DOODLE_CHICK_HTTP(!l_last_url.empty(), bad_request, "Kling 图生视频尾帧图地址不能为空");
    if (!prompt_.empty()) contents_.push_back(content_t{.type_ = content_t::type::prompt, .text_ = prompt_});
    contents_.push_back(content_t{.type_ = content_t::type::first_frame, .url_ = std::move(l_first_url)});
    if (l_last_count == 1)
      contents_.push_back(content_t{.type_ = content_t::type::last_frame, .url_ = std::move(l_last_url)});
    mode_ = mode::image_to_video;
    return;
  }

  for (const auto& l_content : in_req.content_) {
    DOODLE_CHICK_HTTP(
        l_content.type_ == doodle::seedance2::video_content_type::text, bad_request,
        "Kling 文生视频仅支持文本内容"
    );
    append_prompt(prompt_, l_content.text_);
  }
  DOODLE_CHICK_HTTP(!prompt_.empty(), bad_request, "Kling 文生视频缺少提示词");
  if (in_req.ratio_ && !in_req.ratio_->empty()) {
    DOODLE_CHICK_HTTP(
        is_valid_aspect_ratio(*in_req.ratio_), bad_request,
        "Kling 后端不支持画面比例 {}, 可选 21:9 / 16:9 / 4:3 / 1:1 / 3:4 / 9:16 / adaptive", *in_req.ratio_
    );
    settings_.aspect_ratio_ = *in_req.ratio_;
  }
  mode_ = mode::text_to_video;
}

ai_run_status kling_client::parse_status(std::string_view in_status) {
  if (in_status == "submitted") return ai_run_status::queued;
  if (in_status == "processing") return ai_run_status::running;
  if (in_status == "succeeded") return ai_run_status::succeeded;
  return ai_run_status::failed;
}

ai_client_base::request_info_t kling_client::collect_request_info(const nlohmann::json& in_request) const {
  const auto l_video_req = in_request.get<doodle::seedance2::video_request_t>();
  const request_t l_req{l_video_req};
  request_info_t l_info{};
  l_info.model_       = l_req.model_;
  l_info.text_prompt_ = l_req.prompt_;
  l_info.resolution_  = l_req.mode_ == request_t::mode::draft_to_video
                            ? std::string{g_draft_resolution}
                            : l_req.settings_.resolution_.value_or(std::string{g_default_resolution});
  return l_info;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> kling_client::submit_task(
    const ai_run& in_task
) {
  run_task_result_t l_result{};
  l_result.status_ = ai_run_status::failed;

  if (in_task.type_ != ai_run_type::video) {
    logger_->error("Kling 后端只支持视频任务");
    l_result.data_response_ = nlohmann::json{{"error", "Kling 后端只支持视频任务"}};
    co_return l_result;
  }

  request_t l_req{in_task.data_request_.get<doodle::seedance2::video_request_t>()};
  const auto& l_info = find_model_info(l_req.model_);
  std::string_view l_target{};
  switch (l_req.mode_) {
    case request_t::mode::text_to_video:
      l_target = l_info.text_to_video_;
      break;
    case request_t::mode::image_to_video:
      l_target = l_info.image_to_video_;
      break;
    case request_t::mode::draft_to_video:
      l_target = l_info.draft_to_video_;
      break;
  }

  if (l_req.mode_ == request_t::mode::image_to_video) {
    const auto l_ip  = co_await get_ip_str();
    const auto l_uid = in_task.user_id_.is_nil() ? std::string{} : boost::uuids::to_string(in_task.user_id_);
    for (auto& l_content : l_req.contents_) {
      if (l_content.type_ == content_t::type::prompt || l_content.url_.empty()) continue;
      l_content.url_ = to_public_url(l_content.url_, l_ip, url_sign_secret_, l_uid);
    }
  }

  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::post;
  l_request.target_             = std::string{l_target};
  l_request.body_               = nlohmann::json{} = l_req;
  l_request.response_body_type_ = http_response_body_type::json;
  l_request.timeout_            = g_request_timeout;
  l_request.header_.set(boost::beast::http::field::content_type, "application/json");
  l_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_request.header_.set(boost::beast::http::field::accept, "application/json");
  l_request.header_.set(boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle");

  sender_ = make_sender();
  const auto l_res = co_await sender_->send(l_request);

  const auto l_body = extract_body(l_res);
  l_result.data_response_ = l_body;
  const auto l_code       = response_code(l_body);
  const bool l_ok_http    = l_res.result_ == boost::beast::http::status::ok;
  if (l_ok_http && l_code.has_value() && *l_code == 0 && l_body.contains("data") && l_body.at("data").is_object()) {
    const auto& l_data = l_body.at("data");
    if (l_data.contains("id") && l_data.at("id").is_string()) l_result.task_id_ = l_data.at("id").get<std::string>();
  }

  if (l_ok_http && l_code.has_value() && *l_code == 0 && !l_result.task_id_.empty()) {
    l_result.status_ = ai_run_status::queued;
  } else {
    l_result.status_      = ai_run_status::failed;
    l_result.need_retry_  = is_retryable_http_status(l_res.result_) || (l_code && is_retryable_business_code(*l_code));
    SPDLOG_LOGGER_ERROR(logger_, "Kling 提交失败: HTTP {} body {}", l_res.result_, l_body.dump());
  }
  co_return l_result;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> kling_client::query_task(
    const ai_run& in_task
) {
  run_task_result_t l_result{};
  l_result.status_  = ai_run_status::failed;
  l_result.task_id_ = in_task.provider_task_id_;
  if (in_task.provider_task_id_.empty()) {
    l_result.data_response_ = nlohmann::json{{"error", "task id 为空, 无法查询"}};
    co_return l_result;
  }

  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::get;
  l_request.target_             = fmt::format("{}?task_ids={}", g_tasks_path, in_task.provider_task_id_);
  l_request.response_body_type_ = http_response_body_type::json;
  l_request.timeout_            = g_request_timeout;
  l_request.header_.set(boost::beast::http::field::content_type, "application/json");
  l_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_request.header_.set(boost::beast::http::field::accept, "application/json");
  l_request.header_.set(boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle");

  sender_ = make_sender();
  const auto l_res = co_await sender_->send(l_request);
  const auto l_body = extract_body(l_res);
  l_result.data_response_ = l_body;
  const auto l_code       = response_code(l_body);
  const auto keep_status  = [&in_task]() {
    return in_task.status_ == ai_run_status::queued ||
                   in_task.status_ == ai_run_status::running
               ? in_task.status_
               : ai_run_status::running;
  };

  if (l_res.result_ != boost::beast::http::status::ok) {
    l_result.status_ = keep_status();
    SPDLOG_LOGGER_WARN(logger_, "Kling 查询失败, 保持原状态下轮重试: HTTP {} body {}", l_res.result_, l_body.dump());
    co_return l_result;
  }
  if (!l_code.has_value() || *l_code != 0) {
    l_result.status_ = keep_status();
    SPDLOG_LOGGER_WARN(
        logger_, "Kling 查询失败, 保持原状态下轮重试: code {} body {}", l_code.value_or(-1), l_body.dump()
    );
    co_return l_result;
  }

  const nlohmann::json* l_item = nullptr;
  if (l_body.contains("data") && l_body.at("data").is_array()) {
    for (const auto& l_candidate : l_body.at("data")) {
      if (l_candidate.is_object() && l_candidate.contains("id") && l_candidate.at("id").is_string() &&
          l_candidate.at("id").get<std::string>() == in_task.provider_task_id_) {
        l_item = &l_candidate;
        break;
      }
    }
  }
  if (l_item == nullptr) {
    l_result.status_ = ai_run_status::failed;
    SPDLOG_LOGGER_ERROR(logger_, "Kling 查询响应中没有任务 {}: {}", in_task.provider_task_id_, l_body.dump());
    co_return l_result;
  }

  l_result.status_ = parse_status(l_item->value("status", std::string{}));
  if (l_result.status_ != ai_run_status::succeeded) co_return l_result;

  std::string l_video_url{};
  if (l_item->contains("outputs") && l_item->at("outputs").is_array()) {
    for (const auto& l_output : l_item->at("outputs")) {
      if (!l_output.is_object() || l_output.value("type", std::string{}) != "video") continue;
      if (!l_output.contains("url") || !l_output.at("url").is_string()) continue;
      l_video_url = l_output.at("url").get<std::string>();
      if (!l_video_url.empty()) break;
    }
  }
  if (l_video_url.empty()) {
    l_result.status_            = ai_run_status::failed;
    l_result.completion_tokens_ = 0;
    SPDLOG_LOGGER_ERROR(logger_, "Kling 任务 {} 完成但响应里没有视频 url: {}", in_task.provider_task_id_, l_body.dump());
    co_return l_result;
  }
  l_result.result_files_.push_back(l_video_url);

  const request_t l_req{in_task.data_request_.get<doodle::seedance2::video_request_t>()};
  const auto& l_info     = find_model_info(l_req.model_);
  const auto l_seconds   = parse_output_duration(*l_item);
  if (!l_seconds) {
    SPDLOG_LOGGER_WARN(logger_, "Kling 任务 {} 完成但响应里没有有效时长, 按预扣 token 结算", in_task.provider_task_id_);
    l_result.completion_tokens_ = in_task.completion_tokens_;
    co_return l_result;
  }
  double l_rate{};
  if (l_req.mode_ == request_t::mode::draft_to_video) {
    l_rate = l_info.cny_draft_per_second_;
  } else {
    const auto l_resolution = l_req.settings_.resolution_.value_or(std::string{g_default_resolution});
    l_rate = l_resolution == g_hd_resolution ? l_info.cny_480p_per_second_ : l_info.cny_1080p_per_second_;
  }
  l_result.completion_tokens_ = tokens_of_seconds(l_rate, *l_seconds);
  co_return l_result;
}

boost::asio::awaitable<void> kling_client::cancel_task(const std::string& in_task_id) {
  throw_exception(doodle_error{"kling_client::cancel_task not supported"});
  co_return;
}

boost::asio::awaitable<void> kling_client::download_result(run_task_result_t& in_data) {
  for (auto& l_url : in_data.result_files_) {
    auto l_file = co_await download_raw_file(l_url);
    if (!l_file.empty()) in_data.result_file_paths_.push_back(l_file);
  }
  co_return;
}

std::size_t kling_client::default_consumed_tokens(const ai_run_type& in_task_type) const {
  if (in_task_type == ai_run_type::video)
    return static_cast<std::size_t>(
        tokens_of_cny(g_model_infos[0].cny_1080p_per_second_ * static_cast<double>(g_max_duration))
    );
  throw_exception(doodle_error{"Kling 后端只支持视频任务"});
}

std::string kling_client::infer_url() const {
  throw_exception(doodle_error{boost::beast::http::status::not_implemented, "Kling 后端不支持推理任务"});
}

std::chrono::seconds kling_client::infer_timeout() const {
  throw_exception(doodle_error{boost::beast::http::status::not_implemented, "Kling 后端不支持推理任务"});
}

}  // namespace doodle::http
