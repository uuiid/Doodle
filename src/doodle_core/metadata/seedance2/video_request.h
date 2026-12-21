#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace doodle::seedance2 {

enum class video_content_type {
  text,
  image,
  video,
  audio,
  draft_task,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    video_content_type, {
                            {video_content_type::text, "text"},
                            {video_content_type::image, "image_url"},
                            {video_content_type::video, "video_url"},
                            {video_content_type::audio, "audio_url"},
                            {video_content_type::draft_task, "draft_task"},
                        }
)

enum class video_image_role {
  first_frame,
  last_frame,
  reference_image,
  reference_video,
  reference_audio,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    video_image_role, {
                          {video_image_role::first_frame, "first_frame"},
                          {video_image_role::last_frame, "last_frame"},
                          {video_image_role::reference_image, "reference_image"},
                          {video_image_role::reference_video, "reference_video"},
                          {video_image_role::reference_audio, "reference_audio"},
                      }
)

struct DOODLE_CORE_API video_content_t {
  video_content_type type_;
  std::optional<video_image_role> role_;
  std::string text_;
  std::string url_;
  std::string draft_task_id_;

  friend void to_json(nlohmann::json& j, const video_content_t& p) {
    j["type"] = p.type_;
    switch (p.type_) {
      case video_content_type::text:
        j["text"] = p.text_;
        break;
      case video_content_type::image:
        if (p.role_) j["role"] = *p.role_;
        j["image_url"] = nlohmann::json{{"url", p.url_}};
        break;
      case video_content_type::video:
        if (p.role_) j["role"] = *p.role_;
        j["video_url"] = nlohmann::json{{"url", p.url_}};
        break;
      case video_content_type::audio:
        if (p.role_) j["role"] = *p.role_;
        j["audio_url"] = nlohmann::json{{"url", p.url_}};
        break;
      case video_content_type::draft_task:
        j["draft_task"] = nlohmann::json{{"id", p.draft_task_id_}};
        break;
    }
  }

  friend void from_json(const nlohmann::json& j, video_content_t& p) {
    if (!j.is_object()) throw nlohmann::json::type_error::create(302, "content 项必须是 JSON 对象", &j);
    if (!j.contains("type") || !j.at("type").is_string())
      throw nlohmann::json::type_error::create(302, "content 项缺少字符串键 type", &j);
    j.at("type").get_to(p.type_);

    if (j.contains("role")) p.role_ = j.at("role").get<video_image_role>();

    switch (p.type_) {
      case video_content_type::text:
        if (j.contains("text")) p.text_ = j.at("text").get<std::string>();
        break;
      case video_content_type::image:
        if (j.contains("image_url")) p.url_ = j.at("image_url").value("url", std::string{});
        break;
      case video_content_type::video:
        if (j.contains("video_url")) p.url_ = j.at("video_url").value("url", std::string{});
        break;
      case video_content_type::audio:
        if (j.contains("audio_url")) p.url_ = j.at("audio_url").value("url", std::string{});
        break;
      case video_content_type::draft_task:
        if (j.contains("draft_task")) p.draft_task_id_ = j.at("draft_task").value("id", std::string{});
        break;
    }
  }
};

struct DOODLE_CORE_API video_request_t {
  std::string model_;
  std::vector<video_content_t> content_;
  std::optional<std::string> resolution_;
  std::optional<std::string> ratio_;
  std::optional<std::int32_t> duration_;
  std::optional<bool> generate_audio_;
  std::optional<bool> watermark_;
  std::optional<bool> draft_;
  std::optional<std::int32_t> seed_;
  std::optional<std::int64_t> template_id_;

  [[nodiscard]] std::vector<std::string> text_items() const {
    std::vector<std::string> l_result{};
    for (const auto& l_content : content_)
      if (l_content.type_ == video_content_type::text) l_result.push_back(l_content.text_);
    return l_result;
  }

  [[nodiscard]] std::size_t count(video_content_type in_type) const {
    std::size_t l_count{0};
    for (const auto& l_content : content_)
      if (l_content.type_ == in_type) ++l_count;
    return l_count;
  }

  [[nodiscard]] std::vector<std::string> image_urls(video_image_role in_role) const {
    std::vector<std::string> l_result{};
    for (const auto& l_content : content_)
      if (l_content.type_ == video_content_type::image &&
          l_content.role_.value_or(video_image_role::reference_image) == in_role)
        l_result.push_back(l_content.url_);
    return l_result;
  }

  friend void to_json(nlohmann::json& j, const video_request_t& p) {
    j["model"]   = p.model_;
    j["content"] = p.content_;
    if (p.resolution_) j["resolution"] = *p.resolution_;
    if (p.ratio_) j["ratio"] = *p.ratio_;
    if (p.duration_) j["duration"] = *p.duration_;
    if (p.generate_audio_) j["generate_audio"] = *p.generate_audio_;
    if (p.watermark_) j["watermark"] = *p.watermark_;
    if (p.draft_) j["draft"] = *p.draft_;
    if (p.seed_) j["seed"] = *p.seed_;
    if (p.template_id_) j["template_id"] = *p.template_id_;
  }

  friend void from_json(const nlohmann::json& j, video_request_t& p) {
    if (!j.is_object()) throw nlohmann::json::type_error::create(302, "视频请求体必须是 JSON 对象", &j);

    if (!j.contains("model") || !j.at("model").is_string())
      throw nlohmann::json::type_error::create(302, "视频请求体缺少必填的字符串键 model", &j);
    j.at("model").get_to(p.model_);

    if (!j.contains("content") || !j.at("content").is_array())
      throw nlohmann::json::type_error::create(302, "视频请求体缺少必填的数组键 content", &j);
    j.at("content").get_to(p.content_);

    if (j.contains("resolution")) p.resolution_ = j.at("resolution").get<std::string>();
    if (j.contains("ratio")) p.ratio_ = j.at("ratio").get<std::string>();
    if (j.contains("duration")) p.duration_ = j.at("duration").get<std::int32_t>();
    if (j.contains("generate_audio")) p.generate_audio_ = j.at("generate_audio").get<bool>();
    if (j.contains("watermark")) p.watermark_ = j.at("watermark").get<bool>();
    if (j.contains("draft")) p.draft_ = j.at("draft").get<bool>();
    if (j.contains("seed")) p.seed_ = j.at("seed").get<std::int32_t>();
    if (j.contains("template_id")) p.template_id_ = j.at("template_id").get<std::int64_t>();
  }
};

}  // namespace doodle::seedance2
