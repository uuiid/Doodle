//
// Created by TD on 2021/12/27.
//

#include "image_to_move.h"

#include <doodle_core/exception/exception.h>
#include <doodle_core/metadata/episodes.h>
#include <doodle_core/metadata/image_size.h>
#include <doodle_core/metadata/shot.h>
#include <doodle_core/metadata/user.h>

#include <doodle_lib/core/core_set.h>

#include <opencv2/core.hpp>
#include <opencv2/core/mat.hpp>
#include <opencv2/core/types.hpp>
#include <opencv2/freetype.hpp>
#include <opencv2/opencv.hpp>
#include <spdlog/spdlog.h>
#include <utility>


namespace doodle {
namespace detail {
void from_json(const nlohmann::json& in_json, subtitle_info& out_obj) {
  const auto& l_text = in_json.at("text");
  if (l_text.is_string()) {
    out_obj.text_ = l_text.get<std::string>();
  } else if (l_text.is_array() && l_text.size() == 2 && l_text.at(0).is_number_integer() &&
             l_text.at(1).is_number_integer()) {
    out_obj.text_ = std::pair{l_text.at(0).get<std::int32_t>(), l_text.at(1).get<std::int32_t>()};
  } else {
    throw_exception(doodle_error{"subtitle.text 必须是字符串或 [start_frame, end_frame]"});
  }
  if (in_json.contains("position")) in_json.at("position").get_to(out_obj.position_);
}

void to_json(nlohmann::json& in_json, const subtitle_info& in_obj) {
  std::visit(
      [&in_json](const auto& in_text) {
        using text_type = std::decay_t<decltype(in_text)>;
        if constexpr (std::is_same_v<text_type, std::string>)
          in_json["text"] = in_text;
        else
          in_json["text"] = nlohmann::json::array({in_text.first, in_text.second});
      },
      in_obj.text_
  );
  in_json["position"] = in_obj.position_;
}

namespace {
// 计算baseline大小
void watermark_add_image(cv::Mat& in_image, const std::vector<::doodle::movie::image_watermark>& in_watermark) {
  auto l_string_s = in_watermark |
                    ranges::views::transform([](const ::doodle::movie::image_watermark& in) { return in.text_attr; }) |
                    ranges::to_vector;
  cv::Ptr<cv::freetype::FreeType2> const l_ft2{cv::freetype::createFreeType2()};
  l_ft2->loadFontData(std::string{doodle_config::font_default}, 0);

  std::int32_t l_fontHeight = 30;

  std::map<std::double_t, std::string> l_string_map{};
  std::map<std::double_t, std::int32_t> l_baseline_map{};
  for (auto&& l_watermark : in_watermark) {
    l_string_map[l_watermark.height_proportion_attr] += l_watermark.text_attr;
  }

  auto l_image                       = in_image;
  constexpr std::int32_t l_thickness = -1;
  for (auto&& [l_key, l_string] : l_string_map) {
    std::int32_t l_baseline = 0;

    auto textSize           = l_ft2->getTextSize(l_string, l_fontHeight, l_thickness, &l_baseline);
    if (l_thickness > 0) l_baseline += l_thickness;
    l_baseline_map[l_key] = l_baseline;
  }

  std::int32_t l_baseline_tmp = 0;
  for (auto&& l_watermark : in_watermark) {
    if (l_watermark.text_attr.empty()) continue;
    auto textSize = l_ft2->getTextSize(l_watermark.text_attr, l_fontHeight, l_thickness, &l_baseline_tmp);

    textSize.width += l_baseline_map[l_watermark.height_proportion_attr];
    textSize.height += l_baseline_map[l_watermark.height_proportion_attr];
    // center the text
    cv::Point textOrg(
        (in_image.cols) * l_watermark.width_proportion_attr, (in_image.rows) * l_watermark.height_proportion_attr
    );

    // draw the box
    cv::rectangle(
        l_image, textOrg + cv::Point(0, l_baseline_map[l_watermark.height_proportion_attr]),
        textOrg + cv::Point(textSize.width, -textSize.height), cv::Scalar(30, 31, 34, 75), -1
    );

    cv::addWeighted(l_image, 0.7, in_image, 0.3, 0, in_image);
    // then put the text itself
    l_ft2->putText(
        in_image, l_watermark.text_attr, textOrg, l_fontHeight,
        cv::Scalar{
            l_watermark.rgba_attr[0], l_watermark.rgba_attr[1], l_watermark.rgba_attr[2], l_watermark.rgba_attr[3]
        },
        l_thickness, cv::LineTypes::LINE_AA, true
    );
  }
}

auto create_gamma_LUT_table(const std::double_t& in_gamma) {
  cv::Mat lookupTable(1, 256, CV_8U);
  uchar* p = lookupTable.ptr();

  for (int i = 0; i < 256; ++i) p[i] = cv::saturate_cast<uchar>(std::pow(i / 255.0, in_gamma) * 255.0);
  return lookupTable;
}
}  // namespace

FSys::path create_out_path(
    const FSys::path& in_dir, const episodes& in_eps, const shot& in_shot, const std::string& in_project_short_string
) {
  FSys::path l_out = in_dir;

  /// \brief 这里我们检查 shot，episode 进行路径的组合
  if (!l_out.has_extension()) {
    if (in_project_short_string.empty())
      l_out /= fmt::format("EP{:03}_SC{:03}{}.mp4", in_eps.p_episodes, in_shot.p_shot, in_shot.p_shot_enum);
    else
      l_out /= fmt::format(
          "{}_EP{:03}_SC{:03}{}.mp4", in_project_short_string, in_eps.p_episodes, in_shot.p_shot, in_shot.p_shot_enum
      );
  } else
    l_out.extension().replace_extension(".mp4");

  if (exists(l_out.parent_path())) create_directories(l_out.parent_path());
  return l_out;
}
image_size get_image_size(const cv::Mat& in_cv) { return image_size{in_cv.cols, in_cv.rows}; }
image_size get_image_size(const FSys::path& in_path) { return get_image_size(cv::imread(in_path.generic_string())); }
void create_move(
    const FSys::path& in_out_path, logger_ptr in_logger, const std::vector<FSys::path>& in_path_list,
    const image_size& in_image_size, std::int32_t in_fps

) {
  /// \brief 这里排序组件
  auto l_vector = movie::image_attr::make_default_attr(in_path_list);
  std::sort(l_vector.begin(), l_vector.end());
  in_logger->info("开始创建视频 {}", in_out_path);
  in_logger->info("获得图片路径 {}", l_vector.front().path_attr.parent_path());

  if (FSys::exists(in_out_path)) {
    FSys::remove(in_out_path);
  }
  auto l_size = in_image_size;
  if (l_size.width <= 0 || l_size.height <= 0) {
    cv::Mat l_image = cv::imread(l_vector.front().path_attr.generic_string());
    if (l_image.empty())
      throw_exception(doodle_error{fmt::format("{} 图片读取失败 无法获取图片尺寸", l_vector.front().path_attr)});
    SPDLOG_LOGGER_INFO(in_logger, "未指定输出尺寸，使用第一张图片尺寸 {}x{}", l_image.cols, l_image.rows);
    l_size = get_image_size(l_image);
  }
  const cv::Size k_size{l_size.width, l_size.height};
  // 帧率必须与序列的 display rate 一致，否则同一段动画的时长会被拉长/压缩
  // （帧数是 UE 定的，这里只负责按正确速度把它们串起来）。
  if (in_fps <= 0) in_fps = 25;
  auto video = cv::VideoWriter{
      in_out_path.generic_string(), cv::VideoWriter::fourcc('a', 'v', 'c', '1'), static_cast<double>(in_fps), k_size
  };
  video.set(cv::VIDEOWRITER_PROP_QUALITY, 100);
  auto k_image           = cv::Mat{};
  const auto& k_size_len = l_vector.size();
  auto l_gamma           = create_gamma_LUT_table(l_vector.empty() ? 1.0 : l_vector.front().gamma_t);
  for (auto& l_image : l_vector) {
    in_logger->info("开始读取图片 {}", l_image.path_attr);

    if (l_image.path_attr.extension() == ".exr") {
      k_image = cv::imread(l_image.path_attr.generic_string(), cv::IMREAD_UNCHANGED);
      cv::normalize(k_image, k_image, 0, 255, cv::NORM_MINMAX, CV_8U);
      if (k_image.channels() == 4) cv::cvtColor(k_image, k_image, cv::COLOR_BGRA2BGR);
    } else {
      k_image = cv::imread(l_image.path_attr.generic_string());
    }
    if (k_image.empty()) {
      SPDLOG_LOGGER_ERROR(in_logger, "{} 图片读取失败 跳过", l_image.path_attr);
      continue;
    }
    // if (k_image.cols != k_size.width || k_image.rows != k_size.height) cv::resize(k_image, k_image, k_size);

    if (l_image.gamma_t) {
      cv::LUT(k_image, l_gamma, k_image);
    }
    // watermark_add_image(k_image, l_image.watermarks_attr);
    in_logger->info("开始写入图片 {}", l_image.path_attr);
    in_logger->info("progress 1/{}", k_size_len + k_size_len / 10);
    video << k_image;
  }

  in_logger->info("成功完成任务");
}

void image_to_move::create_out_path(
    const FSys::path& in_dir, const episodes& in_eps, const shot& in_shot, const std::string& in_project_short_string
) {
  FSys::path l_out = in_dir;

  /// \brief 这里我们检查 shot，episode 进行路径的组合
  if (!l_out.has_extension()) {
    if (in_project_short_string.empty())
      l_out /= fmt::format("EP{:03}_SC{:03}{}.mp4", in_eps.p_episodes, in_shot.p_shot, in_shot.p_shot_enum);
    else
      l_out /= fmt::format(
          "{}_EP{:03}_SC{:03}{}.mp4", in_project_short_string, in_eps.p_episodes, in_shot.p_shot, in_shot.p_shot_enum
      );
  } else
    l_out.extension().replace_extension(".mp4");

  if (exists(l_out.parent_path())) create_directories(l_out.parent_path());
  out_path_ = l_out;
}

boost::asio::awaitable<void> image_to_move::run() {
  auto l_vector = movie::image_attr::make_default_attr(vector_);
  std::sort(l_vector.begin(), l_vector.end());
  logger_ptr_->info("开始创建视频 {}", out_path_);
  logger_ptr_->info("获得图片路径 {}", l_vector.front().path_attr.parent_path());

  if (FSys::exists(out_path_)) {
    FSys::remove(out_path_);
  }
  auto l_size = image_size_;
  if (l_size.width <= 0 || l_size.height <= 0) {
    cv::Mat l_image = cv::imread(l_vector.front().path_attr.generic_string());
    if (l_image.empty())
      throw_exception(doodle_error{fmt::format("{} 图片读取失败 无法获取图片尺寸", l_vector.front().path_attr)});
    SPDLOG_LOGGER_INFO(logger_ptr_, "未指定输出尺寸，使用第一张图片尺寸 {}x{}", l_image.cols, l_image.rows);
    l_size = get_image_size(l_image);
  }
  const cv::Size k_size{l_size.width, l_size.height};
  auto video = cv::VideoWriter{
      out_path_.generic_string(), cv::VideoWriter::fourcc('a', 'v', 'c', '1'), 25.0, k_size
  };
  video.set(cv::VIDEOWRITER_PROP_QUALITY, 100);
  auto k_image           = cv::Mat{};
  const auto& k_size_len = l_vector.size();
  auto l_gamma           = create_gamma_LUT_table(l_vector.empty() ? 1.0 : l_vector.front().gamma_t);

  cv::Ptr<cv::freetype::FreeType2> l_ft2{};
  std::int32_t l_font_height = 0;
  std::int32_t l_margin      = 0;
  std::int32_t l_outline     = 0;
  if (subtitle_) {
    l_ft2 = cv::freetype::createFreeType2();
    l_ft2->loadFontData(std::string{doodle_config::font_default}, 0);
    l_font_height = std::max(16, k_size.height / 20);
    l_margin      = std::max(12, k_size.height / 40);
    l_outline     = std::max(1, l_font_height / 18);
  }

  for (std::size_t l_frame = 0; l_frame < l_vector.size(); ++l_frame) {
    auto& l_image = l_vector[l_frame];
    logger_ptr_->info("开始读取图片 {}", l_image.path_attr);

    if (l_image.path_attr.extension() == ".exr") {
      k_image = cv::imread(l_image.path_attr.generic_string(), cv::IMREAD_UNCHANGED);
      cv::normalize(k_image, k_image, 0, 255, cv::NORM_MINMAX, CV_8U);
      if (k_image.channels() == 4) cv::cvtColor(k_image, k_image, cv::COLOR_BGRA2BGR);
    } else {
      k_image = cv::imread(l_image.path_attr.generic_string());
    }
    if (k_image.empty()) {
      SPDLOG_LOGGER_ERROR(logger_ptr_, "{} 图片读取失败 跳过", l_image.path_attr);
      continue;
    }
    if (l_image.gamma_t) {
      cv::LUT(k_image, l_gamma, k_image);
    }
    if (subtitle_) {
      std::string l_draw_text{};
      std::visit(
          [&l_draw_text, l_frame](const auto& in_text) {
            using text_type = std::decay_t<decltype(in_text)>;
            if constexpr (std::is_same_v<text_type, std::string>) {
              l_draw_text = in_text;
            } else {
              auto [l_start, l_end] = in_text;
              if (static_cast<std::int32_t>(l_frame) >= l_start && static_cast<std::int32_t>(l_frame) <= l_end) {
                const auto l_current_frame = static_cast<std::int32_t>(l_frame) - l_start;
                l_draw_text = fmt::format("{}/{}/{}", l_start, l_current_frame + l_start, l_end);
              }
            }
          },
          subtitle_->text_
      );
      if (!l_draw_text.empty()) {
        std::int32_t l_baseline{};
        auto l_text_size = l_ft2->getTextSize(l_draw_text, l_font_height, -1, &l_baseline);
        std::int32_t l_x{};
        switch (subtitle_->position_) {
          case subtitle_position::top_left:
          case subtitle_position::bottom_left:
            l_x = l_margin;
            break;
          case subtitle_position::top_center:
          case subtitle_position::bottom_center:
            l_x = (k_image.cols - l_text_size.width) / 2;
            break;
          case subtitle_position::top_right:
          case subtitle_position::bottom_right:
            l_x = k_image.cols - l_margin - l_text_size.width;
            break;
        }
        std::int32_t l_y{};
        switch (subtitle_->position_) {
          case subtitle_position::top_left:
          case subtitle_position::top_center:
          case subtitle_position::top_right:
            l_y = l_margin + l_text_size.height;
            break;
          case subtitle_position::bottom_left:
          case subtitle_position::bottom_center:
          case subtitle_position::bottom_right:
            l_y = k_image.rows - l_margin;
            break;
        }
        l_x = std::max(0, l_x);
        l_y = std::max(0, l_y);
        cv::Point l_org{l_x, l_y};
        l_ft2->putText(k_image, l_draw_text, l_org, l_font_height, cv::Scalar(0, 0, 0), l_outline, cv::LINE_AA, false);
        l_ft2->putText(k_image, l_draw_text, l_org, l_font_height, cv::Scalar(255, 255, 255), -1, cv::LINE_AA, false);
      }
    }
    logger_ptr_->info("开始写入图片 {}", l_image.path_attr);
    logger_ptr_->info("progress 1/{}", k_size_len + k_size_len / 10);
    video << k_image;
  }

  logger_ptr_->info("成功完成任务");
  co_return;
}

void image_to_move::set_image_attr_from_dir(const FSys::path& in_path) {
  std::vector<FSys::path> l_paths{};
  for (auto&& l_path_info : FSys::directory_iterator{in_path}) {
    auto l_ext = l_path_info.path().extension();
    if (l_ext == ".png" || l_ext == ".exr" || l_ext == ".jpg") l_paths.emplace_back(l_path_info.path());
  }
  if (l_paths.empty()) throw_exception(doodle_error{"路径下没有图片(格式必须是 .png, .jpg, .exr)"});
  set_image_attr(l_paths);
}
add_watermark_t::add_watermark_t(

    const std::string& in_watermark_text, const std::int32_t in_watermark_height,
    const std::pair<std::int32_t, std::int32_t>& in_watermark_size, const cv::Scalar& in_watermark_color,
    std::double_t in_opacity, const std::string& in_font_path
) {
  ft2_ = cv::freetype::createFreeType2();
  if (in_font_path.empty())
    ft2_->loadFontData(std::string{doodle_config::font_default}, 0);
  else
    ft2_->loadFontData(in_font_path, 0);

  text_size_        = ft2_->getTextSize(in_watermark_text, in_watermark_height, g_thickness, &baseline_);
  color_            = in_watermark_color;
  opacity_          = in_opacity;
  watermark_text_   = in_watermark_text;
  watermark_height_ = in_watermark_height;
  watermark_size_   = in_watermark_size;
}

cv::Mat add_watermark_t::add_watermark_to_image(const cv::Mat& in_mat) const {
  if (in_mat.empty()) throw_exception(doodle_error{"图片解码失败"});
  // 添加水印
  auto l_cv_old = in_mat.clone();
  /// 循环图片宽高, 添加水印
  for (std::int32_t y = 0; y < in_mat.rows; y += (text_size_.height + watermark_size_.first)) {
    for (std::int32_t x = 0; x < in_mat.cols; x += (text_size_.width + watermark_size_.second)) {
      cv::Point l_textOrg(x, y + text_size_.height);
      ft2_->putText(
          in_mat, watermark_text_, l_textOrg, watermark_height_, color_, g_thickness, cv::LineTypes::LINE_AA, true
      );
    }
  }
  /// 混合图片
  cv::addWeighted(in_mat, opacity_, l_cv_old, 1 - opacity_, 0, in_mat);
  return in_mat;
}
void add_watermark_t::operator()(
    FSys::path const& in_image_path, FSys::path const& in_out_path, const cv::Size& in_size
) const {
  if (!exists(in_image_path))
    throw_exception(
        http_request_error{
            boost::beast::http::status::bad_request, fmt::format("图片文件不存在: {}", in_image_path.generic_string())
        }
    );
  auto l_image = cv::imread(in_image_path.generic_string(), cv::IMREAD_UNCHANGED);
  DOODLE_CHICK(!l_image.empty(), "图片解码失败 {}", in_image_path.generic_string());

  auto l_old_size = l_image.size();
  // 计算像素 等比缩放
  auto l_aspect_ratio =
      boost::numeric_cast<std::double_t>(l_image.cols) / boost::numeric_cast<std::double_t>(l_image.rows);
  cv::Size l_size = l_image.size();
  if (in_size.width != 0) {
    l_size.width = in_size.width;
    l_size.height =
        boost::numeric_cast<std::int32_t>(boost::numeric_cast<std::double_t>(in_size.width) / l_aspect_ratio);
  } else if (in_size.height != 0) {
    l_size.width =
        boost::numeric_cast<std::int32_t>(boost::numeric_cast<std::double_t>(in_size.height) * l_aspect_ratio);
    l_size.height = in_size.height;
  }

  if (l_size != l_image.size()) {
    cv::resize(l_image, l_image, l_size);
  }
  auto l_out = add_watermark_to_image(l_image);
  // 重新缩放回去
  if (l_old_size != l_out.size()) cv::resize(l_out, l_out, l_old_size);
  if (auto l_p = in_out_path.parent_path(); !exists(l_p)) create_directories(l_p);
  cv::imwrite(in_out_path.generic_string(), l_out);
}
cv::Mat add_watermark_t::operator()(const cv::Mat& in_image, const cv::Size& in_size) const {
  if (in_image.empty()) throw_exception(doodle_error{"图片解码失败"});

  auto l_image    = in_image.clone();
  auto l_old_size = l_image.size();
  // 计算像素 等比缩放
  auto l_aspect_ratio =
      boost::numeric_cast<std::double_t>(l_image.cols) / boost::numeric_cast<std::double_t>(l_image.rows);
  cv::Size l_size = l_image.size();
  if (in_size.width != 0) {
    l_size.width = in_size.width;
    l_size.height =
        boost::numeric_cast<std::int32_t>(boost::numeric_cast<std::double_t>(in_size.width) / l_aspect_ratio);
  } else if (in_size.height != 0) {
    l_size.width =
        boost::numeric_cast<std::int32_t>(boost::numeric_cast<std::double_t>(in_size.height) * l_aspect_ratio);
    l_size.height = in_size.height;
  }

  if (l_size != l_image.size()) {
    cv::resize(l_image, l_image, l_size);
  }
  auto l_out = add_watermark_to_image(l_image);
  // 重新缩放回去
  if (l_old_size != l_out.size()) cv::resize(l_out, l_out, l_old_size);
  return l_out;
}
}  // namespace detail
}  // namespace doodle