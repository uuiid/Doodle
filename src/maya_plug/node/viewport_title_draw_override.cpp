#include "viewport_title_draw_override.h"

#include <maya_plug/data/maya_conv_str.h>
#include <maya_plug/node/viewport_title_node.h>

#include <array>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fmt/format.h>
#include <maya/MAnimControl.h>
#include <maya/MFileIO.h>
#include <maya/MFnDagNode.h>
#include <maya/MFnDependencyNode.h>
#include <maya/MFrameContext.h>
#include <maya/MPlug.h>
#include <maya/MTime.h>
#include <string>

namespace doodle::maya_plug {
namespace {
constexpr unsigned int k_font_size{20};
constexpr double k_margin{24.0};

struct viewport_title_data_t : MUserData {
  std::string title{};
  std::string producer{};
  std::string camera_name{};
  std::string frame{};
  std::string focal{};
  std::string date{};
};

struct focal_length_info_t {
  double value_{0.0};
  std::string camera_name_{"未知"};
};

std::string current_scene_file_name() {
  auto l_file = conv::to_s(MFileIO::currentFile());
  if (l_file.empty()) {
    return "untitled";
  }
  const auto l_pos = l_file.find_last_of("/\\");
  if (l_pos != std::string::npos) {
    l_file.erase(0, l_pos + 1);
  }
  return l_file;
}

std::string format_frame(const MTime& in_time) { return fmt::format("{:.0f}", in_time.as(MTime::uiUnit())); }

std::string current_frame_rate() {
  switch (MTime::uiUnit()) {
    case MTime::k15FPS:
      return "15";
    case MTime::k24FPS:
      return "24";
    case MTime::k25FPS:
      return "25";
    case MTime::k30FPS:
      return "30";
    case MTime::k48FPS:
      return "48";
    case MTime::k50FPS:
      return "50";
    case MTime::k60FPS:
      return "60";
    case MTime::k2FPS:
      return "2";
    case MTime::k3FPS:
      return "3";
    case MTime::k4FPS:
      return "4";
    case MTime::k5FPS:
      return "5";
    case MTime::k6FPS:
      return "6";
    case MTime::k8FPS:
      return "8";
    case MTime::k10FPS:
      return "10";
    case MTime::k12FPS:
      return "12";
    case MTime::k16FPS:
      return "16";
    case MTime::k20FPS:
      return "20";
    case MTime::k40FPS:
      return "40";
    case MTime::k75FPS:
      return "75";
    case MTime::k80FPS:
      return "80";
    case MTime::k100FPS:
      return "100";
    case MTime::k120FPS:
      return "120";
    case MTime::k125FPS:
      return "125";
    case MTime::k150FPS:
      return "150";
    case MTime::k200FPS:
      return "200";
    case MTime::k240FPS:
      return "240";
    case MTime::k250FPS:
      return "250";
    case MTime::k300FPS:
      return "300";
    case MTime::k375FPS:
      return "375";
    case MTime::k400FPS:
      return "400";
    case MTime::k500FPS:
      return "500";
    case MTime::k600FPS:
      return "600";
    case MTime::k750FPS:
      return "750";
    case MTime::k1200FPS:
      return "1200";
    case MTime::k1500FPS:
      return "1500";
    case MTime::k2000FPS:
      return "2000";
    case MTime::k3000FPS:
      return "3000";
    case MTime::k6000FPS:
      return "6000";
    case MTime::k23_976FPS:
      return "23.976";
    case MTime::k29_97FPS:
      return "29.97";
    case MTime::k29_97DF:
      return "29.97";
    case MTime::k47_952FPS:
      return "47.952";
    case MTime::k59_94FPS:
      return "59.94";
    case MTime::k44100FPS:
      return "44100";
    case MTime::k48000FPS:
      return "48000";
#if MAYA_APP_VERSION >= 2019
    case MTime::k90FPS:
      return "90";
#endif
#if MAYA_APP_VERSION >= 2024
    case MTime::k119_88FPS:
      return "119.88";
#endif
    default:
      return "未知";
  }
}

std::string format_focal_length(double in_value) {
  if (std::abs(in_value) < 1e-9) {
    return "未知";
  }
  return fmt::format("{:g}", in_value);
}

std::string current_date() {
  const std::time_t l_time = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm l_tm{};
  localtime_s(&l_tm, &l_time);
  return fmt::format("{:04d}/{:02d}/{:02d}", l_tm.tm_year + 1900, l_tm.tm_mon + 1, l_tm.tm_mday);
}

std::string read_string_attribute(const MFnDependencyNode& in_node, const MObject& in_attr) {
  MStatus l_status{};
  const MPlug l_plug = in_node.findPlug(in_attr, true, &l_status);
  if (!l_status) {
    return {};
  }
  const MString l_value = l_plug.asString(&l_status);
  if (!l_status) {
    return {};
  }
  return conv::to_s(l_value);
}

focal_length_info_t read_focal_length(const MFnDependencyNode& in_node) {
  focal_length_info_t l_result{};
  MStatus l_status{};
  const MPlug l_plug = in_node.findPlug(viewport_title_node::camera_focal_length, true, &l_status);
  if (!l_status) {
    return l_result;
  }
  const double l_value = l_plug.asDouble(&l_status);
  if (l_status) {
    l_result.value_ = l_value;
  }
  const MPlug l_source = l_plug.source(&l_status);
  if (!l_status || l_source.isNull()) {
    return l_result;
  }
  const MObject l_source_node = l_source.node(&l_status);
  if (!l_status || l_source_node.isNull()) {
    return l_result;
  }
  MFnDagNode l_source_dag{l_source_node, &l_status};
  if (!l_status) {
    return l_result;
  }
  const MObject l_parent_node = l_source_dag.parent(0, &l_status);
  if (!l_status || l_parent_node.isNull()) {
    return l_result;
  }
  MFnDependencyNode l_source_fn{l_parent_node, &l_status};
  if (!l_status) {
    return l_result;
  }
  const MString l_name = l_source_fn.name(&l_status);
  if (l_status && l_name.length() > 0) {
    l_result.camera_name_ = conv::to_s(l_name);
  }
  return l_result;
}
}  // namespace

viewport_title_draw_override::viewport_title_draw_override(const MObject& in_obj)
    : MPxDrawOverride(in_obj, nullptr, true) {}

viewport_title_draw_override::~viewport_title_draw_override() = default;

MHWRender::MPxDrawOverride* viewport_title_draw_override::Creator(const MObject& in_obj) {
  return new viewport_title_draw_override{in_obj};
}

MHWRender::DrawAPI viewport_title_draw_override::supportedDrawAPIs() const { return MHWRender::kAllDevices; }

bool viewport_title_draw_override::isBounded(const MDagPath&, const MDagPath&) const { return false; }

bool viewport_title_draw_override::hasUIDrawables() const { return true; }

MUserData* viewport_title_draw_override::prepareForDraw(
    const MDagPath& in_obj_path, const MDagPath&, const MHWRender::MFrameContext&, MUserData*
) {
  auto* l_data = new viewport_title_data_t{};
  MStatus l_status{};
  MFnDependencyNode l_fn_node{in_obj_path.node(), &l_status};
  std::string l_file_name{};
  std::string l_producer{};
  focal_length_info_t l_focal{};
  if (l_status) {
    l_file_name = read_string_attribute(l_fn_node, viewport_title_node::file_name_override);
    l_producer  = read_string_attribute(l_fn_node, viewport_title_node::producer);
    l_focal     = read_focal_length(l_fn_node);
  }
  if (l_file_name.empty()) {
    l_file_name = current_scene_file_name();
  }
  if (l_producer.empty()) {
    l_producer = "未知";
  }
  l_data->title       = fmt::format("文件名: {}", l_file_name);
  l_data->producer    = fmt::format("制作人: {}", l_producer);
  l_data->camera_name = fmt::format("相机名称: {}", l_focal.camera_name_);
  l_data->frame       = fmt::format(
      "帧: {} - {}   当前: {}   帧速率: {}", format_frame(MAnimControl::minTime()),
      format_frame(MAnimControl::maxTime()), format_frame(MAnimControl::currentTime()), current_frame_rate()
  );
  l_data->focal = fmt::format("焦距: {}", format_focal_length(l_focal.value_));
  l_data->date  = fmt::format("日期: {}", current_date());
  return l_data;
}

void viewport_title_draw_override::addUIDrawables(
    const MDagPath&, MHWRender::MUIDrawManager& in_draw_manager, const MHWRender::MFrameContext& in_frame_context,
    const MUserData* in_data
) {
  const auto* l_data = dynamic_cast<const viewport_title_data_t*>(in_data);
  if (l_data == nullptr) {
    return;
  }
  int l_origin_x{};
  int l_origin_y{};
  int l_width{};
  int l_height{};
  if (!in_frame_context.getViewportDimensions(l_origin_x, l_origin_y, l_width, l_height)) {
    return;
  }
  if (l_width <= 0 || l_height <= 0) {
    return;
  }

  const double l_left_x   = k_margin;
  const double l_center_x = static_cast<double>(l_width) / 2.0;
  const double l_right_x  = static_cast<double>(l_width) - k_margin;
  const double l_top_y    = static_cast<double>(l_height) - k_margin - static_cast<double>(k_font_size);
  const double l_bottom_y = k_margin;
  in_draw_manager.beginDrawable(MHWRender::MUIDrawManager::kNonSelectable);
  in_draw_manager.setColor(MColor{1.0f, 1.0f, 1.0f, 1.0f});
  in_draw_manager.setFontName(conv::to_ms("Microsoft YaHei"));
  in_draw_manager.setFontSize(k_font_size);
  const auto l_draw_text = [&in_draw_manager](
                               const std::string& in_text, double in_x, double in_y,
                               MHWRender::MUIDrawManager::TextAlignment in_alignment
                           ) {
    in_draw_manager.text2d(MPoint{in_x, in_y, 0.0}, conv::to_ms(in_text), in_alignment);
  };
  l_draw_text(l_data->title, l_left_x, l_top_y, MHWRender::MUIDrawManager::kLeft);
  l_draw_text(l_data->producer, l_center_x, l_top_y, MHWRender::MUIDrawManager::kCenter);
  l_draw_text(l_data->camera_name, l_right_x, l_top_y, MHWRender::MUIDrawManager::kRight);
  l_draw_text(l_data->focal, l_left_x, l_bottom_y, MHWRender::MUIDrawManager::kLeft);
  l_draw_text(l_data->frame, l_center_x, l_bottom_y, MHWRender::MUIDrawManager::kCenter);
  l_draw_text(l_data->date, l_right_x, l_bottom_y, MHWRender::MUIDrawManager::kRight);
  in_draw_manager.endDrawable();
}
}  // namespace doodle::maya_plug
