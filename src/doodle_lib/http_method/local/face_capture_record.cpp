//
// Created by TD on 2026-11-6.
//

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/face_capture/capture_session.h>
#include <doodle_lib/core/file_sys.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/http_function.h>
#include <doodle_lib/core/http/http_session_data.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include <boost/uuid/uuid_io.hpp>

#include "face_capture.h"
#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace doodle::http::local {

namespace {

nlohmann::json artifacts_of(const FSys::path& in_dir) {
  auto l_exists        = [&in_dir](std::string_view in_name) { return FSys::exists(in_dir / std::string{in_name}); };
  std::size_t l_frames = 0;
  if (l_exists(face_capture::k_frames_dir_name)) {
    for (const auto& l_entry : FSys::directory_iterator{in_dir / std::string{face_capture::k_frames_dir_name}})
      if (l_entry.path().extension() == ".png") ++l_frames;
  }
  return nlohmann::json{
      {"take_mp4", l_exists(face_capture::k_take_mp4_file_name)},
      {"take_webm", l_exists(face_capture::k_take_webm_file_name)},
      {"frames", l_frames},
      {"curves",
       FSys::exists(
           in_dir / std::string{face_capture::k_curves_dir_name} / std::string{face_capture::k_curves_file_name}
       )}
  };
}

nlohmann::json recording_json(const FSys::path& in_dir) {
  auto const l_meta    = face_capture::read_recording_meta(in_dir);
  auto l_json          = nlohmann::json::object();
  l_json["session_id"] = in_dir.filename().string();
  l_json["name"]       = l_meta.name_;
  l_json["created_at"] = l_meta.created_at_;
  l_json["path"]       = in_dir;
  return l_json;
}

std::string trim_name(const std::string& in_name) {
  auto const l_begin = in_name.find_first_not_of(" \t\r\n");
  if (l_begin == std::string::npos) return {};
  auto const l_end = in_name.find_last_not_of(" \t\r\n");
  return in_name.substr(l_begin, l_end - l_begin + 1);
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recordings, get) {
  auto l_root = face_capture::capture_session::default_root();
  auto l_list = nlohmann::json::array();
  if (FSys::exists(l_root)) {
    for (const auto& l_entry : FSys::directory_iterator{l_root}) {
      if (!l_entry.is_directory()) continue;
      if (!face_capture::has_video(l_entry.path())) continue;
      auto l_json          = recording_json(l_entry.path());
      l_json["session_id"] = l_entry.path().filename().string();
      l_list.emplace_back(std::move(l_json));
    }
  }
  co_return std::make_unique<http_body_json_t>(nlohmann::json{{"count", l_list.size()}, {"data", std::move(l_list)}});
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording_upload, post) {
  auto l_name = FSys::path{std::string{in_handle->req_header_[boost::beast::http::field::content_disposition]}};
  auto l_ext  = l_name.extension().string();
  DOODLE_CHICK_HTTP(
      l_ext == ".webm" || l_ext == ".mp4", bad_request, "不支持的视频扩展名 {}，只接受 .webm 或 .mp4", l_ext
  );

  auto l_file = in_handle->get_file();
  DOODLE_CHICK_HTTP(!l_file.empty() && FSys::exists(l_file), bad_request, "请求体中没有视频文件");
  DOODLE_CHICK_HTTP(
      FSys::file_size(l_file) > 0, bad_request, "请求体中的视频文件为空: {}", l_file.generic_string()
  );

  auto l_session_id = core_set::get_set().get_uuid();
  auto l_root       = face_capture::capture_session::default_root();
  auto l_dir        = l_root / fmt::format("{}", l_session_id);
  FSys::create_directories(l_dir);

  face_capture::recording_meta l_meta{};
  l_meta.name_       = face_capture::next_recording_name(l_root);
  l_meta.created_at_ =
      std::format("{:%FT%T}Z", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
  face_capture::write_recording_meta(l_dir, l_meta);

  auto l_target = l_dir / fmt::format("take{}", l_ext);
  FSys::rename(l_file, l_target);

  co_return std::make_unique<http_body_json_t>(nlohmann::json{
      {"session_id", fmt::to_string(l_session_id)}, {"name", l_meta.name_}, {"video", l_target.filename().string()}
  });
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording, patch) {
  auto l_dir = face_capture::session_dir_of(session_id_);
  DOODLE_CHICK_HTTP(FSys::exists(l_dir), not_found, "会话不存在");

  auto l_json = in_handle->get_json();
  DOODLE_CHICK_HTTP(
      l_json.contains("name") && l_json.at("name").is_string(), unprocessable_entity, "缺少 name 或 name 不是字符串"
  );
  auto const l_name = trim_name(l_json.at("name").get<std::string>());
  DOODLE_CHICK_HTTP(!l_name.empty(), unprocessable_entity, "name 不能为空");
  DOODLE_CHICK_HTTP(
      l_name.size() <= face_capture::k_recording_name_max_length, unprocessable_entity, "name 长度不能超过 {} 个字符",
      face_capture::k_recording_name_max_length
  );

  auto l_meta  = face_capture::read_recording_meta(l_dir);
  l_meta.name_ = l_name;
  face_capture::write_recording_meta(l_dir, l_meta);

  co_return std::make_unique<http_body_json_t>(recording_json(l_dir));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording, get) {
  auto l_dir = face_capture::session_dir_of(session_id_);
  DOODLE_CHICK_HTTP(
      face_capture::has_video(l_dir) || FSys::exists(l_dir / std::string{face_capture::k_curves_dir_name}), not_found,
      "会话不存在"
  );

  auto l_json          = recording_json(l_dir);
  l_json["session_id"] = session_id_;
  l_json["state"]      = "stopped";
  l_json["artifacts"]  = artifacts_of(l_dir);

  co_return std::make_unique<http_body_json_t>(std::move(l_json));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording, delete_) {
  auto l_dir = face_capture::session_dir_of(session_id_);
  DOODLE_CHICK_HTTP(FSys::exists(l_dir), not_found, "会话不存在");
  FSys::remove_all(l_dir);

  co_return std::make_unique<http_body_json_t>(nlohmann::json{{"ok", true}});
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording_video, get) {
  auto l_path = face_capture::resolve_video(face_capture::session_dir_of(session_id_));
  DOODLE_CHICK_HTTP(FSys::exists(l_path), not_found, "录制视频不存在");
  auto const l_mime = l_path.extension() == ".webm" ? "video/webm" : "video/mp4";
  co_return std::make_unique<http_body_file_t>(l_path, l_mime);
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording_video, head) { return get(in_handle); }

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording_curves, get) {
  auto l_path = face_capture::session_dir_of(session_id_) / std::string{face_capture::k_curves_dir_name} /
                std::string{face_capture::k_curves_file_name};
  DOODLE_CHICK_HTTP(
      FSys::exists(l_path), not_found, "{} 不存在", face_capture::k_curves_file_name
  );
  auto l_body = std::make_unique<http_body_file_t>(l_path, "application/octet-stream");
  l_body->set_attachment(fmt::format("{}.dhfc", session_id_));
  co_return l_body;
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(face_capture_recording_curves, head) { return get(in_handle); }

}  // namespace doodle::http::local
