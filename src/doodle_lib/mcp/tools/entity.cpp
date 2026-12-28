#include "reg.h"

#include <doodle_core/metadata/entity_type.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"
#include <array>
#include <string>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

struct search_project_arg {
  static constexpr pagination_option k_page{10, 50};
  uuid project_id_{};
  std::string query_{};
  std::string name_{};
  std::string description_{};
  std::string bian_hao_{};
  std::string pin_yin_ming_cheng_{};
  page_arg page_{};

  struct field_info {
    const char* key_;
    const char* description_;
    std::string search_project_arg::* member_;
  };

  static constexpr std::array k_fields{
      field_info{"query", "名称或描述包含的关键词", &search_project_arg::query_},
      field_info{"name", "实体名称包含的关键词", &search_project_arg::name_},
      field_info{"description", "实体描述包含的关键词", &search_project_arg::description_},
      field_info{"bian_hao", "资产编号包含的关键词", &search_project_arg::bian_hao_},
      field_info{"pin_yin_ming_cheng", "资产拼音名称包含的关键词", &search_project_arg::pin_yin_ming_cheng_}
  };

  static json input_schema() {
    auto l_properties          = k_page.properties();
    l_properties["project_id"] = uuid_property("项目 UUID");
    auto l_conditions = json::array();
    for (const auto& l_field : k_fields) {
      l_properties[l_field.key_] = {{"type", "string"}, {"minLength", 1}, {"description", l_field.description_}};
      l_conditions.push_back(json{{"required", json::array({l_field.key_})}});
    }
    auto l_schema = make_input_schema(std::move(l_properties), {"project_id"});
    l_schema["anyOf"] = std::move(l_conditions);
    return l_schema;
  }

  friend void from_json(const json& in_json, search_project_arg& io_arg) {
    io_arg.project_id_ = require_uuid(in_json, "project_id");
    bool l_has_filter{false};
    for (const auto& l_field : k_fields) {
      if (!in_json.contains(l_field.key_)) continue;
      io_arg.*l_field.member_ = require_string(in_json, l_field.key_);
      l_has_filter = true;
    }
    DOODLE_CHICK(l_has_filter, "至少需要一个搜索条件");
    io_arg.page_ = k_page.parse(in_json);
  }
};

