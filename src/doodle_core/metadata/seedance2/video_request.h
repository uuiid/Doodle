#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <cstdint>
#include <string>
#include <vector>

namespace doodle::seedance2 {

enum class video_content_type {
  text,
  image,
  video,
  audio,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    video_content_type, {
                            {video_content_type::text, "text"},
                            {video_content_type::image, "image_url"},
                            {video_content_type::video, "video_url"},
                            {video_content_type::audio, "audio_url"},
                        }
)

enum class video_image_role {
  first_frame,
  last_frame,
  reference,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    video_image_role, {
                          {video_image_role::first_frame, "first_frame"},
                          {video_image_role::last_frame, "last_frame"},
                          {video_image_role::reference, "reference_image"},
                      }
)

struct DOODLE_CORE_API video_content_t {
  video_content_type type_;
  video_image_role role_{video_image_role::reference};
  std::string text_;
  std::string url_;

  friend void to_json(nlohmann::json& j, const video_content_t& p) {
    j["type"] = p.type_;
    switch (p.type_) {
      case video_content_type::text:
        j["text"] = p.text_;
        break;
      case video_content_type::image:
        j["role"]      = p.role_;
        j["image_url"] = nlohmann::json{{"url", p.url_}};
        break;
      case video_content_type::video:
        j["role"]      = video_image_role::reference;
        j["video_url"] = nlohmann::json{{"url", p.url_}};
        break;
      case video_content_type::audio:
        j["role"]      = video_image_role::reference;
        j["audio_url"] = nlohmann::json{{"url", p.url_}};
        break;
    }
  }

  friend void from_json(const nlohmann::json& j, video_content_t& p) {
    if (!j.is_object()) throw nlohmann::json::type_error::create(302, "content 项必须是 JSON 对象", &j);
    if (!j.contains("type") || !j.at("type").is_string())
      throw nlohmann::json::type_error::create(302, "content 项缺少字符串键 type", &j);
    j.at("type").get_to(p.type_);

    switch (p.type_) {
      case video_content_type::text:
        if (j.contains("text") && j.at("text").is_string()) j.at("text").get_to(p.text_);
        break;
      case video_content_type::image:
        if (j.contains("role") && j.at("role").is_string()) j.at("role").get_to(p.role_);
        if (j.contains("image_url") && j.at("image_url").is_object())
          p.url_ = j.at("image_url").value("url", std::string{});
        break;
      case video_content_type::video:
        if (j.contains("video_url") && j.at("video_url").is_object())
          p.url_ = j.at("video_url").value("url", std::string{});
        break;
      case video_content_type::audio:
        if (j.contains("audio_url") && j.at("audio_url").is_object())
          p.url_ = j.at("audio_url").value("url", std::string{});
        break;
    }
  }
};

struct DOODLE_CORE_API video_request_t {
  std::string model_;
  std::vector<video_content_t> content_;
  std::string resolution_;
  std::string ratio_;
  std::int32_t duration_{-1};
  bool generate_audio_{true};
  bool watermark_{false};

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
      if (l_content.type_ == video_content_type::image && l_content.role_ == in_role)
        l_result.push_back(l_content.url_);
    return l_result;
  }

  friend void to_json(nlohmann::json& j, const video_request_t& p) {
    j["model"]   = p.model_;
    j["content"] = p.content_;
    if (!p.resolution_.empty()) j["resolution"] = p.resolution_;
    if (!p.ratio_.empty()) j["ratio"] = p.ratio_;
    j["duration"]       = p.duration_;
    j["generate_audio"] = p.generate_audio_;
    j["watermark"]      = p.watermark_;
  }

  friend void from_json(const nlohmann::json& j, video_request_t& p) {
    if (!j.is_object()) throw nlohmann::json::type_error::create(302, "视频请求体必须是 JSON 对象", &j);

    if (!j.contains("model") || !j.at("model").is_string())
      throw nlohmann::json::type_error::create(302, "视频请求体缺少必填的字符串键 model", &j);
    j.at("model").get_to(p.model_);

    if (!j.contains("content") || !j.at("content").is_array())
      throw nlohmann::json::type_error::create(302, "视频请求体缺少必填的数组键 content", &j);
    j.at("content").get_to(p.content_);

    if (j.contains("resolution") && j.at("resolution").is_string()) j.at("resolution").get_to(p.resolution_);
    if (j.contains("ratio") && j.at("ratio").is_string()) j.at("ratio").get_to(p.ratio_);
    if (j.contains("duration") && j.at("duration").is_number_integer()) j.at("duration").get_to(p.duration_);
    if (j.contains("generate_audio") && j.at("generate_audio").is_boolean())
      j.at("generate_audio").get_to(p.generate_audio_);
    if (j.contains("watermark") && j.at("watermark").is_boolean()) j.at("watermark").get_to(p.watermark_);
  }
};

}  // namespace doodle::seedance2
