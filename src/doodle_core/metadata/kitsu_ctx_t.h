
#pragma once
#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/doodle_core_pch.h>

#include <doodle_lib/core/file_sys.h>
#include <doodle_lib/core/global_function.h>

#include <filesystem>
#include <fmt/format.h>
#include <string>

namespace doodle::http {

struct kitsu_ctx_t {
  /// 产生的资产储存位置
  std::filesystem::path root_;
  /// 会话 jwt token
  std::string secret_;
  /// 服务器 协议和域名(基本在发送电子邮件时使用)
  std::string domain_protocol_;
  std::string domain_name_;
  /// 深度估计模型路径（相对于 root_ 或绝对路径）
  std::filesystem::path depth_model_path_{"models/depth/da3mono_large.onnx"};

  FSys::path get_depth_model_path() {
    if (depth_model_path_.is_absolute()) return depth_model_path_;
    return root_ / depth_model_path_;
  }
  // 获取制作规范 md文件
  FSys::path get_production_specifications_file() { return root_ / "production_specifications.md"; }
  FSys::path get_ue_plugins_version_file() { return root_ / "ue_plugins_version.txt"; }
  FSys::path get_ue_plugins_file(
      const std::int32_t in_major, const std::int32_t in_minor, const std::int32_t in_patch
  ) {
    return root_ / "ue_plugins" / fmt::format("UE_{}.{}.{}.zip", in_major, in_minor, in_patch);
  }

