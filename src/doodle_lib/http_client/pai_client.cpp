#include "pai_client.h"

#include <doodle_core/configure/static_value.h>
#include <doodle_core/exception/exception.h>
#include <doodle_core/metadata/kitsu_ctx_t.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/global_function.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>
#include <doodle_lib/lib_warp/boost_fmt_beast.h>
#include <doodle_lib/logger/logger.h>

#include <boost/scope/scope_exit.hpp>
#include <boost/uuid/random_generator.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fmt/format.h>
#include <fstream>
#include <limits>
#include <regex>
#include <span>
#include <system_error>
#include <unordered_map>

namespace doodle::http {

namespace {

constexpr std::string_view g_text_generate_path{"/openapi/v2/video/text/generate"};
constexpr std::string_view g_image_generate_path{"/openapi/v2/video/img/generate"};
constexpr std::string_view g_result_path{"/openapi/v2/video/result/"};
constexpr std::string_view g_upload_image_path{"/openapi/v2/image/upload"};
constexpr std::string_view g_pictures_prefix{"/api/seedance2/pictures/"};
constexpr std::string_view g_pictures_8n_1_prefix{"/api/seedance2/pictures_8n_1/"};
const std::regex g_uuid_regex{R"(^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$)"};
constexpr std::chrono::seconds g_request_timeout{300};
constexpr std::chrono::seconds g_upload_timeout{1200};
constexpr std::uintmax_t g_max_upload_form_bytes{201'048'576};
constexpr std::uintmax_t g_max_image_bytes{20'000'000};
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

void set_pai_headers(
    http_request_t& in_request, const std::string& in_token, std::string_view in_content_type = "application/json"
) {
  in_request.header_.set("API-KEY", in_token);
  in_request.header_.set("Ai-trace-id", make_trace_id());
  in_request.header_.set(boost::beast::http::field::content_type, std::string{in_content_type});
  in_request.header_.set(boost::beast::http::field::accept, "application/json");
  in_request.header_.set(
      boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle"
  );
}

void append_prompt(std::string& in_prompt, const std::string& in_text) {
  if (!in_prompt.empty()) in_prompt += '\n';
  in_prompt += in_text;
}

std::string to_lower(std::string in_value) {
  for (auto& l_c : in_value) l_c = static_cast<char>(std::tolower(static_cast<unsigned char>(l_c)));
  return in_value;
}

std::string_view path_of_site_url(std::string_view in_url) {
  const auto l_end = in_url.find_first_of("?#");
  auto l_path      = in_url.substr(0, l_end);
  if (const auto l_scheme = l_path.find("://"); l_scheme != std::string_view::npos) {
    const auto l_begin = l_path.find('/', l_scheme + 3);
    if (l_begin == std::string_view::npos) return {};
    l_path = l_path.substr(l_begin);
  }
  return l_path;
}

struct upload_source_t {
  FSys::path path_{};
  std::string filename_{};
  std::string mime_{};
  std::uintmax_t size_{};
};

upload_source_t resolve_upload_source(std::string_view in_url) {
  const auto l_path    = path_of_site_url(in_url);
  const bool l_is_8n_1 = l_path.starts_with(g_pictures_8n_1_prefix);
  const auto l_prefix  = l_is_8n_1 ? g_pictures_8n_1_prefix : g_pictures_prefix;
  DOODLE_CHICK_HTTP(
      l_path.starts_with(l_prefix), bad_request, "PAI 参考图仅支持本站素材 URL, 收到: {}", in_url
  );
  const auto l_name_str = std::string{l_path.substr(l_prefix.size())};
  DOODLE_CHICK_HTTP(
      !l_name_str.empty() && l_name_str.find_first_of("/\\") == std::string::npos, bad_request,
      "PAI 参考图 URL 非法: {}", in_url
  );
  const FSys::path l_name{l_name_str};
  const auto l_ext  = to_lower(l_name.extension().generic_string());
  const auto l_stem = l_name.stem().generic_string();
  DOODLE_CHICK_HTTP(
      !l_ext.empty() && std::regex_match(l_stem, g_uuid_regex), bad_request, "PAI 参考图 URL 非法: {}", in_url
  );
  std::string l_mime{};
  if (l_ext == ".png")
    l_mime = "image/png";
  else if (l_ext == ".jpg" || l_ext == ".jpeg")
    l_mime = "image/jpeg";
  else if (l_ext == ".webp")
    l_mime = "image/webp";
  else
    throw_exception(
        http_request_error{
            boost::beast::http::status::bad_request,
            fmt::format("PAI 参考图仅支持 png / jpg / jpeg / webp, 收到: {}", in_url)
        }
    );
  const auto l_id   = from_uuid_str(l_stem);
  const auto l_file = l_is_8n_1 ? g_kitsu_ctx().get_sd2_pictures_file_8n_1(l_id, l_name.extension().generic_string())
                                : g_kitsu_ctx().get_sd2_pictures_file(l_id, l_name.extension().generic_string());
  std::error_code l_ec;
  const bool l_is_file = FSys::is_regular_file(l_file, l_ec);
  DOODLE_CHICK_HTTP(!l_ec && l_is_file, bad_request, "PAI 参考图文件不存在: {}", in_url);
  const auto l_size = FSys::file_size(l_file, l_ec);
  DOODLE_CHICK_HTTP(
      !l_ec, bad_request, "无法读取 PAI 参考图文件大小: {} ({})", l_file.generic_string(), l_ec.message()
  );
  DOODLE_CHICK_HTTP(l_size > 0, bad_request, "PAI 参考图文件为空: {}", in_url);
  DOODLE_CHICK_HTTP(
      l_size <= g_max_image_bytes, bad_request, "PAI 参考图大小 {} 字节超出限制 {} 字节: {}", l_size,
      g_max_image_bytes, in_url
  );
  return upload_source_t{
      .path_     = l_file,
      .filename_ = l_file.filename().generic_string(),
      .mime_     = std::move(l_mime),
      .size_     = l_size,
  };
}

std::optional<std::int64_t> parse_upload_image_id(const nlohmann::json& in_body) {
  if (!in_body.is_object() || !in_body.contains("Resp") || !in_body.at("Resp").is_object()) return std::nullopt;
  const auto& l_resp = in_body.at("Resp");
  if (!l_resp.contains("img_id")) return std::nullopt;
  const auto& l_id = l_resp.at("img_id");
  if (l_id.is_number_unsigned()) {
    const auto l_value = l_id.get<std::uint64_t>();
    if (l_value == 0 || l_value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
      return std::nullopt;
    return static_cast<std::int64_t>(l_value);
  }
  if (l_id.is_number_integer()) {
    const auto l_value = l_id.get<std::int64_t>();
    if (l_value <= 0) return std::nullopt;
    return l_value;
  }
  return std::nullopt;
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
    if (in_req.image_ids_.size() == 1) {
      j["img_id"] = in_req.image_ids_.front();
    } else if (in_req.image_ids_.size() > 1) {
      j["img_ids"] = in_req.image_ids_;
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

ai_run_status pai_client::parse_status(const nlohmann::json& in_status) {
  using doodle::ai_run_status;
  if (in_status.is_number_integer() || in_status.is_number_unsigned()) {
    switch (in_status.get<std::int64_t>()) {
      case 0:
        return ai_run_status::cancelled;
      case 1:
        return ai_run_status::succeeded;
      case 3:
      case 4:
      case 10:
        return ai_run_status::running;
      case 5:
      case 9:
        return ai_run_status::queued;
      case 7:
        return ai_run_status::violation;
      case 8:
        return ai_run_status::failed;
      default:
        return ai_run_status::failed;
    }
  }
  if (in_status.is_string()) {
    const auto l_status = in_status.get<std::string>();
    if (l_status == "succeeded") return ai_run_status::succeeded;
    if (l_status == "failed" || l_status == "timed_out" || l_status == "start_failed") return ai_run_status::failed;
    if (l_status == "cancelled" || l_status == "canceled") return ai_run_status::cancelled;
    if (l_status == "running") return ai_run_status::running;
    if (l_status == "queued") return ai_run_status::queued;
  }
  return ai_run_status::failed;
}

ai_client_base::request_info_t pai_client::collect_request_info(const nlohmann::json& in_request) const {
  const auto l_video_req = in_request.get<doodle::seedance2::video_request_t>();
  const request_t l_req{l_video_req};
  if (l_req.mode_ == request_t::mode::image_to_video)
    for (const auto& l_url : l_req.image_urls_) static_cast<void>(resolve_upload_source(l_url));
  request_info_t l_info{};
  l_info.model_       = l_req.model_;
  l_info.text_prompt_ = l_req.prompt_;
  l_info.resolution_  = l_req.quality_;
  return l_info;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> pai_client::submit_task(
    const ai_run& in_task
) {
  run_task_result_t l_result{};
  l_result.status_ = ai_run_status::failed;

  if (in_task.type_ != ai_run_type::video) {
    logger_->error("PAI 后端只支持视频任务");
    l_result.data_response_ = nlohmann::json{{"error", "PAI 后端只支持视频任务"}};
    co_return l_result;
  }

  request_t l_req{in_task.data_request_.get<doodle::seedance2::video_request_t>()};
  const std::string_view l_target = l_req.mode_ == request_t::mode::text_to_video
                                        ? g_text_generate_path
                                        : g_image_generate_path;

  if (l_req.mode_ == request_t::mode::image_to_video) {
    std::unordered_map<std::string, std::int64_t> l_uploaded_images{};
    for (std::size_t l_index = 0; l_index < l_req.image_urls_.size(); ++l_index) {
      const auto& l_url = l_req.image_urls_[l_index];
      if (const auto l_it = l_uploaded_images.find(l_url); l_it != l_uploaded_images.end()) {
        l_req.image_ids_.push_back(l_it->second);
        continue;
      }
      const auto l_source = resolve_upload_source(l_url);
      const auto l_res    = co_await upload_image(l_source.path_, l_source.filename_, l_source.mime_);
      const auto l_body   = extract_body(l_res);
      const auto l_code   = response_code(l_body);
      const std::optional<std::int64_t> l_image_id =
          l_res.result_ == boost::beast::http::status::ok && l_code.has_value() && *l_code == 0
              ? parse_upload_image_id(l_body)
              : std::nullopt;
      if (!l_image_id) {
        nlohmann::json l_error = l_body;
        if (!l_error.is_object()) l_error = nlohmann::json{{"error", l_error}};
        l_error["stage"]       = "upload_image";
        l_error["image_index"] = l_index;
        l_error["http_status"] = static_cast<std::uint32_t>(l_res.result_);
        l_result.data_response_ = std::move(l_error);
        l_result.status_        = ai_run_status::failed;
        SPDLOG_LOGGER_ERROR(
            logger_, "PAI 上传图片失败: HTTP {} body {}", l_res.result_, l_result.data_response_.dump()
        );
        co_return l_result;
      }
      l_uploaded_images.emplace(l_url, *l_image_id);
      l_req.image_ids_.push_back(*l_image_id);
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
    l_result.status_ = ai_run_status::queued;
  } else {
    l_result.status_     = ai_run_status::failed;
    l_result.need_retry_ = is_retryable_http_status(l_res.result_) || (l_code && is_retryable_business_code(*l_code));
    SPDLOG_LOGGER_ERROR(logger_, "PAI 提交失败: HTTP {} body {}", l_res.result_, l_body.dump());
  }
  co_return l_result;
}

boost::asio::awaitable<http_response_t> pai_client::upload_image(
    const FSys::path& in_path, const std::string& in_filename, const std::string& in_mime
) {
  const auto l_cache_dir = core_set::get_set().get_cache_root("http");
  const auto l_boundary  = fmt::format("----doodle{}", core_set::get_set().get_uuid_str());
  const auto l_header    = fmt::format(
      "--{}\r\nContent-Disposition: form-data; name=\"image\"; filename=\"{}\"\r\nContent-Type: {}\r\n\r\n",
      l_boundary, in_filename, in_mime
  );
  const auto l_footer    = fmt::format("\r\n--{}--\r\n", l_boundary);
  const auto l_file_size = FSys::file_size(in_path);
  const auto l_form_size = l_header.size() + l_file_size + l_footer.size();
  DOODLE_CHICK(
      l_form_size <= g_max_upload_form_bytes, "PAI 上传图片表单 {} 字节超过上限 {} 字节", l_form_size,
      g_max_upload_form_bytes
  );
  const auto l_form_path =
      l_cache_dir / fmt::format("pai_upload_{}.multipart", core_set::get_set().get_uuid_str());
  boost::scope::scope_exit l_cleanup{[&l_form_path]() {
    std::error_code l_ec;
    FSys::remove(l_form_path, l_ec);
  }};
  {
    std::ifstream l_source{in_path, std::ios::binary};
    DOODLE_CHICK(l_source.is_open(), "打开 PAI 上传源文件失败: {}", in_path.generic_string());
    std::ofstream l_form{l_form_path, std::ios::binary | std::ios::trunc};
    DOODLE_CHICK(l_form.is_open(), "创建 PAI 上传表单失败: {}", l_form_path.generic_string());
    l_form.write(l_header.data(), static_cast<std::streamsize>(l_header.size()));
    std::array<char, 64 * 1024> l_buffer{};
    while (l_source) {
      l_source.read(l_buffer.data(), static_cast<std::streamsize>(l_buffer.size()));
      const auto l_count = l_source.gcount();
      if (l_count > 0) l_form.write(l_buffer.data(), l_count);
    }
    DOODLE_CHICK(l_source.eof(), "读取 PAI 上传源文件失败: {}", in_path.generic_string());
    l_form.write(l_footer.data(), static_cast<std::streamsize>(l_footer.size()));
    l_form.close();
    DOODLE_CHICK(l_form.good(), "写入 PAI 上传表单失败: {}", l_form_path.generic_string());
  }

  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::post;
  l_request.target_             = std::string{g_upload_image_path};
  l_request.body_               = http_file_body_t{.path_ = l_form_path};
  l_request.response_body_type_ = http_response_body_type::json;
  l_request.timeout_            = g_upload_timeout;
  set_pai_headers(l_request, token_, fmt::format("multipart/form-data; boundary={}", l_boundary));

  sender_          = make_sender();
  const auto l_res = co_await sender_->send(l_request);
  co_return l_res;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> pai_client::query_task(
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
  l_request.target_             = fmt::format("{}{}", g_result_path, in_task.provider_task_id_);
  l_request.response_body_type_ = http_response_body_type::json;
  l_request.timeout_            = g_request_timeout;
  set_pai_headers(l_request, token_);

  sender_          = make_sender();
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
    l_result.status_ = ai_run_status::failed;
    l_result.completion_tokens_ = 0;
    SPDLOG_LOGGER_ERROR(logger_, "PAI 查询响应中没有任务状态: {}", l_body.dump());
    co_return l_result;
  }

  const auto& l_resp = l_body.at("Resp");
  l_result.status_   = parse_status(l_resp.at("status"));
  if (l_result.status_ != ai_run_status::succeeded) {
    if (l_result.status_ != ai_run_status::queued &&
        l_result.status_ != ai_run_status::running)
      l_result.completion_tokens_ = 0;
    co_return l_result;
  }

  if (!l_resp.contains("url") || !l_resp.at("url").is_string() || l_resp.at("url").get<std::string>().empty()) {
    l_result.status_            = ai_run_status::failed;
    l_result.completion_tokens_ = 0;
    SPDLOG_LOGGER_ERROR(logger_, "PAI 任务 {} 完成但响应里没有视频 url: {}", in_task.provider_task_id_, l_body.dump());
    co_return l_result;
  }
  l_result.result_files_.push_back(l_resp.at("url").get<std::string>());

  const auto l_credits = parse_credits(l_resp);
  if (!l_credits) {
    SPDLOG_LOGGER_WARN(logger_, "PAI 任务 {} 完成但响应里没有有效 credits, 按预扣 token 结算", in_task.provider_task_id_);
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

std::size_t pai_client::default_consumed_tokens(const ai_run_type& in_task_type) const {
  if (in_task_type == ai_run_type::video)
    return static_cast<std::size_t>(tokens_of_credits(g_max_credits));
  throw_exception(doodle_error{"PAI 后端只支持视频任务"});
}

std::string pai_client::infer_url() const {
  throw_exception(doodle_error{boost::beast::http::status::not_implemented, "PAI 后端不支持推理任务"});
}

std::chrono::seconds pai_client::infer_timeout() const {
  throw_exception(doodle_error{boost::beast::http::status::not_implemented, "PAI 后端不支持推理任务"});
}

}  // namespace doodle::http
