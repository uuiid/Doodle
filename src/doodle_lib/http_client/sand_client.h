#pragma once

#include <doodle_core/metadata/seedance2/ai_run.h>
#include <doodle_core/metadata/seedance2/video_request.h>

#include "ai_client_base.h"
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace doodle::http {

class DOODLELIB_API sand_client : public ai_client_base {
  constexpr static std::string_view g_default_host{"https://api.sandai.cn"};

 public:
  struct part_t {
    enum class part_type {
      text,
      image,
      video,
      audio,
    };
    part_type type_;
    std::string text_;
    std::string url_;
    std::string asset_id_;

    friend void to_json(nlohmann::json& j, const part_t& in_part);
  };

  struct request_t {
    std::string model_;
    std::int32_t duration_{-1};
    std::string aspect_ratio_;
    std::string resolution_;
    bool enhance_prompt_{false};
    bool generate_audio_{true};
    std::int64_t seed_{-1};
    std::vector<part_t> parts_;

    explicit request_t(const doodle::seedance2::video_request_t& in_req);

    friend void to_json(nlohmann::json& j, const request_t& in_req);
  };

  struct response_t {
    std::string id_;
    std::string status_;

    friend void from_json(const nlohmann::json& j, response_t& in) {
      in.id_     = j.value("id", std::string{});
      in.status_ = j.value("status", std::string{});
    }
  };

  struct generation_output_t {
    std::string video_url_;
    std::string url_expires_at_;
    std::int32_t duration_{};
    std::string aspect_ratio_;
    std::int32_t width_{};
    std::int32_t height_{};
    double media_duration_{0.0};

    friend void from_json(const nlohmann::json& j, generation_output_t& in) {
      in.video_url_      = j.value("videoUrl", std::string{});
      in.url_expires_at_ = j.value("urlExpiresAt", std::string{});
      in.duration_       = j.value("duration", std::int32_t{0});
      in.aspect_ratio_   = j.value("aspectRatio", std::string{});
      in.width_          = j.value("width", std::int32_t{0});
      in.height_         = j.value("height", std::int32_t{0});
      in.media_duration_ = j.value("mediaDuration", 0.0);
    }
  };

  struct generation_t {
    std::string id_;
    std::string status_;
    std::string error_code_;
    std::string error_message_;
    std::string created_at_;
    generation_output_t output_{};

    friend void from_json(const nlohmann::json& j, generation_t& in) {
      in.id_     = j.value("id", std::string{});
      in.status_ = j.value("status", std::string{});
      if (j.contains("error") && j.at("error").is_object()) {
        const auto& l_error = j.at("error");
        in.error_code_      = l_error.value("code", std::string{});
        in.error_message_   = l_error.value("message", std::string{});
      }
      if (j.contains("output") && j.at("output").is_object())
        in.output_     = j.at("output").get<sand_client::generation_output_t>();
      in.created_at_ = j.value("createdAt", std::string{});
    }
  };

  explicit sand_client() : ai_client_base(std::string{g_default_host}) {}

  std::shared_ptr<http_request_sender> sender_{};

  boost::asio::awaitable<run_task_result_t> submit_task(const ai_run& in_task) override;
  boost::asio::awaitable<run_task_result_t> query_task(const ai_run& in_task) override;
  boost::asio::awaitable<void> cancel_task(const std::string& in_task_id) override;
  boost::asio::awaitable<void> download_result(run_task_result_t& in_data) override;

  request_info_t collect_request_info(const nlohmann::json& in_request) const override;
  std::size_t default_consumed_tokens(const ai_run_type& in_task_type) const override;

 private:
  std::string infer_url() const override;
  std::chrono::seconds infer_timeout() const override;
  static ai_run_status parse_status(std::string_view in_status);
  boost::asio::awaitable<http_response_t> upload_asset(
      const FSys::path& in_path, const std::string& in_filename, const std::string& in_mime
  );
};

}  // namespace doodle::http
