//
// Created by TD on 2026-11-6.
//

#include "capture_session.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/file_sys.h>

#include <boost/exception/diagnostic_information.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <set>
#include <spdlog/spdlog.h>
#include <string>
#include <string_view>
#include <utility>

namespace doodle::face_capture {

namespace {

FSys::path meta_path_of(const FSys::path& in_session_dir) {
  return in_session_dir / std::string{k_recording_meta_file_name};
}

std::optional<std::size_t> name_index_of(std::string_view in_name) {
  auto const l_prefix_len = k_recording_name_prefix.size() + 1;
  if (in_name.size() <= l_prefix_len) return std::nullopt;
  if (in_name.substr(0, k_recording_name_prefix.size()) != k_recording_name_prefix) return std::nullopt;
  if (in_name[k_recording_name_prefix.size()] != '_') return std::nullopt;

  auto const l_digits = in_name.substr(l_prefix_len);
  if (!std::ranges::all_of(l_digits, [](char in_ch) { return std::isdigit(static_cast<unsigned char>(in_ch)) != 0; }))
    return std::nullopt;

  std::size_t l_index = 0;
  auto const l_result = std::from_chars(l_digits.data(), l_digits.data() + l_digits.size(), l_index);
  if (l_result.ec != std::errc{} || l_result.ptr != l_digits.data() + l_digits.size()) return std::nullopt;
  return l_index;
}

std::set<std::string> used_names_of(const FSys::path& in_root) {
  std::set<std::string> l_used{};
  if (!FSys::exists(in_root)) return l_used;
  for (const auto& l_entry : FSys::directory_iterator{in_root}) {
    if (!l_entry.is_directory()) continue;
    auto l_meta = read_recording_meta(l_entry.path());
    if (!l_meta.name_.empty()) l_used.emplace(std::move(l_meta.name_));
  }
  return l_used;
}

}  // namespace

FSys::path capture_session::default_root() {
  return core_set::get_set().get_cache_root(FSys::path{"face_capture"} / "sessions");
}

FSys::path session_dir_of(const boost::uuids::uuid& in_session_id) {
  return capture_session::default_root() / fmt::format("{}", in_session_id);
}

bool has_video(const FSys::path& in_session_dir) {
  return FSys::exists(in_session_dir / std::string{k_take_mp4_file_name}) ||
         FSys::exists(in_session_dir / std::string{k_take_webm_file_name});
}

FSys::path resolve_video(const FSys::path& in_session_dir) {
  for (const auto& l_name : {k_take_mp4_file_name, k_take_webm_file_name}) {
    auto l_path = in_session_dir / std::string{l_name};
    if (FSys::exists(l_path)) return l_path;
  }
  return {};
}

std::string next_recording_name(const FSys::path& in_root) {
  std::size_t l_max_index = 0;
  for (const auto& l_name : used_names_of(in_root)) {
    auto l_index = name_index_of(l_name);
    if (l_index.has_value()) l_max_index = std::max(l_max_index, *l_index);
  }
  return fmt::format("{}_{}", k_recording_name_prefix, l_max_index + 1);
}

recording_meta read_recording_meta(const FSys::path& in_session_dir) {
  auto l_path = meta_path_of(in_session_dir);
  if (!FSys::exists(l_path)) return {};

  try {
    auto const l_json = nlohmann::json::parse(FSys::ifstream{l_path});
    return l_json.get<recording_meta>();
  } catch (...) {
    SPDLOG_ERROR(
        "读取会话元数据失败 {}: {}", l_path.generic_string(), boost::current_exception_diagnostic_information()
    );
    return {};
  }
}

void write_recording_meta(const FSys::path& in_session_dir, const recording_meta& in_meta) {
  FSys::create_directories(in_session_dir);
  auto l_path = meta_path_of(in_session_dir);
  FSys::ofstream l_out{l_path, std::ifstream::binary};
  nlohmann::json l_json = in_meta;
  l_out << l_json.dump();
  DOODLE_CHICK(l_out.good(), "写出会话元数据 {} 失败", l_path.generic_string());
}

void write_recording_transcode(const FSys::path& in_session_dir, const std::string& in_status, std::int32_t in_frames) {
  auto l_meta              = read_recording_meta(in_session_dir);
  l_meta.transcode_status_ = in_status;
  l_meta.transcode_frames_ = in_frames;
  l_meta.curves_           = curves_relative_path();
  write_recording_meta(in_session_dir, l_meta);
}

void from_json(const nlohmann::json& in_json, recording_meta& out_obj) {
  if (!in_json.is_object()) return;
  if (in_json.contains("name") && in_json.at("name").is_string()) in_json.at("name").get_to(out_obj.name_);
  if (in_json.contains("created_at") && in_json.at("created_at").is_string())
    in_json.at("created_at").get_to(out_obj.created_at_);
  if (!in_json.contains("transcode") || !in_json.at("transcode").is_object()) return;

  auto const& l_transcode = in_json.at("transcode");
  if (l_transcode.contains("status") && l_transcode.at("status").is_string())
    l_transcode.at("status").get_to(out_obj.transcode_status_);
  if (l_transcode.contains("frames") && l_transcode.at("frames").is_number_integer())
    l_transcode.at("frames").get_to(out_obj.transcode_frames_);
  if (l_transcode.contains("curves") && l_transcode.at("curves").is_string())
    l_transcode.at("curves").get_to(out_obj.curves_);
}

void to_json(nlohmann::json& in_json, const recording_meta& out_obj) {
  in_json["name"]       = out_obj.name_;
  in_json["created_at"] = out_obj.created_at_;
  in_json["transcode"]  = nlohmann::json{
      {"status", out_obj.transcode_status_},
      {"frames", out_obj.transcode_frames_},
      {"curves", out_obj.curves_}
  };
}

}  // namespace doodle::face_capture
