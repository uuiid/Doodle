//
// Created by TD on 2023/12/21.
//

#pragma once

#include <doodle_core/metadata/image_size.h>

#include <doodle_lib/core/asyn_task.h>
#include <doodle_lib/doodle_lib_fwd.h>

namespace doodle::detail {

void connect_video(
    const FSys::path &in_out_path, logger_ptr in_msg, const std::vector<FSys::path> &in_vector,
    const image_size &in_size, const uuid &in_task_info_id = uuid{}, const progress_data_ptr &in_progress_data = nullptr
);

class DOODLELIB_API connect_video_t : public async_task {
 public:
  FSys::path out_path_;
  std::vector<FSys::path> file_list_{};
  image_size image_size_;
  uuid task_info_id_;
  boost::asio::awaitable<void> run() override;

  friend void from_json(const nlohmann::json &nlohmann_json_j, connect_video_t &nlohmann_json_t) {
    nlohmann_json_j["out_path"].get_to(nlohmann_json_t.out_path_);
    nlohmann_json_j["paths"].get_to(nlohmann_json_t.file_list_);
    nlohmann_json_j["image_size"].get_to(nlohmann_json_t.image_size_);
  }

  friend void to_json(nlohmann::json &nlohmann_json_j, const connect_video_t &nlohmann_json_t) {
    nlohmann_json_j["out_path"]   = nlohmann_json_t.out_path_;
    nlohmann_json_j["paths"]      = nlohmann_json_t.file_list_;
    nlohmann_json_j["image_size"] = nlohmann_json_t.image_size_;
  }
};
}  // namespace doodle::detail
