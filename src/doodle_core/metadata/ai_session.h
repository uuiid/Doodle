#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <chrono>
#include <string>

namespace doodle {

struct DOODLE_CORE_API ai_session {
  DOODLE_BASE_FIELDS();
  uuid entity_id_{};
  std::string title_{};
  uuid created_by_{};
  chrono::system_zoned_time created_at_{chrono::current_zone(), chrono::system_clock::now()};

  friend void to_json(nlohmann::json& j, const ai_session& p) {
    j["id"]         = p.uuid_id_;
    j["entity_id"]  = p.entity_id_;
    j["title"]      = p.title_;
    j["created_by"] = p.created_by_;
    j["created_at"] = p.created_at_;
  }
  friend void from_json(const nlohmann::json& j, ai_session& p) {
    if (j.contains("title")) j.at("title").get_to(p.title_);
  }
};

}  // namespace doodle