  FSys::path get_sd2_thumbnail_file(const uuid& in_uuid) {
    return root_ / "sd2" / "thumbnails" / FSys::split_uuid_path(fmt::format("{}.png", in_uuid));
  }
  FSys::path get_sd2_pictures_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / "sd2" / "pictures" / FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(true, in_ext)));
  }
  FSys::path get_sd2_pictures_file_8n_1(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / "sd2" / "pictures_8n_1" / FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(true, in_ext)));
  }
  FSys::path get_jobs_logs_file(const uuid& in_uuid) {
    return root_ / "jobs" / FSys::split_uuid_path(fmt::format("{}.log", in_uuid));
  }
  FSys::path get_ai_gateway_request_file(const uuid& in_uuid) const {
    return root_ / "ai_gateway" / "requests" / FSys::split_uuid_path(fmt::format("{}.json", in_uuid));
  }
  FSys::path get_ai_gateway_response_file(const uuid& in_uuid) const {
    return root_ / "ai_gateway" / "responses" / FSys::split_uuid_path(fmt::format("{}.json", in_uuid));
  }
  FSys::path get_ai_gateway_response_sse_file(const uuid& in_uuid) const {
    return root_ / "ai_gateway" / "responses" / FSys::split_uuid_path(fmt::format("{}.sse", in_uuid));
  }

  FSys::path get_tiles_file_path(const uuid& in_uuid) { return root_ / get_tiles_file_path_(in_uuid); }
  FSys::path get_pictures_thumbnails_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / get_pictures_thumbnails_file_(in_uuid, in_ext);
  }
  FSys::path get_pictures_thumbnails_square_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / get_pictures_thumbnails_square_file_(in_uuid, in_ext);
  }

  FSys::path get_movie_source_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / get_source_file(in_uuid, false, in_ext);
  }
  FSys::path get_movie_preview_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / get_preview_file_path(in_uuid, false, in_ext);
  }
  FSys::path get_movie_lowdef_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / get_lowdef_file_path(in_uuid, false, in_ext);
  }
  FSys::path get_pictures_original_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / get_source_file(in_uuid, true, in_ext);
  }
  FSys::path get_pictures_preview_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / get_preview_file_path(in_uuid, true, in_ext);
  }
  FSys::path get_attachment_file(const uuid& in_uuid) { return root_ / get_attachment_file_(in_uuid); }

  FSys::path get_outsource_pictures_original_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / "outsource" / get_source_file(in_uuid, true, in_ext);
  }
  FSys::path get_outsource_pictures_preview_file(const uuid& in_uuid, const std::string& in_ext = {}) {
    return root_ / "outsource" / get_preview_file_path(in_uuid, true, in_ext);
  }

  FSys::path get_time() { return root_ / "time"; }
  FSys::path get_version() { return root_ / "version.txt"; }
  FSys::path get_desktop_update_file(
      const std::string& in_platform, const std::string& in_arch, const std::string& in_channel
  ) {
    return root_ / "desktop_update" / in_platform / in_arch / fmt::format("{}.json", in_channel);
  }
  FSys::path get_seedance2_waiting() { return root_ / "seedance2" / "animation" / "waiting.mp4"; }

  FSys::path get_ai_light_candidate_thumbnail_file(const uuid& in_candidate_id) const {
    return root_ / "sd2" / "thumbnails" / FSys::split_uuid_path(fmt::format("{}.png", in_candidate_id));
  }
  FSys::path get_ai_light_candidate_frames_dir(const uuid& in_candidate_id) const {
    return root_ / "ai_light" / FSys::split_uuid_path(fmt::to_string(in_candidate_id)) / "MRQ";
  }
  FSys::path get_ai_light_candidate_movie_file(const uuid& in_candidate_id) const {
    return root_ / "sd2" / "pictures" / FSys::split_uuid_path(fmt::format("{}.mp4", in_candidate_id));
  }
  FSys::path get_ai_light_backup_dir(const uuid& in_session_id, const std::string& in_time_str) const {
    return root_ / "ai_light" / "backup" / in_time_str / fmt::to_string(in_session_id);
  }

 private:
  FSys::path get_attachment_file_(const uuid& in_uuid) {
    return FSys::path{"files"} / "attachments" / FSys::split_uuid_path(fmt::to_string(in_uuid));
  }
  FSys::path get_tiles_file_path_(const uuid& in_uuid) {
    return FSys::path{"pictures"} / "tiles" / FSys::split_uuid_path(fmt::format("{}{}", in_uuid, ".png"));
  }
  FSys::path get_pictures_thumbnails_file_(const uuid& in_uuid, const std::string& in_ext = {}) {
    return FSys::path{"pictures"} / "thumbnails" /
           FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(true, in_ext)));
  }
  FSys::path get_pictures_thumbnails_square_file_(const uuid& in_uuid, const std::string& in_ext = {}) {
    return FSys::path{"pictures"} / "thumbnails_square" /
           FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(true, in_ext)));
  }
  FSys::path get_source_file(const uuid& in_uuid, bool is_image, const std::string& in_ext = {}) {
    if (is_image)
      return FSys::path{"pictures"} / "original" /
             FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(is_image, in_ext)));
    else
      return FSys::path{"movies"} / "source" /
             FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(is_image, in_ext)));
  }

  FSys::path get_preview_file_path(const uuid& in_uuid, bool is_image, const std::string& in_ext = {}) {
    if (is_image)
      return FSys::path{"pictures"} / "previews" /
             FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(is_image, in_ext)));
    else
      return FSys::path{"movies"} / "previews" /
             FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(is_image, in_ext)));
  }
  FSys::path get_lowdef_file_path(const uuid& in_uuid, bool is_image, const std::string& in_ext = {}) {
    if (is_image)
      return FSys::path{"pictures"} / "lowdef" /
             FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(is_image, in_ext)));
    else
      return FSys::path{"movies"} / "lowdef" /
             FSys::split_uuid_path(fmt::format("{}{}", in_uuid, fix_ext(is_image, in_ext)));
  }
  std::string fix_ext(bool is_image, const std::string& in_ext) {
    if (!in_ext.empty()) return in_ext.front() != '.' ? fmt::format(".{}", in_ext) : in_ext;

    if (is_image)
      return ".png";
    else
      return ".mp4";

    return in_ext;
  }
};

}  // namespace doodle::http
