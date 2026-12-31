//
// Created by TD on 25-1-16.
//

#pragma once

#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/metadata/base.h>

#include <bitset>
#include <string>
#include <tuple>

namespace doodle {

enum class entity_status {
  standby,
  running,
  complete,
  canceled,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    entity_status, {{entity_status::standby, "standby"},
                    {entity_status::running, "running"},
                    {entity_status::complete, "complete"},
                    {entity_status::canceled, "canceled"}}
)

enum class production_mode {
  manual,
  half_ai,
  ai,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    production_mode, {
                         {production_mode::manual, "manual"},
                         {production_mode::half_ai, "half_ai"},
                         {production_mode::ai, "ai"},
                     }
)
/// 解算状态
const constexpr std::bitset<2> simulation_status_none       = 0b00;
const constexpr std::bitset<2> simulation_status_cloth      = 0b01;
const constexpr std::bitset<2> simulation_status_hair       = 0b10;
const constexpr std::bitset<2> simulation_status_cloth_hair = 0b11;

struct DOODLE_CORE_API asset_instance_link {
  std::int32_t id_;
  uuid entity_id_;
  uuid asset_instance_id_;
};

struct DOODLE_CORE_API entity_link {
  DOODLE_BASE_FIELDS();
  uuid entity_in_id_;   // 指向镜头,序列等
  uuid entity_out_id_;  // 指向资产
  nlohmann::json data_;
  std::int32_t nb_occurences_{1};
  std::string label_;
  // form json
  friend void from_json(const nlohmann::json& j, entity_link& p) {
    if (j.contains("id")) j.at("id").get_to(p.id_);
    if (j.contains("entity_in_id")) j.at("entity_in_id").get_to(p.entity_in_id_);
    if (j.contains("entity_out_id")) j.at("entity_out_id").get_to(p.entity_out_id_);
    if (j.contains("data")) j.at("data").get_to(p.data_);
    if (j.contains("nb_occurences")) j.at("nb_occurences").get_to(p.nb_occurences_);
    if (j.contains("label")) j.at("label").get_to(p.label_);
    if (j.contains("asset_id")) j.at("asset_id").get_to(p.entity_out_id_);
  }
  // to json
  friend void to_json(nlohmann::json& j, const entity_link& p) {
    j["id"]            = p.uuid_id_;
    j["entity_id"]     = p.entity_in_id_;
    j["entity_out_id"] = p.entity_out_id_;
    j["data"]          = p.data_;
    j["nb_occurences"] = p.nb_occurences_;
    j["label"]         = p.label_;
    j["asset_id"]      = p.entity_out_id_;
  }
};
struct DOODLE_CORE_API entity_concept_link {
  std::int32_t id_;
  uuid entity_id_;
  uuid entity_out_id_;
};
enum class entity_shot_extend_ai_type {
  none,
  half,
  all,
};

struct DOODLE_CORE_API entity_episode_extend {
  DOODLE_BASE_FIELDS();
  uuid entity_id_;
  std::optional<std::int32_t> ji_du2_;

  static bool has_extend_data(const nlohmann::json& j) { return j.contains("ji_du2"); }
  constexpr static std::tuple<std::pair<const char*, decltype(&entity_episode_extend::ji_du2_)>> put_property_list() {
    return std::make_tuple(std::pair{"ji_du2", &entity_episode_extend::ji_du2_});
  }
  // to json
  friend void to_json(nlohmann::json& j, const entity_episode_extend& p) {
    j["entity_id"] = p.entity_id_;
    j["ji_du2"]    = p.ji_du2_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, entity_episode_extend& p) {
    if (j.contains("ji_du2")) j.at("ji_du2").get_to(p.ji_du2_);
  }
};

struct DOODLE_CORE_API entity_shot_extend {
  DOODLE_BASE_FIELDS();
  uuid entity_id_;

  std::optional<std::int32_t> frame_in_;
  std::optional<std::int32_t> frame_out_;

  static bool has_extend_data(const nlohmann::json& j) { return j.contains("frame_in") || j.contains("frame_out"); }

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"frame_in", &entity_shot_extend::frame_in_},
        std::pair{"frame_out", &entity_shot_extend::frame_out_},
    };
  }

  // to json
  friend void to_json(nlohmann::json& j, const entity_shot_extend& p) {
    j["entity_id"] = p.entity_id_;
    j["frame_in"]  = p.frame_in_;
    j["frame_out"] = p.frame_out_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, entity_shot_extend& p) {
    if (j.contains("frame_in")) j.at("frame_in").get_to(p.frame_in_);
    if (j.contains("frame_out")) j.at("frame_out").get_to(p.frame_out_);
  }
};
struct DOODLE_CORE_API entity_asset_extend {
  DOODLE_BASE_FIELDS();

