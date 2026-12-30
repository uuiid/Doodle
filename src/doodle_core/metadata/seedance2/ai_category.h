#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <string>
#include <tuple>
#include <utility>

namespace doodle {
enum class DOODLE_CORE_API directory_type {
  shot,    ///< 镜头类别
  assets,  ///< 素材类别
};
/// AI生成实体类别, 通过 ai_generate_entity_id 与 ai_generate_entity 关联
struct DOODLE_CORE_API subproject_directory {
  DOODLE_BASE_FIELDS();
  std::string name_;                               ///< 类别名称 必填
  std::string description_;                        ///< 类别描述 选填
  directory_type type_{directory_type::shot};  ///< 类别类型 必填
  uuid subproject_id_;                             ///< 所属子项目 必填
  uuid parent_id_;                                 ///< 上级类别 选填
  std::int64_t order_{0};                          ///< 同级排序 选填

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"name", &subproject_directory::name_},
        std::pair{"description", &subproject_directory::description_},
        std::pair{"subproject_id", &subproject_directory::subproject_id_},
        std::pair{"parent_id", &subproject_directory::parent_id_},
        std::pair{"order", &subproject_directory::order_},
        // std::pair{"type", &subproject_directory::type_}
    };
  }

  // to json
  friend void to_json(nlohmann::json& j, const subproject_directory& p) {
    j["id"]            = p.uuid_id_;
    j["name"]          = p.name_;
    j["description"]   = p.description_;
    j["type"]          = p.type_;
    j["subproject_id"] = p.subproject_id_;
    j["parent_id"]     = p.parent_id_;
    j["order"]         = p.order_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, subproject_directory& p) {
    j.at("name").get_to(p.name_);
    j.at("type").get_to(p.type_);
    if (j.contains("description")) j.at("description").get_to(p.description_);
    if (j.contains("subproject_id")) j.at("subproject_id").get_to(p.subproject_id_);
    if (j.contains("parent_id")) j.at("parent_id").get_to(p.parent_id_);
    if (j.contains("order")) j.at("order").get_to(p.order_);
  }
};

DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    directory_type, {
                        {directory_type::shot, "shot"},
                        {directory_type::assets, "assets"},
                    }
);
}  // namespace doodle
