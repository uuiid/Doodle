#include "sand_client.h"

#include <doodle_core/exception/exception.h>
#include <doodle_core/metadata/kitsu_ctx_t.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/global_function.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>
#include <doodle_lib/logger/logger.h>

#include <boost/scope/scope_exit.hpp>
#include <boost/system/system_error.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <fmt/format.h>
#include <limits>
#include <ranges>
#include <regex>
#include <system_error>
#include <unordered_map>

namespace doodle::http {

namespace {

constexpr std::string_view g_generations_path{"/v2/generations"};
constexpr std::string_view g_assets_path{"/v1/assets"};
constexpr std::string_view g_pictures_prefix{"/api/seedance2/pictures/"};
constexpr std::string_view g_pictures_8n_1_prefix{"/api/seedance2/pictures_8n_1/"};
constexpr std::string_view g_only_resolution{"1080p"};
constexpr std::string_view g_adaptive_aspect_ratio{"adaptive"};
const std::regex g_aspect_ratio_regex{R"(^[1-9][0-9]{0,4}:[1-9][0-9]{0,4}$)"};
const std::regex g_uuid_regex{R"(^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$)"};
constexpr std::chrono::seconds g_request_timeout{300};
constexpr std::chrono::seconds g_upload_timeout{1200};
constexpr std::size_t g_max_reference_images{10};
constexpr std::int32_t g_model_decided_duration{-1};
constexpr std::uintmax_t g_max_upload_form_bytes{201'048'576};
constexpr std::uintmax_t g_max_image_bytes{30'000'000};
constexpr std::uintmax_t g_max_video_bytes{200'000'000};
constexpr std::uintmax_t g_max_audio_bytes{15'000'000};

struct model_pricing {
  std::string_view name;
  double usd_per_second;
  bool charge_on_failure;
  bool charge_on_violation;
};

// 价格来源: https://platform.sand.ai/docs/model-pricing/ (Real-time API pricing)。
// 本项目按 token 结算: tokens = usd_per_second * seconds / g_cny_per_usd
//                          * g_tokens_per_million / g_cny_per_million_tokens。
constexpr model_pricing g_model_pricings[] = {
    {"magi-2", 0.08, false, false},
};

constexpr model_pricing g_sand_default_pricing{g_model_pricings[0]};
constexpr std::int32_t k_max_billed_duration{30};

std::int64_t tokens_of_seconds(const model_pricing& in_pricing, std::int32_t in_seconds) {
  const auto l_usd = in_pricing.usd_per_second * static_cast<double>(in_seconds);
  const auto l_cny = l_usd * static_cast<double>(doodle_config::g_cny_per_usd);
  const auto l_tokens = l_cny / static_cast<double>(doodle_config::g_cny_per_million_tokens) *
                        static_cast<double>(doodle_config::g_tokens_per_million);
  return static_cast<std::int64_t>(std::llround(l_tokens));
}

const model_pricing& find_pricing(std::string_view in_name) {
  for (const auto& l_p : g_model_pricings)
    if (l_p.name == in_name) return l_p;
  throw_exception(
      http_request_error{boost::beast::http::status::bad_request, fmt::format("模型 {} 未登记定价, 不允许提交", in_name)}
  );
}

std::string normalize_aspect_ratio(std::string_view in_ratio) {
  if (in_ratio.empty()) return std::string{g_adaptive_aspect_ratio};
  DOODLE_CHICK_HTTP(
      std::regex_match(in_ratio.begin(), in_ratio.end(), g_aspect_ratio_regex), bad_request,
      "宽高比格式必须是 w:h 或 {}, 收到 {}", g_adaptive_aspect_ratio, in_ratio
  );
  return std::string{in_ratio};
}

std::string normalize_resolution(std::string_view in_resolution) {
  if (in_resolution.empty()) return std::string{g_only_resolution};
  DOODLE_CHICK_HTTP(
      in_resolution == g_only_resolution, bad_request, "Sand 后端仅支持分辨率 {}, 收到 {}", g_only_resolution,
      in_resolution
  );
  return std::string{in_resolution};
}

std::string model_of_task(const doodle::seedance2::task& in_task) {
  const auto& l_req = in_task.data_request_;
  if (!l_req.is_object() || !l_req.contains("model") || !l_req.at("model").is_string()) return {};
  return l_req.at("model").get<std::string>();
}

struct media_rule_t {
  std::string_view kind_;
  std::string_view mime_;
  std::uintmax_t max_bytes_;
  bool allow_equal_;
};

struct upload_source_t {
  FSys::path path_{};
  std::string filename_{};
  std::string mime_{};
  std::uintmax_t size_{};
};

std::string to_lower(std::string in_value) {
  std::ranges::transform(
      in_value, in_value.begin(), [](unsigned char in_c) { return static_cast<char>(std::tolower(in_c)); }
  );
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

media_rule_t media_rule_of(sand_client::part_t::part_type in_type, std::string_view in_ext) {
  using part_type = sand_client::part_t::part_type;
  switch (in_type) {
    case part_type::image:
      if (in_ext == ".jpg" || in_ext == ".jpeg") return {"图片", "image/jpeg", g_max_image_bytes, false};
      if (in_ext == ".png") return {"图片", "image/png", g_max_image_bytes, false};
      if (in_ext == ".webp") return {"图片", "image/webp", g_max_image_bytes, false};
      if (in_ext == ".bmp") return {"图片", "image/bmp", g_max_image_bytes, false};
      if (in_ext == ".tif" || in_ext == ".tiff") return {"图片", "image/tiff", g_max_image_bytes, false};
      if (in_ext == ".gif") return {"图片", "image/gif", g_max_image_bytes, false};
      if (in_ext == ".heic") return {"图片", "image/heic", g_max_image_bytes, false};
      if (in_ext == ".heif") return {"图片", "image/heif", g_max_image_bytes, false};
      break;
    case part_type::video:
      if (in_ext == ".mp4") return {"视频", "video/mp4", g_max_video_bytes, true};
      if (in_ext == ".mov") return {"视频", "video/quicktime", g_max_video_bytes, true};
      break;
    case part_type::audio:
      if (in_ext == ".wav") return {"音频", "audio/wav", g_max_audio_bytes, true};
      if (in_ext == ".mp3") return {"音频", "audio/mpeg", g_max_audio_bytes, true};
      break;
    default:
      break;
  }
  throw_exception(
      http_request_error{
          boost::beast::http::status::bad_request, fmt::format("Sand 不支持的参考素材扩展名: {}", in_ext)
      }
  );
}

upload_source_t resolve_upload_source(std::string_view in_url, sand_client::part_t::part_type in_type) {
  const auto l_path     = path_of_site_url(in_url);
  const bool l_is_8n_1  = l_path.starts_with(g_pictures_8n_1_prefix);
  const auto l_prefix   = l_is_8n_1 ? g_pictures_8n_1_prefix : g_pictures_prefix;
  DOODLE_CHICK_HTTP(
      l_path.starts_with(l_prefix), bad_request, "Sand 参考素材仅支持本站素材 URL, 收到: {}", in_url
  );
  const auto l_name_str = std::string{l_path.substr(l_prefix.size())};
  DOODLE_CHICK_HTTP(
      !l_name_str.empty() && l_name_str.find_first_of("/\\") == std::string::npos, bad_request,
      "Sand 参考素材 URL 非法: {}", in_url
  );
  const FSys::path l_name{l_name_str};
  const auto l_ext  = l_name.extension().generic_string();
  const auto l_stem = l_name.stem().generic_string();
  DOODLE_CHICK_HTTP(
      !l_ext.empty() && std::regex_match(l_stem, g_uuid_regex), bad_request, "Sand 参考素材 URL 非法: {}", in_url
  );
  const auto l_rule = media_rule_of(in_type, to_lower(l_ext));
  const auto l_id   = from_uuid_str(l_stem);
  const auto l_file = l_is_8n_1 ? g_kitsu_ctx().get_sd2_pictures_file_8n_1(l_id, l_ext)
                                : g_kitsu_ctx().get_sd2_pictures_file(l_id, l_ext);
  std::error_code l_ec;
  const auto l_is_file = FSys::is_regular_file(l_file, l_ec);
  DOODLE_CHICK_HTTP(
      !l_ec && l_is_file, bad_request, "Sand 参考{}素材文件不存在: {}", l_rule.kind_, in_url
  );
  const auto l_size = FSys::file_size(l_file, l_ec);
  DOODLE_CHICK_HTTP(
      !l_ec, bad_request, "无法读取 Sand 参考{}素材文件大小: {} ({})", l_rule.kind_, l_file.generic_string(),
      l_ec.message()
  );
  DOODLE_CHICK_HTTP(
      l_size > 0, bad_request, "Sand 参考{}素材文件为空: {}", l_rule.kind_, in_url
  );
  const bool l_size_ok = l_rule.allow_equal_ ? l_size <= l_rule.max_bytes_ : l_size < l_rule.max_bytes_;
  DOODLE_CHICK_HTTP(
      l_size_ok, bad_request, "Sand 参考{}素材大小 {} 字节超出限制 {} 字节: {}", l_rule.kind_, l_size,
      l_rule.max_bytes_, in_url
  );
  return upload_source_t{
      .path_     = l_file,
      .filename_ = l_file.filename().generic_string(),
      .mime_     = std::string{l_rule.mime_},
      .size_     = l_size,
  };
}

bool is_submit_retryable(boost::beast::http::status in_status) {
  return in_status == boost::beast::http::status::too_many_requests ||
         in_status == boost::beast::http::status::internal_server_error ||
         in_status == boost::beast::http::status::service_unavailable ||
         in_status == boost::beast::http::status::bad_gateway ||
         in_status == boost::beast::http::status::gateway_timeout;
}

std::string parse_upload_asset_id(const nlohmann::json& in_body) {
  DOODLE_CHICK(
      in_body.is_object() && in_body.contains("id"), "Sand 上传素材响应缺少 id: {}", in_body.dump()
  );
  const auto& l_id = in_body.at("id");
  DOODLE_CHICK(
      l_id.is_number_integer() || l_id.is_number_unsigned(), "Sand 上传素材响应 id 不是整数: {}", l_id.dump()
  );
  if (l_id.is_number_unsigned()) {
    const auto l_value = l_id.get<std::uint64_t>();
    DOODLE_CHICK(
        l_value > 0 && l_value <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()),
        "Sand 上传素材响应 id 超出 int64 范围: {}", l_value
    );
    return fmt::format("{}", l_value);
  }
  const auto l_value = l_id.get<std::int64_t>();
  DOODLE_CHICK(l_value > 0, "Sand 上传素材响应 id 必须为正 int64: {}", l_value);
  return fmt::format("{}", l_value);
}

std::string_view part_type_name(sand_client::part_t::part_type in_type) {
  switch (in_type) {
    case sand_client::part_t::part_type::text: return "text";
    case sand_client::part_t::part_type::image: return "image";
    case sand_client::part_t::part_type::video: return "video";
    case sand_client::part_t::part_type::audio: return "audio";
  }
  return {};
}

}  // namespace

void to_json(nlohmann::json& j, const sand_client::part_t& in_part) {
  switch (in_part.type_) {
    case sand_client::part_t::part_type::text:
      j["type"] = "text";
      j["text"] = in_part.text_;
      break;
    case sand_client::part_t::part_type::image:
      j["type"]  = "reference_image";
      j["image"] = nlohmann::json{{"assetId", in_part.asset_id_}};
      break;
    case sand_client::part_t::part_type::video:
      j["type"]  = "reference_video";
      j["video"] = nlohmann::json{{"assetId", in_part.asset_id_}};
      break;
    case sand_client::part_t::part_type::audio:
      j["type"]  = "reference_audio";
      j["audio"] = nlohmann::json{{"assetId", in_part.asset_id_}};
      break;
  }
}

sand_client::request_t::request_t(const doodle::seedance2::video_request_t& in_req)
    : model_(in_req.model_),
      duration_(in_req.duration_.value_or(0) == 0 ? g_model_decided_duration : in_req.duration_.value_or(0)),
      aspect_ratio_(normalize_aspect_ratio(in_req.ratio_.value_or(std::string{}))),
      resolution_(normalize_resolution(in_req.resolution_.value_or(std::string{}))),
      generate_audio_(in_req.generate_audio_.value_or(true)) {
  const auto l_prompts = in_req.text_items();
  std::string l_prompt{};
  for (const auto& l_text : l_prompts) {
    if (!l_prompt.empty()) l_prompt += "\n";
    l_prompt += l_text;
  }
  parts_.emplace_back(part_t{.type_ = part_t::part_type::text, .text_ = std::move(l_prompt)});

  for (const auto& l_content : in_req.content_) {
    switch (l_content.type_) {
      case doodle::seedance2::video_content_type::image:
        if (l_content.role_.value_or(doodle::seedance2::video_image_role::reference_image) !=
            doodle::seedance2::video_image_role::reference_image)
          continue;
        parts_.emplace_back(part_t{.type_ = part_t::part_type::image, .url_ = l_content.url_});
        break;
      case doodle::seedance2::video_content_type::video:
        if (l_content.role_ && *l_content.role_ != doodle::seedance2::video_image_role::reference_video) continue;
        parts_.emplace_back(part_t{.type_ = part_t::part_type::video, .url_ = l_content.url_});
        break;
      case doodle::seedance2::video_content_type::audio:
        if (l_content.role_ && *l_content.role_ != doodle::seedance2::video_image_role::reference_audio) continue;
        parts_.emplace_back(part_t{.type_ = part_t::part_type::audio, .url_ = l_content.url_});
        break;
      default:
        break;
    }
  }
}

void to_json(nlohmann::json& j, const sand_client::request_t& in_req) {
  j["model"]         = in_req.model_;
  j["parts"]         = in_req.parts_;
  j["duration"]      = in_req.duration_;
  j["aspectRatio"]   = in_req.aspect_ratio_;
  if (!in_req.resolution_.empty()) j["resolution"] = in_req.resolution_;
  j["enhancePrompt"] = in_req.enhance_prompt_;
  j["generateAudio"] = in_req.generate_audio_;
  if (in_req.seed_ >= 0) j["seed"] = in_req.seed_;
}

doodle::seedance2::task_status sand_client::parse_status(std::string_view in_status) {
  if (in_status == "queued" || in_status == "processing") return doodle::seedance2::task_status::running;
  if (in_status == "succeeded") return doodle::seedance2::task_status::succeeded;
  if (in_status == "failed") return doodle::seedance2::task_status::failed;
  if (in_status == "canceled") return doodle::seedance2::task_status::cancelled;
  return doodle::seedance2::task_status::failed;
}

ai_client_base::request_info_t sand_client::collect_request_info(const nlohmann::json& in_request) const {
  const auto l_req = in_request.get<doodle::seedance2::video_request_t>();

  const auto l_reference_images = l_req.image_urls(doodle::seedance2::video_image_role::reference_image);
  DOODLE_CHICK_HTTP(
      l_reference_images.size() <= g_max_reference_images, bad_request, "参考图最多 {} 张, 收到 {} 张",
      g_max_reference_images, l_reference_images.size()
  );
  const auto l_prompts = l_req.text_items();
  request_info_t l_info{};
  l_info.model_      = l_req.model_;
  l_info.resolution_ = normalize_resolution(l_req.resolution_.value_or(std::string{}));
  for (const auto& l_text : l_prompts) {
    if (!l_info.text_prompt_.empty()) l_info.text_prompt_ += "\n";
    l_info.text_prompt_ += l_text;
  }

  DOODLE_CHICK_HTTP(!l_info.model_.empty(), bad_request, "缺少模型名称");
  DOODLE_CHICK_HTTP(!l_info.text_prompt_.empty(), bad_request, "缺少提示词");
  const auto l_duration = l_req.duration_.value_or(g_model_decided_duration);
  DOODLE_CHICK_HTTP(
      l_duration == g_model_decided_duration || l_duration > 0, bad_request, "时长必须是正整数秒或 -1, 收到 {}",
      l_duration
  );
  const request_t l_sand_req{l_req};
  for (const auto& l_part : l_sand_req.parts_)
    if (l_part.type_ != part_t::part_type::text) static_cast<void>(resolve_upload_source(l_part.url_, l_part.type_));

  find_pricing(l_info.model_);
  normalize_aspect_ratio(l_req.ratio_.value_or(std::string{}));
  return l_info;
}

boost::asio::awaitable<http_response_t> sand_client::upload_asset(
    const FSys::path& in_path, const std::string& in_filename, const std::string& in_mime
) {
  const auto l_cache_dir = core_set::get_set().get_cache_root("http");
  const auto l_boundary  = fmt::format("----doodle{}", core_set::get_set().get_uuid_str());
  const auto l_header    = fmt::format(
      "--{}\r\nContent-Disposition: form-data; name=\"file\"; filename=\"{}\"\r\nContent-Type: {}\r\n\r\n",
      l_boundary, in_filename, in_mime
  );
  const auto l_footer    = fmt::format("\r\n--{}--\r\n", l_boundary);
  const auto l_file_size = FSys::file_size(in_path);
  const auto l_form_size = l_header.size() + l_file_size + l_footer.size();
  DOODLE_CHICK(
      l_form_size <= g_max_upload_form_bytes, "Sand 上传素材表单 {} 字节超过上限 {} 字节", l_form_size,
      g_max_upload_form_bytes
  );
  const auto l_form_path = l_cache_dir / fmt::format("sand_upload_{}.multipart", core_set::get_set().get_uuid_str());
  boost::scope::scope_exit l_cleanup{[&l_form_path]() {
    std::error_code l_ec;
    FSys::remove(l_form_path, l_ec);
  }};
  {
    std::ifstream l_source{in_path, std::ios::binary};
    DOODLE_CHICK(l_source.is_open(), "打开 Sand 上传源文件失败: {}", in_path.generic_string());
    std::ofstream l_form{l_form_path, std::ios::binary | std::ios::trunc};
    DOODLE_CHICK(l_form.is_open(), "创建 Sand 上传表单失败: {}", l_form_path.generic_string());
    l_form.write(l_header.data(), static_cast<std::streamsize>(l_header.size()));
    std::array<char, 64 * 1024> l_buffer{};
    while (l_source) {
      l_source.read(l_buffer.data(), static_cast<std::streamsize>(l_buffer.size()));
      const auto l_count = l_source.gcount();
      if (l_count > 0) l_form.write(l_buffer.data(), l_count);
    }
    DOODLE_CHICK(l_source.eof(), "读取 Sand 上传源文件失败: {}", in_path.generic_string());
    l_form.write(l_footer.data(), static_cast<std::streamsize>(l_footer.size()));
    l_form.close();
    DOODLE_CHICK(l_form.good(), "写入 Sand 上传表单失败: {}", l_form_path.generic_string());
  }

  http_request_t l_http_request{};
  l_http_request.method_             = boost::beast::http::verb::post;
  l_http_request.target_             = std::string{g_assets_path};
  l_http_request.body_               = http_file_body_t{.path_ = l_form_path};
  l_http_request.response_body_type_ = http_response_body_type::json;
  l_http_request.timeout_            = g_upload_timeout;
  l_http_request.header_.set(
      boost::beast::http::field::content_type, fmt::format("multipart/form-data; boundary={}", l_boundary)
  );
  l_http_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_http_request.header_.set(boost::beast::http::field::accept, "application/json");
  l_http_request.header_.set(
      boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle"
  );
  l_http_request.header_.set(boost::beast::http::field::connection, "keep-alive");

  sender_           = make_sender();
  const auto l_res  = co_await sender_->send(l_http_request);
  co_return l_res;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> sand_client::submit_task(
    const doodle::seedance2::task& in_task
) {
  run_task_result_t l_result{};
  l_result.status_ = doodle::seedance2::task_status::failed;

  if (in_task.type_ == doodle::seedance2::task_type::inference) {
    logger_->error("Sand 后端不支持推理任务");
    l_result.data_response_ = nlohmann::json{{"error", "Sand 后端不支持推理任务"}};
    co_return l_result;
  }
  if (in_task.type_ == doodle::seedance2::task_type::picture) {
    logger_->error("Sand 后端不支持图片任务");
    l_result.data_response_ = nlohmann::json{{"error", "Sand 后端不支持图片任务"}};
    co_return l_result;
  }

  const auto l_req_body = in_task.data_request_.get<doodle::seedance2::video_request_t>();
  request_t l_sand_req{l_req_body};

  const auto l_has_reference_media = std::ranges::any_of(
      l_sand_req.parts_, [](const part_t& in_part) { return in_part.type_ != part_t::part_type::text; }
  );
  if (l_has_reference_media) {
    bool l_upload_failed               = false;
    std::string l_local_error{};
    std::unordered_map<std::string, std::string> l_uploaded_assets{};
    try {
      for (std::size_t i = 0; i < l_sand_req.parts_.size(); ++i) {
        auto& l_part = l_sand_req.parts_[i];
        if (l_part.type_ == part_t::part_type::text) continue;
        const auto l_source = resolve_upload_source(l_part.url_, l_part.type_);
        const auto l_key    = fmt::format("{}|{}", static_cast<int>(l_part.type_), l_part.url_);
        if (const auto l_it = l_uploaded_assets.find(l_key); l_it != l_uploaded_assets.end()) {
          l_part.asset_id_ = l_it->second;
          continue;
        }
        const auto l_res = co_await upload_asset(l_source.path_, l_source.filename_, l_source.mime_);
        if (l_res.result_ != boost::beast::http::status::ok) {
          l_upload_failed = true;
          nlohmann::json l_error = nlohmann::json::object();
          if (const auto* l_body = std::get_if<nlohmann::json>(&l_res.body_); l_body != nullptr)
            l_error = *l_body;
          else
            l_error["error"] = l_res.body_as_string();
          if (!l_error.is_object()) l_error = nlohmann::json{{"error", l_error}};
          l_error["stage"]       = "upload_asset";
          l_error["part_index"]  = i;
          l_error["part_type"]   = part_type_name(l_part.type_);
          l_error["http_status"] = static_cast<std::uint32_t>(l_res.result_);
          l_result.data_response_ = std::move(l_error);
          l_result.status_        = doodle::seedance2::task_status::failed;
          l_result.need_retry_    = is_submit_retryable(l_res.result_);
          SPDLOG_LOGGER_ERROR(
              logger_, "Sand 上传素材失败: HTTP {} body {}", l_res.result_, l_result.data_response_.dump()
          );
          break;
        }
        l_part.asset_id_ = parse_upload_asset_id(std::get<nlohmann::json>(l_res.body_));
        l_uploaded_assets.emplace(l_key, l_part.asset_id_);
      }
    } catch (const std::exception& l_e) {
      l_local_error = l_e.what();
    }
    if (!l_local_error.empty()) {
      l_result.status_        = doodle::seedance2::task_status::failed;
      l_result.data_response_ = nlohmann::json{{"stage", "upload_asset"}, {"error", l_local_error}};
      logger_->error("Sand 上传素材失败: {}", l_local_error);
      co_return l_result;
    }
    if (l_upload_failed) co_return l_result;
  }

  const nlohmann::json l_body = l_sand_req;

  http_request_t l_http_request{};
  l_http_request.method_             = boost::beast::http::verb::post;
  l_http_request.target_             = std::string{g_generations_path};
  l_http_request.body_               = l_body;
  l_http_request.response_body_type_ = http_response_body_type::json;
  l_http_request.timeout_            = g_request_timeout;
  l_http_request.header_.set(boost::beast::http::field::content_type, "application/json");
  l_http_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_http_request.header_.set(boost::beast::http::field::accept, "application/json");
  l_http_request.header_.set(
      boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle"
  );
  l_http_request.header_.set(boost::beast::http::field::connection, "keep-alive");

  sender_           = make_sender();
  const auto l_res  = co_await sender_->send(l_http_request);

  l_result.data_response_ = std::get<nlohmann::json>(l_res.body_);
  l_result.task_id_       = l_result.data_response_.get<response_t>().id_;

  if (is_submit_retryable(l_res.result_)) l_result.need_retry_ = true;

  if (l_res.result_ == boost::beast::http::status::accepted && !l_result.task_id_.empty()) {
    l_result.status_ = doodle::seedance2::task_status::queued;
  } else {
    l_result.status_ = doodle::seedance2::task_status::failed;
    SPDLOG_LOGGER_ERROR(logger_, "Sand 提交失败: HTTP {} body {}", l_res.result_, l_result.data_response_.dump());
  }
  co_return l_result;
}

boost::asio::awaitable<ai_client_base::run_task_result_t> sand_client::query_task(
    const doodle::seedance2::task& in_task
) {
  run_task_result_t l_result{};
  l_result.status_ = doodle::seedance2::task_status::failed;
  if (in_task.task_id_.empty()) {
    l_result.data_response_ = nlohmann::json{{"error", "task id 为空, 无法查询"}};
    co_return l_result;
  }

  http_request_t l_http_request{};
  l_http_request.method_             = boost::beast::http::verb::get;
  l_http_request.target_             = fmt::format("{}/{}", g_generations_path, in_task.task_id_);
  l_http_request.response_body_type_ = http_response_body_type::json;
  l_http_request.timeout_            = g_request_timeout;
  l_http_request.header_.set(boost::beast::http::field::authorization, fmt::format("Bearer {}", token_));
  l_http_request.header_.set(boost::beast::http::field::accept, "application/json");
  l_http_request.header_.set(
      boost::beast::http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + " doodle"
  );
  l_http_request.header_.set(boost::beast::http::field::connection, "keep-alive");

  sender_           = make_sender();
  const auto l_res  = co_await sender_->send(l_http_request);

  if (l_res.result_ == boost::beast::http::status::too_many_requests ||
      l_res.result_ == boost::beast::http::status::internal_server_error ||
      l_res.result_ == boost::beast::http::status::bad_gateway ||
      l_res.result_ == boost::beast::http::status::gateway_timeout) {
    l_result.status_     = doodle::seedance2::task_status::failed;
    l_result.need_retry_ = true;
    if (const auto* l_body = std::get_if<nlohmann::json>(&l_res.body_); l_body != nullptr)
      l_result.data_response_ = *l_body;
    else
      l_result.data_response_ = nlohmann::json{{"error", l_res.body_as_string()}};
    SPDLOG_LOGGER_ERROR(
        logger_, "Sand 查询失败(可重试): HTTP {} body {}", l_res.result_, l_result.data_response_.dump()
    );
    co_return l_result;
  }

  DOODLE_CHICK(
      l_res.result_ == boost::beast::http::status::ok, "sand query_task error: HTTP {} body {}", l_res.result_,
      std::get<nlohmann::json>(l_res.body_).dump()
  );

  l_result.data_response_ = std::get<nlohmann::json>(l_res.body_);
  l_result.task_id_       = in_task.task_id_;

  const auto l_resp     = l_result.data_response_.get<generation_t>();
  const auto& l_pricing = find_pricing(model_of_task(in_task));

  const auto l_seconds  = l_resp.output_.duration_ > 0
                              ? l_resp.output_.duration_
                              : static_cast<std::int32_t>(std::ceil(l_resp.output_.media_duration_));
  if (l_result.status_ == doodle::seedance2::task_status::succeeded && l_seconds <= 0)
    logger_->warn("Sand 视频任务 {} 完成但响应里没有时长, 按 0 token 结算", in_task.task_id_);

  l_result.status_ = parse_status(l_resp.status_);
  switch (l_result.status_) {
    case doodle::seedance2::task_status::succeeded:
      l_result.completion_tokens_ = tokens_of_seconds(l_pricing, l_seconds);
      break;
    case doodle::seedance2::task_status::failed:
      l_result.completion_tokens_ = l_pricing.charge_on_failure ? tokens_of_seconds(l_pricing, l_seconds) : 0;
      break;
    case doodle::seedance2::task_status::violation:
      l_result.completion_tokens_ = l_pricing.charge_on_violation ? tokens_of_seconds(l_pricing, l_seconds) : 0;
      break;
    default:
      l_result.completion_tokens_ = 0;
      break;
  }

  if (l_result.status_ == doodle::seedance2::task_status::succeeded) {
    if (l_resp.output_.video_url_.empty()) {
      logger_->error("Sand 视频任务 {} 完成但响应里没有 videoUrl", in_task.task_id_);
      l_result.status_            = doodle::seedance2::task_status::failed;
      l_result.completion_tokens_ = 0;
    } else {
      l_result.result_files_.push_back(l_resp.output_.video_url_);
    }
  }

  co_return l_result;
}

boost::asio::awaitable<void> sand_client::cancel_task(const std::string& in_task_id) {
  throw_exception(doodle_error{"sand_client::cancel_task not supported"});
  co_return;
}

boost::asio::awaitable<void> sand_client::download_result(run_task_result_t& in_data) {
  for (auto& l_url : in_data.result_files_) {
    auto l_file = co_await download_raw_file(l_url);
    in_data.result_file_paths_.push_back(l_file);
  }
}

std::size_t sand_client::default_consumed_tokens(const doodle::seedance2::task_type& in_task_type) const {
  switch (in_task_type) {
    case doodle::seedance2::task_type::video:
      return static_cast<std::size_t>(tokens_of_seconds(g_sand_default_pricing, k_max_billed_duration));
    default:
      throw_exception(doodle_error{"Sand 后端只支持视频任务"});
  }
}

}  // namespace doodle::http