  uuid entity_id_;

  uuid ji_shu_lie_;  // 集数
  std::string deng_ji_;
  std::optional<std::int32_t> gui_dang_;  // 归档(对应季度)
  std::string bian_hao_;
  std::string pin_yin_ming_cheng_;
  std::string ban_ben_;
  std::optional<std::int32_t> ji_du_;
  uuid kai_shi_ji_shu_;  // 开始集数 对应集数
  std::optional<std::int32_t> chang_ci_{};
  // 是否包含特写, 默认 false
  // 放在最后是刻意的: ALTER TABLE ADD COLUMN 只能把列追加到表尾, 这样新建的库
  // (CREATE TABLE 的列顺序 = 这里的声明顺序) 与升级上来的库列顺序完全一致.
  bool te_xie_{false};

  // 检查 所有的 字段是否包含 '\', 如果包含之间返回 false, 否则返回 true
  bool check_all_fields_no_backslash() const {
    if (deng_ji_.find('\\') != std::string::npos) return false;
    if (bian_hao_.find('\\') != std::string::npos) return false;
    if (pin_yin_ming_cheng_.find('\\') != std::string::npos) return false;
    if (ban_ben_.find('\\') != std::string::npos) return false;
    return true;
  }

  bool is_empty() const {
    return ji_shu_lie_.is_nil() && deng_ji_.empty() && !gui_dang_ && bian_hao_.empty() && pin_yin_ming_cheng_.empty() &&
           ban_ben_.empty() && !ji_du_ && kai_shi_ji_shu_.is_nil() && !chang_ci_;
  }
  static bool has_extend_data(const nlohmann::json& j) {
    return j.contains("ji_shu_lie") || j.contains("deng_ji") || j.contains("gui_dang") || j.contains("bian_hao") ||
           j.contains("pin_yin_ming_cheng") || j.contains("ban_ben") || j.contains("ji_du") ||
           j.contains("kai_shi_ji_shu") || j.contains("chang_ci") || j.contains("te_xie");
  }

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"ji_shu_lie", &entity_asset_extend::ji_shu_lie_},                  //
        std::pair{"deng_ji", &entity_asset_extend::deng_ji_},                        //
        std::pair{"gui_dang", &entity_asset_extend::gui_dang_},                      //
        std::pair{"bian_hao", &entity_asset_extend::bian_hao_},                      //
        std::pair{"pin_yin_ming_cheng", &entity_asset_extend::pin_yin_ming_cheng_},  //
        std::pair{"ban_ben", &entity_asset_extend::ban_ben_},                        //
        std::pair{"ji_du", &entity_asset_extend::ji_du_},                            //
        std::pair{"kai_shi_ji_shu", &entity_asset_extend::kai_shi_ji_shu_},          //
        std::pair{"chang_ci", &entity_asset_extend::chang_ci_},                      //
        std::pair{"te_xie", &entity_asset_extend::te_xie_},                          //
    };
  }

  // to json
  friend void to_json(nlohmann::json& j, const entity_asset_extend& p) {
    j["ji_shu_lie"]         = p.ji_shu_lie_;
    j["deng_ji"]            = p.deng_ji_;
    j["gui_dang"]           = p.gui_dang_;
    j["bian_hao"]           = p.bian_hao_;
    j["pin_yin_ming_cheng"] = p.pin_yin_ming_cheng_;
    j["ban_ben"]            = p.ban_ben_;
    j["ji_du"]              = p.ji_du_;
    j["kai_shi_ji_shu"]     = p.kai_shi_ji_shu_;
    j["chang_ci"]           = p.chang_ci_;
    j["te_xie"]             = p.te_xie_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, entity_asset_extend& p) {
    if (j.contains("ji_shu_lie")) j.at("ji_shu_lie").get_to(p.ji_shu_lie_);

    if (j.contains("deng_ji")) j.at("deng_ji").get_to(p.deng_ji_);
    if (j.contains("gui_dang")) {
      if (j.at("gui_dang").is_string()) {
        std::string l_temp;
        j.at("gui_dang").get_to(l_temp);
        p.gui_dang_ = std::stoi(l_temp);
      } else
        j.at("gui_dang").get_to(p.gui_dang_);
    }
    if (j.contains("bian_hao")) j.at("bian_hao").get_to(p.bian_hao_);
    if (j.contains("pin_yin_ming_cheng")) j.at("pin_yin_ming_cheng").get_to(p.pin_yin_ming_cheng_);
    if (j.contains("ban_ben")) j.at("ban_ben").get_to(p.ban_ben_);
    if (j.contains("ji_du")) j.at("ji_du").get_to(p.ji_du_);
    if (j.contains("kai_shi_ji_shu")) j.at("kai_shi_ji_shu").get_to(p.kai_shi_ji_shu_);
    if (j.contains("chang_ci")) j.at("chang_ci").get_to(p.chang_ci_);
    // 显式 null 保持默认值 false: get_to<bool> 遇到 null 会抛, 不能像 optional 那样直接取
    if (j.contains("te_xie") && !j.at("te_xie").is_null()) j.at("te_xie").get_to(p.te_xie_);
  }
};
// entity_asset_extend 的值类型, 方便使用
struct entity_asset_extend_value {
  entity_asset_extend_value() = default;
  explicit entity_asset_extend_value(
      const entity_asset_extend& in_extend_, const std::optional<std::int32_t>& in_ji_shu_lie_value,
      const std::optional<std::int32_t>& in_kai_shi_ji_shu_value
  )
      : entity_id_(in_extend_.entity_id_),
        ji_shu_lie_(in_ji_shu_lie_value.value_or(0)),
        deng_ji_(in_extend_.deng_ji_),
        gui_dang_(in_extend_.gui_dang_),
        bian_hao_(in_extend_.bian_hao_),
        pin_yin_ming_cheng_(in_extend_.pin_yin_ming_cheng_),
        ban_ben_(in_extend_.ban_ben_),
        ji_du_(in_extend_.ji_du_),
        kai_shi_ji_shu_(in_kai_shi_ji_shu_value.value_or(0)),
        chang_ci_(in_extend_.chang_ci_) {}

