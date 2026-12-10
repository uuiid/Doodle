#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <cstdint>
#include <string>
#include <vector>

namespace doodle::seedance2 {

struct DOODLE_CORE_API sand_request_t {
  std::string model_;
  std::string prompt_;
  std::int32_t duration_{-1};
  std::string aspect_ratio_;
  std::string resolution_;
  bool enhance_prompt_{false};
  bool generate_audio_{true};
  std::int64_t seed_{-1};
  std::vector<std::string> reference_image_urls_;

  friend void to_json(nlohmann::json& j, const sand_request_t& p) {
    j["model"]       = p.model_;
    j["prompt"]      = p.prompt_;
    j["duration"]    = p.duration_;
    j["aspectRatio"] = p.aspect_ratio_;
    if (!p.resolution_.empty()) j["resolution"] = p.resolution_;
    j["enhancePrompt"] = p.enhance_prompt_;
    j["generateAudio"] = p.generate_audio_;
    if (p.seed_ >= 0) j["seed"] = p.seed_;
    if (!p.reference_image_urls_.empty()) j["images"] = p.reference_image_urls_;
  }

  friend void from_json(const nlohmann::json& j, sand_request_t& p) {
    if (!j.is_object()) throw nlohmann::json::type_error::create(302, "Sand 请求体必须是 JSON 对象", &j);

    if (!j.contains("model") || !j.at("model").is_string())
      throw nlohmann::json::type_error::create(302, "Sand 请求体缺少必填的字符串键 model", &j);
    if (!j.contains("prompt") || !j.at("prompt").is_string())
      throw nlohmann::json::type_error::create(302, "Sand 请求体缺少必填的字符串键 prompt", &j);
    j.at("model").get_to(p.model_);
    j.at("prompt").get_to(p.prompt_);

    if (j.contains("duration") && j.at("duration").is_number_integer())
      j.at("duration").get_to(p.duration_);
    if (j.contains("aspectRatio") && j.at("aspectRatio").is_string())
      j.at("aspectRatio").get_to(p.aspect_ratio_);
    if (j.contains("resolution") && j.at("resolution").is_string())
      j.at("resolution").get_to(p.resolution_);
    if (j.contains("enhancePrompt") && j.at("enhancePrompt").is_boolean())
      j.at("enhancePrompt").get_to(p.enhance_prompt_);
    if (j.contains("generateAudio") && j.at("generateAudio").is_boolean())
      j.at("generateAudio").get_to(p.generate_audio_);
    if (j.contains("seed") && j.at("seed").is_number_integer()) j.at("seed").get_to(p.seed_);
    if (j.contains("images") && j.at("images").is_array()) j.at("images").get_to(p.reference_image_urls_);
  }
};

}  // namespace doodle::seedance2
