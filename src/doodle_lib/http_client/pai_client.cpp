#include "pai_client.h"

#include <doodle_core/configure/static_value.h>
#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/lib_warp/boost_fmt_beast.h>
#include <doodle_lib/logger/logger.h>

#include <boost/uuid/random_generator.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <fmt/format.h>
#include <span>

namespace doodle::http {

namespace {

constexpr std::string_view g_text_generate_path{"/openapi/v2/video/text/generate"};
constexpr std::string_view g_image_generate_path{"/openapi/v2/video/img/generate"};
constexpr std::string_view g_result_path{"/openapi/v2/video/result/"};
constexpr std::chrono::seconds g_request_timeout{300};
constexpr std::int32_t g_max_seed{2147483647};
constexpr double g_cny_per_credit{1.32 / 45.0};
constexpr double g_max_credits{3600.0};

constexpr std::string_view g_v7_qualities[]{"480p", "720p", "1080p", "2k"};
constexpr std::string_view g_standard_qualities[]{"360p", "540p", "720p", "1080p"};
constexpr std::string_view g_all_aspect_ratios[]{"16:9", "9:16", "4:3", "3:4", "1:1", "2:3", "3:2", "21:9"};
constexpr std::string_view g_basic_aspect_ratios[]{"16:9", "9:16", "4:3", "3:4", "1:1"};

struct model_info {
  std::string_view model_;
  std::span<const std::string_view> qualities_;
  std::span<const std::string_view> aspect_ratios_;
  std::int32_t min_duration_;
  std::int32_t max_duration_;
  bool supports_template_;
  bool supports_audio_;
  bool fixed_durations_;
};

constexpr model_info g_model_infos[] = {
    {"v7",
     std::span<const std::string_view>{g_v7_qualities},
     std::span<const std::string_view>{g_all_aspect_ratios},
     1,
     60,
     false,
     true,
     false},
    {"v6-max",
     std::span<const std::string_view>{g_standard_qualities},
     std::span<const std::string_view>{g_all_aspect_ratios},
     1,
     15,
     false,
     true,
     false},
    {"c1",
     std::span<const std::string_view>{g_standard_qualities},
     std::span<const std::string_view>{g_all_aspect_ratios},
     1,
     15,
     true,
     true,
     false},
    {"v6",
     std::span<const std::string_view>{g_standard_qualities},
     std::span<const std::string_view>{g_all_aspect_ratios},
     1,
     15,
     true,
     true,
     false},
    {"v5.6",
     std::span<const std::string_view>{g_standard_qualities},
     std::span<const std::string_view>{g_basic_aspect_ratios},
     5,
     10,
     true,
     true,
     true},
    {"v5",
     std::span<const std::string_view>{g_standard_qualities},
     std::span<const std::string_view>{g_basic_aspect_ratios},
     5,
     8,
     true,
     false,
     true},
};

const model_info& find_model_info(std::string_view in_model) {
  for (const auto& l_info : g_model_infos)
    if (l_info.model_ == in_model) return l_info;
  throw_exception(
      http_request_error{
          boost::beast::http::status::bad_request,
          fmt::format("PAI 后端不支持的模型 {}, 仅支持 v7 / v6-max / c1 / v6 / v5.6 / v5", in_model)
      }
  );
}

bool has_quality(const model_info& in_info, std::string_view in_quality) {
  for (const auto l_quality : in_info.qualities_)
    if (l_quality == in_quality) return true;
  return false;
}

bool has_aspect_ratio(const model_info& in_info, std::string_view in_ratio) {
  for (const auto l_ratio : in_info.aspect_ratios_)
    if (l_ratio == in_ratio) return true;
  return false;
}

void validate_duration(const model_info& in_info, std::int32_t in_duration, std::string_view in_quality) {
  if (in_info.fixed_durations_) {
    if (in_info.model_ == "v5.6") {
      const bool l_valid = in_duration == 5 || in_duration == 8 ||
                           (in_duration == 10 && in_quality != "1080p");
      DOODLE_CHICK_HTTP(
          l_valid, bad_request, "PAI 模型 v5.6 时长仅支持 5 / 8 / 10 秒且 1080p 不支持 10 秒, 收到 {} 秒 / {}",
          in_duration, in_quality
      );
    } else {
      DOODLE_CHICK_HTTP(
          in_duration == 5 || in_duration == 8, bad_request, "PAI 模型 v5 时长仅支持 5 / 8 秒, 收到 {} 秒",
          in_duration
      );
    }
    return;
  }
  DOODLE_CHICK_HTTP(
      in_duration >= in_info.min_duration_ && in_duration <= in_info.max_duration_, bad_request,
      "PAI 模型 {} 时长必须是 {} 到 {} 之间的整数秒, 收到 {}", in_info.model_, in_info.min_duration_,
      in_info.max_duration_, in_duration
  );
}

bool is_retryable_http_status(boost::beast::http::status in_status) {
  using boost::beast::http::status;
  return in_status == status::too_many_requests || in_status == status::internal_server_error ||
         in_status == status::bad_gateway || in_status == status::service_unavailable ||
         in_status == status::gateway_timeout;
}

bool is_retryable_business_code(int in_code) {
  return in_code == 500 || in_code == 500044 || in_code == 500069 || in_code == 701007 || in_code == 712008;
}

std::int64_t tokens_of_credits(double in_credits) {
  const double l_cny    = in_credits * g_cny_per_credit;
  const double l_tokens = l_cny / static_cast<double>(doodle_config::g_cny_per_million_tokens) *
                          static_cast<double>(doodle_config::g_tokens_per_million);
  return static_cast<std::int64_t>(std::llround(l_tokens));
}

std::optional<double> parse_credits(const nlohmann::json& in_resp) {
  if (!in_resp.is_object() || !in_resp.contains("credits")) return std::nullopt;
  const auto& l_value = in_resp.at("credits");
  double l_credits{};
  if (l_value.is_number()) {
    l_credits = l_value.get<double>();
  } else if (l_value.is_string()) {
    const auto l_str = l_value.get<std::string>();
    char* l_end      = nullptr;
    l_credits        = std::strtod(l_str.c_str(), &l_end);
    if (l_end == l_str.c_str() || l_end != l_str.c_str() + l_str.size()) return std::nullopt;
  } else {
    return std::nullopt;
  }
  if (!std::isfinite(l_credits) || l_credits <= 0.0) return std::nullopt;
  return l_credits;
}

std::optional<int> response_code(const nlohmann::json& in_body) {
  if (!in_body.is_object() || !in_body.contains("ErrCode")) return std::nullopt;
  const auto& l_value = in_body.at("ErrCode");
  if (!l_value.is_number_integer() && !l_value.is_number_unsigned()) return std::nullopt;
  return l_value.get<int>();
}

nlohmann::json extract_body(const http_response_t& in_response) {
  if (const auto* l_json = std::get_if<nlohmann::json>(&in_response.body_); l_json != nullptr) return *l_json;
  return nlohmann::json{{"error", in_response.body_as_string()}};
}

std::string make_trace_id() {
  static thread_local boost::uuids::random_generator l_generator{};
  return boost::uuids::to_string(l_generator());
}

void set_pai_headers(http_request_t& in_request, const std::string& in_token) {
  in_request.header_.set("API-KEY", in_token);
  in_request.header_.set("Ai-trace-id", make_trace_id());
  in_request.header_.set(boost::beast::http::field::content_type, "application/json");
  in_request.header_.set(boost::beast::http::field::accept, "application/json");
  in_request.header_.set(
      boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle"
  );
}

void append_prompt(std::string& in_prompt, const std::string& in_text) {
  if (!in_prompt.empty()) in_prompt += '\n';
  in_prompt += in_text;
}

bool needs_public_url(std::string_view in_url) {
  if (in_url.empty()) return false;
  if (in_url.starts_with("http://") || in_url.starts_with("https://")) return false;
  const auto l_colon = in_url.find(':');
  return l_colon == std::string_view::npos || in_url.find('/') < l_colon;
}

}  // namespace

void to_json(nlohmann::json& j, const pai_client::request_t& in_req) {
  j = nlohmann::json::object();
  j["model"]    = in_req.model_;
  j["duration"] = in_req.duration_;
  j["quality"]  = in_req.quality_;
  if (!in_req.prompt_.empty()) j["prompt"] = in_req.prompt_;
  if (in_req.mode_ == pai_client::request_t::mode::text_to_video) {
    if (in_req.aspect_ratio_) j["aspect_ratio"] = *in_req.aspect_ratio_;
  } else {
    if (in_req.image_urls_.size() == 1) {
      j["img_url"] = in_req.image_urls_.front();
    } else if (in_req.image_urls_.size() > 1) {
      j["img_urls"] = in_req.image_urls_;
    }
  }
  if (in_req.seed_) j["seed"] = *in_req.seed_;
  if (in_req.template_id_) j["template_id"] = *in_req.template_id_;
  if (in_req.generate_audio_switch_) j["generate_audio_switch"] = *in_req.generate_audio_switch_;
}

pai_client::request_t::request_t(const doodle::seedance2::video_request_t& in_req) : model_(in_req.model_) {
  const auto& l_info = find_model_info(model_);

  if (in_req.resolution_ && !in_req.resolution_->empty()) {
    DOODLE_CHICK_HTTP(
        has_quality(l_info, *in_req.resolution_), bad_request, "PAI 模型 {} 不支持分辨率 {}", model_,
        *in_req.resolution_
    );
    quality_ = *in_req.resolution_;
  }
  DOODLE_CHICK_HTTP(!quality_.empty(), bad_request, "PAI 缺少分辨率");

  if (in_req.seed_) {
    DOODLE_CHICK_HTTP(
        *in_req.seed_ >= 0 && *in_req.seed_ <= g_max_seed, bad_request, "PAI 种子范围必须是 0 到 {}, 收到 {}",
        g_max_seed, *in_req.seed_
    );
    seed_ = *in_req.seed_;
  }

  DOODLE_CHICK_HTTP(in_req.duration_.has_value(), bad_request, "PAI 缺少时长 duration");
  duration_ = *in_req.duration_;
  DOODLE_CHICK_HTTP(duration_ > 0, bad_request, "PAI 时长必须是正整数秒, 收到 {}", duration_);

  if (in_req.template_id_) {
    DOODLE_CHICK_HTTP(
        *in_req.template_id_ > 0, bad_request, "PAI template_id 必须大于 0, 收到 {}", *in_req.template_id_
    );
    DOODLE_CHICK_HTTP(l_info.supports_template_, bad_request, "PAI 模型 {} 不支持视频模板", model_);
    template_id_ = *in_req.template_id_;
  }

  bool l_has_image{false};
  for (const auto& l_content : in_req.content_)
    if (l_content.type_ == doodle::seedance2::video_content_type::image) l_has_image = true;

  if (l_has_image) {
    mode_ = mode::image_to_video;
    DOODLE_CHICK_HTTP(!in_req.ratio_.has_value(), bad_request, "PAI 图生视频不支持设置画面比例");
    std::string l_prompt{};
    std::vector<std::string> l_urls{};
    for (const auto& l_content : in_req.content_) {
      if (l_content.type_ == doodle::seedance2::video_content_type::text) {
        append_prompt(l_prompt, l_content.text_);
        continue;
      }
      DOODLE_CHICK_HTTP(
          l_content.type_ == doodle::seedance2::video_content_type::image, bad_request,
          "PAI 图生视频仅支持文本和图片内容"
      );
      DOODLE_CHICK_HTTP(!l_content.url_.empty(), bad_request, "PAI 图生视频图片地址不能为空");
      l_urls.push_back(l_content.url_);
    }
    DOODLE_CHICK_HTTP(!l_urls.empty(), bad_request, "PAI 图生视频缺少图片");
    if (!template_id_) {
      DOODLE_CHICK_HTTP(
          l_urls.size() == 1, bad_request, "PAI 普通图生视频仅支持 1 张图片, 多图请传 template_id"
      );
    }
    prompt_     = std::move(l_prompt);
    image_urls_ = std::move(l_urls);
    if (!template_id_ && model_ != "v7") {
      DOODLE_CHICK_HTTP(!prompt_.empty(), bad_request, "PAI 模型 {} 图生视频缺少提示词", model_);
    }
  } else {
    mode_ = mode::text_to_video;
    for (const auto& l_content : in_req.content_) {
      DOODLE_CHICK_HTTP(
          l_content.type_ == doodle::seedance2::video_content_type::text, bad_request,
          "PAI 文生视频仅支持文本内容"
      );
      append_prompt(prompt_, l_content.text_);
    }
    DOODLE_CHICK_HTTP(!prompt_.empty(), bad_request, "PAI 文生视频缺少提示词");
    DOODLE_CHICK_HTTP(
        in_req.ratio_ && !in_req.ratio_->empty(), bad_request, "PAI 文生视频缺少画面比例 aspect_ratio"
    );
    DOODLE_CHICK_HTTP(
        has_aspect_ratio(l_info, *in_req.ratio_), bad_request, "PAI 模型 {} 不支持画面比例 {}", model_,
        *in_req.ratio_
    );
    aspect_ratio_ = *in_req.ratio_;
  }

  if (!template_id_) validate_duration(l_info, duration_, quality_);

  if (in_req.generate_audio_) {
    generate_audio_switch_ = *in_req.generate_audio_;
    if (*in_req.generate_audio_) {
      DOODLE_CHICK_HTTP(l_info.supports_audio_, bad_request, "PAI 模型 {} 不支持生成音频", model_);
      DOODLE_CHICK_HTTP(!template_id_, bad_request, "PAI 视频模板不支持开启 generate_audio_switch");
    }
  }
}

doodle::seedance2::task_status pai_client::parse_status(const nlohmann::json& in_status) {
  using doodle::seedance2::task_status;
  if (in_status.is_number_integer() || in_status.is_number_unsigned()) {
    switch (in_status.get<std::int64_t>()) {
      case 0:
        return task_status::cancelled;
      case 1:
        return task_status::succeeded;
      case 3:
      case 4:
      case 10:
        return task_status::running;
      case 5:
      case 9:
        return task_status::queued;
      case 7:
        return task_status::violation;
      case 8:
        return task_status::failed;
      default:
        return task_status::failed;
    }
  }
  if (in_status.is_string()) {
    const auto l_status = in_status.get<std::string>();
    if (l_status == "succeeded") return task_status::succeeded;
    if (l_status == "failed" || l_status == "timed_out" || l_status == "start_failed") return task_status::failed;
    if (l_status == "cancelled" || l_status == "canceled") return task_status::cancelled;
    if (l_status == "running") return task_status::running;
    if (l_status == "queued") return task_status::queued;
  }
  return task_status::failed;
}

ai_client_base::request_info_t pai_client::collect_request_info(const nlohmann::json& in_request) const {
  const auto l_video_req = in_request.get<doodle::seedance2::video_request_t>();
  const request_t l_req{l_video_req};
  request_info_t l_info{};
  l_info.model_       = l_req.model_;
  l_info.text_prompt_ = l_req.prompt_;
  l_info.resolution_  = l_req.quality_;
  return l_info;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> pai_client::submit_task(
    const doodle::seedance2::task& in_task
) {
  run_task_result_t l_result{};
  l_result.status_ = doodle::seedance2::task_status::failed;

  if (in_task.type_ != doodle::seedance2::task_type::video) {
    logger_->error("PAI 后端只支持视频任务");
    l_result.data_response_ = nlohmann::json{{"error", "PAI 后端只支持视频任务"}};
    co_return l_result;
  }

  request_t l_req{in_task.data_request_.get<doodle::seedance2::video_request_t>()};
  const std::string_view l_target = l_req.mode_ == request_t::mode::text_to_video
                                        ? g_text_generate_path
                                        : g_image_generate_path;

  if (l_req.mode_ == request_t::mode::image_to_video) {
    bool l_needs_public_url{false};
    for (const auto& l_url : l_req.image_urls_)
      if (needs_public_url(l_url)) {
        l_needs_public_url = true;
        break;
      }
    if (l_needs_public_url) {
      const auto l_ip  = co_await get_ip_str();
      const auto l_uid = in_task.user_id_.is_nil() ? std::string{} : boost::uuids::to_string(in_task.user_id_);
      for (auto& l_url : l_req.image_urls_) {
        if (!needs_public_url(l_url)) continue;
        l_url = to_public_url(l_url, l_ip, url_sign_secret_, l_uid);
      }
    }
  }

  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::post;
  l_request.target_             = std::string{l_target};
  l_request.body_               = nlohmann::json{} = l_req;
  l_request.response_body_type_ = http_response_body_type::json;
  l_request.timeout_            = g_request_timeout;
  set_pai_headers(l_request, token_);

  sender_          = make_sender();
  const auto l_res = co_await sender_->send(l_request);

  const auto l_body       = extract_body(l_res);
  l_result.data_response_ = l_body;
  const auto l_code       = response_code(l_body);
  const bool l_ok_http    = l_res.result_ == boost::beast::http::status::ok;
  if (l_ok_http && l_code.has_value() && *l_code == 0 && l_body.contains("Resp") && l_body.at("Resp").is_object()) {
    const auto& l_resp = l_body.at("Resp");
    if (l_resp.contains("video_id")) {
      const auto& l_video_id = l_resp.at("video_id");
      if (l_video_id.is_number_integer() || l_video_id.is_number_unsigned())
        l_result.task_id_ = std::to_string(l_video_id.get<std::int64_t>());
      else if (l_video_id.is_string())
        l_result.task_id_ = l_video_id.get<std::string>();
    }
  }

  if (l_ok_http && l_code.has_value() && *l_code == 0 && !l_result.task_id_.empty()) {
    l_result.status_ = doodle::seedance2::task_status::queued;
  } else {
    l_result.status_     = doodle::seedance2::task_status::failed;
    l_result.need_retry_ = is_retryable_http_status(l_res.result_) || (l_code && is_retryable_business_code(*l_code));
    SPDLOG_LOGGER_ERROR(logger_, "PAI 提交失败: HTTP {} body {}", l_res.result_, l_body.dump());
  }
  co_return l_result;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> pai_client::query_task(
    const doodle::seedance2::task& in_task
) {
  run_task_result_t l_result{};
  l_result.status_  = doodle::seedance2::task_status::failed;
  l_result.task_id_ = in_task.task_id_;
  if (in_task.task_id_.empty()) {
    l_result.data_response_ = nlohmann::json{{"error", "task id 为空, 无法查询"}};
    co_return l_result;
  }

  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::get;
  l_request.target_             = fmt::format("{}{}", g_result_path, in_task.task_id_);
  l_request.response_body_type_ = http_response_body_type::json;
  l_request.timeout_            = g_request_timeout;
  set_pai_headers(l_request, token_);

  sender_          = make_sender();
  const auto l_res = co_await sender_->send(l_request);
  const auto l_body = extract_body(l_res);
  l_result.data_response_ = l_body;
  const auto l_code       = response_code(l_body);
  const auto keep_status  = [&in_task]() {
    return in_task.status_ == doodle::seedance2::task_status::queued ||
                   in_task.status_ == doodle::seedance2::task_status::running
               ? in_task.status_
               : doodle::seedance2::task_status::running;
  };

  if (l_res.result_ != boost::beast::http::status::ok) {
    l_result.status_ = keep_status();
    SPDLOG_LOGGER_WARN(logger_, "PAI 查询失败, 保持原状态下轮重试: HTTP {} body {}", l_res.result_, l_body.dump());
    co_return l_result;
  }
  if (!l_code.has_value() || *l_code != 0) {
    l_result.status_ = keep_status();
    SPDLOG_LOGGER_WARN(
        logger_, "PAI 查询失败, 保持原状态下轮重试: code {} body {}", l_code.value_or(-1), l_body.dump()
    );
    co_return l_result;
  }
  if (!l_body.contains("Resp") || !l_body.at("Resp").is_object() || !l_body.at("Resp").contains("status")) {
    l_result.status_ = doodle::seedance2::task_status::failed;
    l_result.completion_tokens_ = 0;
    SPDLOG_LOGGER_ERROR(logger_, "PAI 查询响应中没有任务状态: {}", l_body.dump());
    co_return l_result;
  }

  const auto& l_resp = l_body.at("Resp");
  l_result.status_   = parse_status(l_resp.at("status"));
  if (l_result.status_ != doodle::seedance2::task_status::succeeded) {
    if (l_result.status_ != doodle::seedance2::task_status::queued &&
        l_result.status_ != doodle::seedance2::task_status::running)
      l_result.completion_tokens_ = 0;
    co_return l_result;
  }

  if (!l_resp.contains("url") || !l_resp.at("url").is_string() || l_resp.at("url").get<std::string>().empty()) {
    l_result.status_            = doodle::seedance2::task_status::failed;
    l_result.completion_tokens_ = 0;
    SPDLOG_LOGGER_ERROR(logger_, "PAI 任务 {} 完成但响应里没有视频 url: {}", in_task.task_id_, l_body.dump());
    co_return l_result;
  }
  l_result.result_files_.push_back(l_resp.at("url").get<std::string>());

  const auto l_credits = parse_credits(l_resp);
  if (!l_credits) {
    SPDLOG_LOGGER_WARN(logger_, "PAI 任务 {} 完成但响应里没有有效 credits, 按预扣 token 结算", in_task.task_id_);
    l_result.completion_tokens_ = in_task.completion_tokens_;
    co_return l_result;
  }
  l_result.completion_tokens_ = tokens_of_credits(*l_credits);
  co_return l_result;
}

boost::asio::awaitable<void> pai_client::cancel_task(const std::string& in_task_id) {
  throw_exception(doodle_error{"pai_client::cancel_task not supported"});
  co_return;
}

boost::asio::awaitable<void> pai_client::download_result(run_task_result_t& in_data) {
  for (auto& l_url : in_data.result_files_) {
    auto l_file = co_await download_raw_file(l_url);
    if (!l_file.empty()) in_data.result_file_paths_.push_back(l_file);
  }
  co_return;
}

std::size_t pai_client::default_consumed_tokens(const doodle::seedance2::task_type& in_task_type) const {
  if (in_task_type == doodle::seedance2::task_type::video)
    return static_cast<std::size_t>(tokens_of_credits(g_max_credits));
  throw_exception(doodle_error{"PAI 后端只支持视频任务"});
}

}  // namespace doodle::http