  explicit entity_asset_extend_value(
      const entity_asset_extend& in_extend_, const std::string& in_ji_shu_lie_value,
      const std::string& in_kai_shi_ji_shu_value
  )
      : entity_id_(in_extend_.entity_id_),
        ji_shu_lie_(extract_number_from_name(in_ji_shu_lie_value)),
        deng_ji_(in_extend_.deng_ji_),
        gui_dang_(in_extend_.gui_dang_),
        bian_hao_(in_extend_.bian_hao_),
        pin_yin_ming_cheng_(in_extend_.pin_yin_ming_cheng_),
        ban_ben_(in_extend_.ban_ben_),
        ji_du_(in_extend_.ji_du_),
        kai_shi_ji_shu_(extract_number_from_name(in_kai_shi_ji_shu_value)),
        chang_ci_(in_extend_.chang_ci_) {}
  // 提取名称中的数字
  static std::int32_t extract_number_from_name(const std::string& in_name);

  uuid entity_id_;

  std::int32_t ji_shu_lie_;  // 集数
  std::string deng_ji_;
  std::optional<std::int32_t> gui_dang_;  // 归档(对应季度)
  std::string bian_hao_;
  std::string pin_yin_ming_cheng_;
  std::string ban_ben_;
  std::optional<std::int32_t> ji_du_;
  std::int32_t kai_shi_ji_shu_;  // 开始集数 对应集数
  std::optional<std::int32_t> chang_ci_{};
};

struct DOODLE_CORE_API entity {
  DOODLE_BASE_FIELDS();
  std::string name_;
  std::string code_;
  std::string description_;
  std::int32_t shotgun_id_;
  // 镜头是否作废，作废的镜头不参与casting true表示作废, false表示正常
  bool canceled_;

  std::optional<std::int32_t> nb_frames_;
  std::int32_t nb_entities_out_;
  bool is_casting_standby_;

  bool is_shared_;
  entity_status status_;

  // 外键
  /// 项目外键
  uuid project_id_;
  /// 实体类型外键
  uuid entity_type_id_;
  production_mode production_mode_{production_mode::manual};
  /// 父外键(未知)
  uuid parent_id_;
  /// 源外键(指向集数uuid)
  uuid source_id_;
  uuid preview_file_id_;

