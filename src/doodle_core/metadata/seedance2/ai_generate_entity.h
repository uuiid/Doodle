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
  std::string name_;         // 必填
  uuid ai_episode_id_;       // 必填
  std::string description_;  // 选填

  uuid ai_category_id_;   // 选填 对应 ai_category
  uuid shot_uuid_id_;     // 选填 对应的 entity.h 
  uuid project_uuid_id_;  // 必填 内部使用的UUID，对应项目中的uuid_id_
  uuid preview_file_;     // 选填 对应 ai_preview_file

  std::int64_t generate_count_{0};  // 生成次数
  uuid main_task_id_;               // 主要 task, 对应 ai_run.h

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"name", &ai_generate_entity::name_},
        // std::pair{"ai_episode_id", &ai_generate_entity::ai_episode_id_},
        std::pair{"description", &ai_generate_entity::description_},
        // std::pair{"ai_category_id", &ai_generate_entity::ai_category_id_},
        // std::pair{"shot_uuid_id", &ai_generate_entity::shot_uuid_id_},
        // std::pair{"project_uuid_id", &ai_generate_entity::project_uuid_id_},
        std::pair{"preview_file", &ai_generate_entity::preview_file_},
        std::pair{"main_task_id", &ai_generate_entity::main_task_id_},
        std::pair{"generate_count", &ai_generate_entity::generate_count_},
    };
  }

  // to json
  friend void to_json(nlohmann::json& j, const ai_generate_entity& p) {
    j["id"]              = p.uuid_id_;
    j["name"]            = p.name_;
    j["ai_episode_id"]   = p.ai_episode_id_;
    j["description"]     = p.description_;
    j["ai_category_id"]  = p.ai_category_id_;
    j["shot_uuid_id"]    = p.shot_uuid_id_;
    j["project_uuid_id"] = p.project_uuid_id_;
    j["preview_file"]    = p.preview_file_;
    j["generate_count"]  = p.generate_count_;
    j["main_task_id"]    = p.main_task_id_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, ai_generate_entity& p) {
    j.at("name").get_to(p.name_);
    j.at("project_uuid_id").get_to(p.project_uuid_id_);
    j.at("ai_category_id").get_to(p.ai_category_id_);
    if (j.contains("ai_episode_id")) j.at("ai_episode_id").get_to(p.ai_episode_id_);
    if (j.contains("description")) j.at("description").get_to(p.description_);
    if (j.contains("shot_uuid_id")) j.at("shot_uuid_id").get_to(p.shot_uuid_id_);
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
