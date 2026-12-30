#pragma once

#include <doodle_core/metadata/seedance2/ai_run.h>
#include <doodle_core/metadata/seedance2/video_request.h>

#include "ai_client_base.h"
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace doodle::http {

class DOODLELIB_API kling_client : public ai_client_base {
  constexpr static std::string_view g_default_host{"https://api-beijing.klingai.com"};

 public:
  struct settings_t {
    std::optional<std::string> resolution_;
    std::optional<std::string> aspect_ratio_;
    std::optional<std::int32_t> duration_;

    friend void to_json(nlohmann::json& j, const settings_t& in_settings);
  };

  struct options_t {
    std::optional<bool> watermark_enabled_;

    friend void to_json(nlohmann::json& j, const options_t& in_options);
  };

  struct content_t {
    enum class type {
      prompt,
      first_frame,
      last_frame,
      refer_image,
    };
    type type_{type::prompt};
    std::string text_;
    std::string url_;
    std::string id_;

    friend void to_json(nlohmann::json& j, const content_t& in_content);
  };

  struct request_t {
    enum class mode {
      text_to_video,
      image_to_video,
      draft_to_video,
    };
    mode mode_{mode::text_to_video};
    std::string model_;
    std::string prompt_;
    std::vector<content_t> contents_;
    std::string draft_id_;
    settings_t settings_;
    options_t options_;

    explicit request_t(const doodle::seedance2::video_request_t& in_req);

    friend void to_json(nlohmann::json& j, const request_t& in_req);
  };

  explicit kling_client() : ai_client_base(std::string{g_default_host}) {}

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
};

}  // namespace doodle::http