  uuid ready_for_;
  /// 创建人
  uuid created_by_;
  std::vector<uuid> entities_out;
  std::vector<uuid> entity_concept_links_;
  std::vector<uuid> instance_casting_;

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"description", &entity::description_},                //
        std::pair{"entity_type_id", &entity::entity_type_id_},          //
        std::pair{"production_mode", &entity::production_mode_},         //
        std::pair{"is_shared", &entity::is_shared_},                    //
        std::pair{"name", &entity::name_},                              //
        std::pair{"ready_for", &entity::ready_for_},                    //
        std::pair{"canceled", &entity::canceled_},                      //
        std::pair{"code", &entity::code_},                              //
        std::pair{"status", &entity::status_},                          //
        std::pair{"is_casting_standby", &entity::is_casting_standby_},  //
        std::pair{"parent_id", &entity::parent_id_},                    //
    };
  }

  // to json
  friend void to_json(nlohmann::json& j, const entity& p) {
    j["id"]                   = p.uuid_id_;
    j["name"]                 = p.name_;
    j["code"]                 = p.code_;
    j["description"]          = p.description_;
    j["shotgun_id"]           = p.shotgun_id_;
    j["canceled"]             = p.canceled_;
    j["nb_frames"]            = p.nb_frames_;
    j["nb_entities_out"]      = p.nb_entities_out_;
    j["is_casting_standby"]   = p.is_casting_standby_;
    j["is_shared"]            = p.is_shared_;
    j["status"]               = p.status_;
    j["project_id"]           = p.project_id_;
    j["entity_type_id"]       = p.entity_type_id_;
    j["production_mode"]      = p.production_mode_;
    j["parent_id"]            = p.parent_id_;
    j["source_id"]            = p.source_id_;
    j["preview_file_id"]      = p.preview_file_id_;
    j["ready_for"]            = p.ready_for_;
    j["created_by"]           = p.created_by_;
    j["entities_out"]         = p.entities_out;
    j["entity_concept_links"] = p.entity_concept_links_;
    j["instance_casting"]     = p.instance_casting_;
  }
  // from json
  friend void from_json(const nlohmann::json& j, entity& p) {
    if (j.contains("description")) j.at("description").get_to(p.description_);
    if (j.contains("entity_type_id")) j.at("entity_type_id").get_to(p.entity_type_id_);
    if (j.contains("production_mode")) j.at("production_mode").get_to(p.production_mode_);
    if (j.contains("is_shared")) j.at("is_shared").get_to(p.is_shared_);
    if (j.contains("name")) j.at("name").get_to(p.name_);
    if (j.contains("ready_for") && !j.at("ready_for").is_null()) j.at("ready_for").get_to(p.ready_for_);
    if (j.contains("canceled") && !j.at("canceled").is_null()) j.at("canceled").get_to(p.canceled_);
    if (j.contains("code") && !j.at("code").is_null()) j.at("code").get_to(p.code_);
    if (j.contains("status") && !j.at("status").is_null()) j.at("status").get_to(p.status_);
    if (j.contains("is_casting_standby")) j.at("is_casting_standby").get_to(p.is_casting_standby_);
    if (j.contains("parent_id")) j.at("parent_id").get_to(p.parent_id_);
  }
};
// 实体虚拟表搜索结构
struct DOODLE_CORE_API entity_fts {
  uuid entity_id_;
  std::string name_;
  std::string description_;
  std::string bian_hao_;
  std::string pin_yin_ming_cheng_;

  uuid project_id_;
  uuid entity_type_id_;
  uuid parent_id_;

  // to json
  friend void to_json(nlohmann::json& j, const entity_fts& p) {
    j["entity_id"]      = p.entity_id_;
    j["name"]           = p.name_;
    j["description"]    = p.description_;
    j["bian_hao"]       = p.bian_hao_;
    j["project_id"]     = p.project_id_;
    j["entity_type_id"] = p.entity_type_id_;
    j["parent_id"]      = p.parent_id_;
  }
};

// 使用资产搜索使用的视图
struct DOODLE_CORE_API entity_asset_view {
  DOODLE_BASE_FIELDS();
  std::string name_;
  std::string description_;
  std::string bian_hao_;
  std::string pin_yin_ming_cheng_;

  uuid project_id_;
  uuid entity_type_id_;
  uuid parent_id_;
  // to json
  friend void to_json(nlohmann::json& j, const entity_asset_view& p) {
    j["entity_id"]      = p.uuid_id_;
    j["name"]           = p.name_;
    j["description"]    = p.description_;
    j["project_id"]     = p.project_id_;
    j["entity_type_id"] = p.entity_type_id_;
    j["parent_id"]      = p.parent_id_;
    j["bian_hao"]       = p.bian_hao_;
  }
};
}  // namespace doodle
