//
// Created by TD on 2021/12/27.
//
#pragma once

#include <doodle_core/lib_warp/json_warp.h>
#include <doodle_core/metadata/image_size.h>
#include <doodle_core/metadata/move_create.h>

#include <doodle_lib/core/asyn_task.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include <cstdint>
#include <filesystem>
#include <opencv2/core/mat.hpp>
#include <opencv2/core/types.hpp>
#include <opencv2/freetype.hpp>
#include <optional>
#include <string>
#include <utility>
#include <variant>
namespace doodle {
namespace detail {
FSys::path create_out_path(
    const FSys::path& in_dir, const episodes& in_eps, const shot& in_shot,
    const std::string& in_project_short_string = {}
);
DOODLELIB_API void create_move(
    const FSys::path& in_out_path, logger_ptr in_msg, const std::vector<FSys::path>& in_path_list,
    const image_size& in_image_size = image_size{}, std::int32_t in_fps = 25
);
image_size get_image_size(const FSys::path& in_path);

class DOODLELIB_API add_watermark_t {
  cv::Ptr<cv::freetype::FreeType2> ft2_;
  static constexpr std::int32_t g_thickness = -1;
  std::int32_t baseline_                    = 0;
  cv::Size text_size_{0, 0};
  cv::Scalar color_{255, 255, 255};
  std::double_t opacity_{0.5};
  std::string watermark_text_;
  std::int32_t watermark_height_{150};
  // 水印间距
  std::pair<std::int32_t, std::int32_t> watermark_size_{120, 210};
  cv::Mat add_watermark_to_image(const cv::Mat& in_mat) const;

 public:
  explicit add_watermark_t(
      const std::string& in_watermark_text, const std::int32_t in_watermark_height = 150,
      const std::pair<std::int32_t, std::int32_t>& in_watermark_size = {120, 210},
      const cv::Scalar& in_watermark_color = {255, 255, 255}, std::double_t in_opacity = 0.5,
      const std::string& in_font_path = {}
  );
  /**
   * @brief 给图片添加水印
   * @param in_image_path 输入图片路径
   * @param in_out_path 输出图片路径
   * @param in_size 重新缩放大小后添加水印, 保持水印比例
   */
  void operator()(
      const FSys::path& in_image_path, const FSys::path& in_out_path, const cv::Size& in_size = {0, 0}
  ) const;
  cv::Mat operator()(const cv::Mat& in_image, const cv::Size& in_size = {0, 0}) const;
};

enum class subtitle_position {
  top_left,
  top_center,
  top_right,
  bottom_left,
  bottom_center,
  bottom_right,
};

DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    subtitle_position, {
                           {subtitle_position::top_left, "top_left"},
                           {subtitle_position::top_center, "top_center"},
                           {subtitle_position::top_right, "top_right"},
                           {subtitle_position::bottom_left, "bottom_left"},
                           {subtitle_position::bottom_center, "bottom_center"},
                           {subtitle_position::bottom_right, "bottom_right"},
                       }
)

struct subtitle_info {
  std::variant<std::string, std::pair<std::int32_t, std::int32_t>> text_{};
  subtitle_position position_{subtitle_position::bottom_center};

  friend void from_json(const nlohmann::json& in_json, subtitle_info& out_obj);
  friend void to_json(nlohmann::json& in_json, const subtitle_info& out_obj);
};

class image_to_move : public async_task {
 public:
  FSys::path path_;
  FSys::path out_path_;
  image_size image_size_;
  shot shot_;
  episodes eps_;
  std::string user_name_;
  std::optional<subtitle_info> subtitle_{};

  // set image attr
  void set_image_attr(const std::vector<FSys::path>& in_vector) { vector_ = in_vector; }
  // 从目录总设置默认的 image attr
  void set_image_attr_from_dir(const FSys::path& in_path);

  void create_out_path(
      const FSys::path& in_dir, const episodes& in_eps, const shot& in_shot,
      const std::string& in_project_short_string = {}
  );

  boost::asio::awaitable<void> run() override;

  friend void from_json(const nlohmann::json& nlohmann_json_j, image_to_move& nlohmann_json_t) {
    nlohmann_json_j["path"].get_to(nlohmann_json_t.path_);
    nlohmann_json_j["out_path"].get_to(nlohmann_json_t.out_path_);
    nlohmann_json_j["image_size"].get_to(nlohmann_json_t.image_size_);
    nlohmann_json_j["shot"].get_to(nlohmann_json_t.shot_);
    nlohmann_json_j["episodes"].get_to(nlohmann_json_t.eps_);
    nlohmann_json_j["user_name"].get_to(nlohmann_json_t.user_name_);
    if (nlohmann_json_j.contains("subtitle"))
      nlohmann_json_j.at("subtitle").get_to(nlohmann_json_t.subtitle_.emplace());

    nlohmann_json_t.set_image_attr_from_dir(nlohmann_json_t.path_);
  }

  friend void to_json(nlohmann::json& nlohmann_json_j, const image_to_move& nlohmann_json_t) {
    nlohmann_json_j["path"]       = nlohmann_json_t.path_;
    nlohmann_json_j["out_path"]   = nlohmann_json_t.out_path_;
    nlohmann_json_j["image_size"] = nlohmann_json_t.image_size_;
    nlohmann_json_j["shot"]       = nlohmann_json_t.shot_;
    nlohmann_json_j["episodes"]   = nlohmann_json_t.eps_;
    nlohmann_json_j["user_name"]  = nlohmann_json_t.user_name_;
    if (nlohmann_json_t.subtitle_) nlohmann_json_j["subtitle"] = *nlohmann_json_t.subtitle_;
  }

 private:
  std::vector<FSys::path> vector_;
};

}  // namespace detail
}  // namespace doodle