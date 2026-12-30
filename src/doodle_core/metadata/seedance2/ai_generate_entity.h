#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <string>
#include <tuple>
#include <utility>

namespace doodle::seedance2 {
/// 这个是 ai 生成中的实体, 包含有一系列 task 任务, 用来生成视频或者图片
struct DOODLE_CORE_API ai_generate_entity {
  DOODLE_BASE_FIELDS();
  uuid ai_episode_id_;
  uuid entity_id_;
  uuid ai_category_id_;
  uuid preview_file_;

  std::int64_t generate_count_{0};
  uuid main_task_id_;

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"preview_file", &ai_generate_entity::preview_file_},
        std::pair{"main_task_id", &ai_generate_entity::main_task_id_},
        std::pair{"generate_count", &ai_generate_entity::generate_count_},
    };
  }

  // to json
  friend void to_json(nlohmann::json& j, const ai_generate_entity& p) {
    j["id"]             = p.uuid_id_;
    j["ai_episode_id"]  = p.ai_episode_id_;
    j["ai_category_id"] = p.ai_category_id_;
    j["shot_uuid_id"]   = p.entity_id_;
    j["preview_file"]   = p.preview_file_;
    j["generate_count"] = p.generate_count_;
    j["main_task_id"]   = p.main_task_id_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, ai_generate_entity& p) {
    if (j.contains("ai_episode_id")) j.at("ai_episode_id").get_to(p.ai_episode_id_);
    if (j.contains("ai_category_id")) j.at("ai_category_id").get_to(p.ai_category_id_);
    if (j.contains("shot_uuid_id")) j.at("shot_uuid_id").get_to(p.entity_id_);
    if (j.contains("entity_id")) j.at("entity_id").get_to(p.entity_id_);
    if (j.contains("preview_file")) j.at("preview_file").get_to(p.preview_file_);
    if (j.contains("generate_count")) j.at("generate_count").get_to(p.generate_count_);
    if (j.contains("main_task_id")) j.at("main_task_id").get_to(p.main_task_id_);
  }
};

}  // namespace doodle::seedance2

namespace doodle {
struct DOODLE_CORE_API ai_reference {
  DOODLE_BASE_FIELDS();
  uuid subproject_entity_id_;  // 必填
  uuid media_file_id_;         // 必填 对应 media_file
  // to json
  friend void to_json(nlohmann::json& j, const ai_reference& p) {
    j["id"]                    = p.uuid_id_;
    j["ai_generate_entity_id"] = p.subproject_entity_id_;
    j["preview_file"]          = p.media_file_id_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, ai_reference& p) {
    j.at("ai_generate_entity_id").get_to(p.subproject_entity_id_);
    j.at("preview_file").get_to(p.media_file_id_);
  }
};

}  // namespace doodle

namespace doodle::seedance2 {
/// entity 对应的次要任务
struct DOODLE_CORE_API ai_generate_entity_sub_task {
  DOODLE_BASE_FIELDS();
  uuid ai_generate_entity_id_;  // 必填
  uuid task_id_;                // 必填 对应 ai_run.h
  std::int64_t importance_;

  friend void to_json(nlohmann::json& j, const ai_generate_entity_sub_task& p) {
    j["id"]                    = p.uuid_id_;
    j["ai_generate_entity_id"] = p.ai_generate_entity_id_;
    j["task_id"]               = p.task_id_;
    j["importance"]            = p.importance_;
  }
  friend void from_json(const nlohmann::json& j, ai_generate_entity_sub_task& p) {
    j.at("ai_generate_entity_id").get_to(p.ai_generate_entity_id_);
    j.at("task_id").get_to(p.task_id_);
    j.at("importance").get_to(p.importance_);
  }
};

}  // namespace doodle::seedance2
