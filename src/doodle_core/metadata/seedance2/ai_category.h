#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <string>
#include <tuple>
#include <utility>

namespace doodle::seedance2 {
enum class DOODLE_CORE_API ai_category_type {
  shot,    ///< 镜头类别
  assets,  ///< 素材类别
};
/// AI生成实体类别, 通过 ai_generate_entity_id 与 ai_generate_entity 关联
struct DOODLE_CORE_API ai_category {
  DOODLE_BASE_FIELDS();
  std::string name_;                               ///< 类别名称 必填
  std::string description_;                        ///< 类别描述 选填
  ai_category_type type_{ai_category_type::shot};  ///< 类别类型 必填
  uuid subproject_id_;                             ///< 所属子项目 必填
  uuid parent_id_;                                 ///< 上级类别 选填
  std::int64_t order_{0};                          ///< 同级排序 选填

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"name", &ai_category::name_},
        std::pair{"description", &ai_category::description_},
        std::pair{"subproject_id", &ai_category::subproject_id_},
        std::pair{"parent_id", &ai_category::parent_id_},
        std::pair{"order", &ai_category::order_},
        // std::pair{"type", &ai_category::type_}
    };
  }

  // to json
  friend void to_json(nlohmann::json& j, const ai_category& p) {
    j["id"]            = p.uuid_id_;
    j["name"]          = p.name_;
    j["description"]   = p.description_;
    j["type"]          = p.type_;
    j["subproject_id"] = p.subproject_id_;
    j["parent_id"]     = p.parent_id_;
    j["order"]         = p.order_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, ai_category& p) {
    j.at("name").get_to(p.name_);
    j.at("type").get_to(p.type_);
    if (j.contains("description")) j.at("description").get_to(p.description_);
    if (j.contains("subproject_id")) j.at("subproject_id").get_to(p.subproject_id_);
    if (j.contains("parent_id")) j.at("parent_id").get_to(p.parent_id_);
    if (j.contains("order")) j.at("order").get_to(p.order_);
  }
};

DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    ai_category_type, {
                          {ai_category_type::shot, "shot"},
                          {ai_category_type::assets, "assets"},
                      }
);
}  // namespace doodle::seedance2