class search_project_tool final : public mcp_tool_template<search_project_tool> {
 public:
  search_project_tool()
      : mcp_tool_template(
            "search_project", "搜索项目实体", "至少提供一个搜索条件。query 匹配名称或描述，多个条件必须同时满足。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const search_project_arg& in_arg) const;
};

json search_project_tool::call_impl(const mcp_user_t& in_user, const search_project_arg& in_arg) const {
  const auto& [l_limit, l_offset] = in_arg.page_;
  in_user.check_not_outsourcer();
  in_user.check_in_project(in_arg.project_id_);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  DOODLE_CHICK_HTTP(l_sql.uuid_to_id<project>(in_arg.project_id_) != 0, not_found, "未找到对应记录");

  dynamic_column_operations l_where{};
  l_where.add_condition(c(&entity::project_id_) == in_arg.project_id_);
  if (!in_arg.query_.empty()) {
    const auto l_pattern = fmt::format("%{}%", in_arg.query_);
    l_where.add_condition(c(&entity::name_).like(l_pattern) || c(&entity::description_).like(l_pattern));
  }
  const auto l_match = [&l_where](auto in_column, const std::string& in_value) {
    if (!in_value.empty()) l_where.add_condition(c(in_column).like(fmt::format("%{}%", in_value)));
  };
  l_match(&entity::name_, in_arg.name_);
  l_match(&entity::description_, in_arg.description_);
  l_match(&entity_asset_extend::bian_hao_, in_arg.bian_hao_);
  l_match(&entity_asset_extend::pin_yin_ming_cheng_, in_arg.pin_yin_ming_cheng_);

  json l_items = json::array();
  bool l_has_more{false};
  for (const auto& [l_id, l_name, l_description, l_number, l_pinyin, l_type_id, l_parent_id] :
       select(l_sql)
           .columns(
               &entity::uuid_id_, &entity::name_, &entity::description_, &entity_asset_extend::bian_hao_,
               &entity_asset_extend::pin_yin_ming_cheng_, &entity::entity_type_id_, &entity::parent_id_
           )
           .from<entity>()
           .left_outer_join<entity_asset_extend>(&entity_asset_extend::entity_id_, &entity::uuid_id_)
           .where(l_where)
           .order_by(&entity::name_)
           .order_by(&entity::uuid_id_)
           .offset(l_offset)
           .limit(l_limit + 1)()) {
    if (l_items.size() == l_limit) {
      l_has_more = true;
      break;
    }
    l_items.push_back(
        json{{"id", l_id},
             {"name", l_name},
             {"description", truncate_text(l_description, 500)},
             {"bian_hao", l_number},
             {"pin_yin_ming_cheng", l_pinyin},
             {"project_id", in_arg.project_id_},
             {"entity_type_id", l_type_id},
             {"parent_id", l_parent_id}}
    );
  }
  return json{
      {"items", std::move(l_items)},
      {"offset", l_offset},
      {"limit", l_limit},
      {"has_more", l_has_more},
  };
}

struct list_entities_arg {
  static constexpr pagination_option k_page{};
  uuid project_id_{};
  std::optional<uuid> entity_type_id_{};
  std::optional<uuid> source_id_{};
  std::optional<uuid> parent_id_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties              = k_page.properties();
    l_properties["project_id"]     = uuid_property("项目 UUID");
    l_properties["entity_type_id"] = uuid_property("可选，实体类型 UUID，可从 get_project_options 的 asset_types 获取");
    l_properties["source_id"]      = uuid_property("可选，来源 UUID（如镜头所属剧集）");
    l_properties["parent_id"]      = uuid_property("可选，父级实体 UUID");
    return make_input_schema(std::move(l_properties), {"project_id"});
  }

  friend void from_json(const json& in_json, list_entities_arg& io_arg) {
    io_arg.project_id_     = require_uuid(in_json, "project_id");
    io_arg.entity_type_id_ = optional_uuid(in_json, "entity_type_id");
    io_arg.source_id_      = optional_uuid(in_json, "source_id");
    io_arg.parent_id_      = optional_uuid(in_json, "parent_id");
    io_arg.page_           = k_page.parse(in_json);
  }
};

