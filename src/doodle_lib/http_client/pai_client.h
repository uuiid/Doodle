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

class DOODLELIB_API pai_client : public ai_client_base {
  constexpr static std::string_view g_default_host{"https://app-api.pixverseai.cn"};

 public:
  struct request_t {
    enum class mode {
      text_to_video,
      image_to_video,
    };

    mode mode_{mode::text_to_video};
    std::string model_;
    std::string prompt_;
    std::int32_t duration_{};
    std::string quality_;
    std::optional<std::int32_t> seed_;
    std::optional<std::string> aspect_ratio_;
    std::optional<std::int64_t> template_id_;
    std::vector<std::string> image_urls_;
    std::vector<std::int64_t> image_ids_;
    std::optional<bool> generate_audio_switch_;

    explicit request_t(const doodle::seedance2::video_request_t& in_req);

    friend void to_json(nlohmann::json& j, const request_t& in_req);
  };

  explicit pai_client() : ai_client_base(std::string{g_default_host}) {}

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
  static ai_run_status parse_status(const nlohmann::json& in_status);
  boost::asio::awaitable<http_response_t> upload_image(
      const FSys::path& in_path, const std::string& in_filename, const std::string& in_mime
  );
};

}  // namespace doodle::http
