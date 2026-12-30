#pragma once

#include <doodle_core/metadata/seedance2/image_request.h>
#include <doodle_core/metadata/seedance2/ai_run.h>

#include "ai_client_base.h"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace doodle::http {

class DOODLELIB_API apipy_image_client : public ai_client_base {
  constexpr static std::string_view g_default_host{"https://api.apiyi.com"};

 public:
  struct edits_form_t {
    std::string boundary_;
    std::string body_;

    [[nodiscard]] std::string content_type() const { return "multipart/form-data; boundary=" + boundary_; }
  };

  struct edit_reference_t {
    std::string url_;
    std::string filename_;
    std::string mime_;
    std::string bytes_;
  };

  struct output_t {
    std::string url_;
    std::string b64_json_;
  };

  struct response_t {
    std::vector<output_t> outputs_;
    std::int64_t input_tokens_{0};
    std::int64_t output_tokens_{0};
    std::int64_t total_tokens_{0};

    [[nodiscard]] ai_run_status get_status(int in_status_code) const;
  };

  explicit apipy_image_client() : ai_client_base(std::string{g_default_host}) { sender_ = make_sender(); }

  std::shared_ptr<http_request_sender> sender_{};

  struct request_t {
    std::string model_;
    std::string prompt_;
    std::string size_;
    std::string quality_;
    std::vector<edit_reference_t> image_bytes_;

    explicit request_t(const doodle::seedance2::transfer_station_request_t& in_req)
        : model_(in_req.model_),
          prompt_(in_req.prompt_),
          size_(in_req.image_size_.empty() ? in_req.aspect_ratio_ : in_req.image_size_),
          quality_(in_req.quality_) {}

    [[nodiscard]] edits_form_t to_multipart() const;
  };

  friend void to_json(nlohmann::json& j, const request_t& req);

  boost::asio::awaitable<run_task_result_t> submit_task(const ai_run& in_task) override;
  boost::asio::awaitable<run_task_result_t> run_task(const ai_run& in_task) override;
  boost::asio::awaitable<run_task_result_t> query_task(const ai_run& in_task) override;
  boost::asio::awaitable<void> cancel_task(const std::string& in_task_id) override;
  boost::asio::awaitable<void> download_result(run_task_result_t& in_data) override;

  request_info_t collect_request_info(const nlohmann::json& in_request) const override;
  std::size_t default_consumed_tokens(const ai_run_type& in_task_type) const override;

  [[nodiscard]] static response_t parse_response(const nlohmann::json& in_body);

  [[nodiscard]] static nlohmann::json strip_b64_payload(nlohmann::json in_body);

  static FSys::path parse_site_image_id(std::string_view in_url);

  static std::string mime_of_image(const std::string& in_ext);

 private:
  std::string infer_url() const override;
  std::chrono::seconds infer_timeout() const override;
  FSys::path write_b64_to_cache(std::string_view in_b64, std::string_view in_ext) const;

  apipy_image_client::edit_reference_t load_reference_image(std::string_view in_url);

};

}  // namespace doodle::http