class list_entities_tool final : public mcp_tool_template<list_entities_tool> {
 public:
  list_entities_tool()
      : mcp_tool_template(
            "list_entities", "列出项目实体", "列出指定项目中的镜头、资产、角色等实体摘要，可按实体类型、来源或父级过滤。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const list_entities_arg& in_arg) const;
};

json entity_info(
    const entity& in_entity, const std::string& in_type_name, const std::string& in_type_short_name,
    std::size_t in_description_limit
) {
  json l_item = json::object();
  l_item["id"]                     = in_entity.uuid_id_;
  l_item["name"]                   = in_entity.name_;
  l_item["code"]                   = in_entity.code_;
  l_item["description"]            = truncate_text(in_entity.description_, in_description_limit);
  l_item["status"]                 = in_entity.status_;
  l_item["canceled"]               = in_entity.canceled_;
  l_item["is_shared"]              = in_entity.is_shared_;
  l_item["nb_frames"]              = in_entity.nb_frames_;
  l_item["project_id"]             = in_entity.project_id_;
  l_item["entity_type_id"]         = in_entity.entity_type_id_;
  l_item["entity_type_name"]       = in_type_name;
  l_item["entity_type_short_name"] = in_type_short_name;
  l_item["parent_id"]              = in_entity.parent_id_;
  l_item["source_id"]              = in_entity.source_id_;
  l_item["preview_file_id"]        = in_entity.preview_file_id_;
  return l_item;
}

json list_entities_tool::call_impl(const mcp_user_t& in_user, const list_entities_arg& in_arg) const {
  const auto& [l_limit, l_offset] = in_arg.page_;
  in_user.check_in_project(in_arg.project_id_);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  l_sql.get_by_uuid<project>(in_arg.project_id_);

  auto l_where = visible_entity_filter(l_sql, in_user);
  l_where.add_condition(c(&entity::project_id_) == in_arg.project_id_);
  if (in_arg.entity_type_id_) l_where.add_condition(c(&entity::entity_type_id_) == *in_arg.entity_type_id_);
  if (in_arg.source_id_) l_where.add_condition(c(&entity::source_id_) == *in_arg.source_id_);
  if (in_arg.parent_id_) l_where.add_condition(c(&entity::parent_id_) == *in_arg.parent_id_);

  json l_items = json::array();
  for (auto&& [l_entity, l_type_name, l_type_short_name] :
       select(l_sql)
           .columns(object<entity>(), &asset_type::name_, &asset_type::short_name_)
           .from<entity>()
           .join<asset_type>(&entity::entity_type_id_, &asset_type::uuid_id_)
           .where(l_where)
           .order_by(&asset_type::name_)
           .order_by(&entity::name_)
           .order_by(&entity::uuid_id_)
           .offset(l_offset)
           .limit(l_limit + 1)()) {
    l_items.push_back(entity_info(l_entity, l_type_name, l_type_short_name, 500));
  }
  const bool l_has_more = l_items.size() > l_limit;
  if (l_has_more) l_items.erase(l_limit);
  return json{
      {"items", std::move(l_items)},
      {"offset", l_offset},
      {"limit", l_limit},
      {"has_more", l_has_more},
  };
}

struct get_entity_detail_arg {
  static constexpr pagination_option k_page{};
  uuid entity_id_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties         = k_page.properties();
    l_properties["entity_id"] = uuid_property("实体 UUID，可从 list_entities 或 search_project 获取");
    return make_input_schema(std::move(l_properties), {"entity_id"});
  }

  friend void from_json(const json& in_json, get_entity_detail_arg& io_arg) {
    io_arg.entity_id_ = require_uuid(in_json, "entity_id");
    io_arg.page_      = k_page.parse(in_json);
  }
};

class get_entity_detail_tool final : public mcp_tool_template<get_entity_detail_tool> {
 public:
  get_entity_detail_tool()
      : mcp_tool_template(
            "get_entity_detail", "获取实体详情", "获取实体详情及关联任务摘要。limit 和 offset 只对 tasks 分页。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const get_entity_detail_arg& in_arg) const;
};

json get_entity_detail_tool::call_impl(const mcp_user_t& in_user, const get_entity_detail_arg& in_arg) const {
  using namespace orm;
  auto l_sql   = get_sqlite_database();
  auto l_where = visible_entity_filter(l_sql, in_user);
  l_where.add_condition(c(&entity::uuid_id_) == in_arg.entity_id_);
  const auto [l_entity, l_type_name, l_type_short_name, l_project_name] =
      select(l_sql)
          .columns(object<entity>(), &asset_type::name_, &asset_type::short_name_, &project::name_)
          .from<entity>()
          .join<asset_type>(&entity::entity_type_id_, &asset_type::uuid_id_)
          .join<project>(&entity::project_id_, &project::uuid_id_)
          .where(l_where)()
          .to_single();
  in_user.check_in_project(l_entity.project_id_);
  auto l_result                  = entity_info(l_entity, l_type_name, l_type_short_name, 2000);
  l_result["project_name"]       = l_project_name;
  l_result["nb_entities_out"]    = l_entity.nb_entities_out_;
  l_result["is_casting_standby"] = l_entity.is_casting_standby_;
  l_result["ready_for"]          = l_entity.ready_for_;
  l_result["created_by"]         = l_entity.created_by_;
  l_result["tasks"] = entity_task_summaries(l_sql, in_user, l_entity.project_id_, l_entity.uuid_id_, in_arg.page_);
  return l_result;
}

}

void register_entity_tools(tool_registry& io_registry) {
  io_registry.add<search_project_tool>();
  io_registry.add<list_entities_tool>();
  io_registry.add<get_entity_detail_tool>();
}

}
