//
// Created by TD on 2026-11-6.
//

#pragma once

#include <doodle_lib/core/face_capture/face_capture_types.h>

#include <doodle_lib/doodle_lib_fwd.h>

#include <boost/uuid/uuid.hpp>

#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <string>
#include <string_view>

namespace doodle::face_capture {

struct capture_session {
  static FSys::path default_root();
};

constexpr std::string_view k_recording_meta_file_name{"recording.json"};

constexpr std::string_view k_recording_name_prefix{"录屏"};

constexpr std::size_t k_recording_name_max_length{64};

constexpr std::string_view k_curves_dir_name{"curves"};

constexpr std::string_view k_frames_dir_name{"frames"};

constexpr std::string_view k_curves_file_name{"face_curves.dhfc"};

constexpr std::string_view k_take_mp4_file_name{"take.mp4"};

constexpr std::string_view k_take_webm_file_name{"take.webm"};

inline std::string curves_relative_path() {
  return fmt::format("{}/{}", k_curves_dir_name, k_curves_file_name);
}

struct recording_meta {
  std::string name_{};
  std::string created_at_{};
  std::string transcode_status_{};
  std::int32_t transcode_frames_{0};
  std::string curves_{};

  friend void from_json(const nlohmann::json& in_json, recording_meta& out_obj);

  friend void to_json(nlohmann::json& in_json, const recording_meta& out_obj);
};

FSys::path session_dir_of(const boost::uuids::uuid& in_session_id);

bool has_video(const FSys::path& in_session_dir);

FSys::path resolve_video(const FSys::path& in_session_dir);

std::string next_recording_name(const FSys::path& in_root);

recording_meta read_recording_meta(const FSys::path& in_session_dir);

void write_recording_meta(const FSys::path& in_session_dir, const recording_meta& in_meta);

void write_recording_transcode(const FSys::path& in_session_dir, const std::string& in_status, std::int32_t in_frames);

}  // namespace doodle::face_capture
