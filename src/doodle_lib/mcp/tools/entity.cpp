#include "reg.h"

#include <doodle_core/metadata/entity_type.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

struct search_project_arg {
  static constexpr pagination_option k_page{10, 50};
  uuid project_id_{};
  std::string query_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties          = k_page.properties();
    l_properties["project_id"] = uuid_property("项目 UUID");
    l_properties["query"]      = json{{"type", "string"}, {"description", "全文搜索关键词"}};
    return make_input_schema(std::move(l_properties), {"project_id", "query"});
  }

  friend void from_json(const json& in_json, search_project_arg& io_arg) {
    io_arg.project_id_ = require_uuid(in_json, "project_id");
    io_arg.query_      = require_string(in_json, "query");
    io_arg.page_       = k_page.parse(in_json);
  }
};

class search_project_tool final : public mcp_tool_template<search_project_tool> {
 public:
  search_project_tool()
      : mcp_tool_template(
            "search_project", "搜索项目实体", "在指定项目内按关键词搜索实体（资产、镜头等），返回命中的实体摘要。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const search_project_arg& in_arg) const;
};

json search_project_tool::call_impl(const mcp_user_t& in_user, const search_project_arg& in_arg) const {
  const auto& [l_limit, l_offset] = in_arg.page_;
  in_user.check_not_outsourcer();
  in_user.check_in_project(in_arg.project_id_);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  l_sql.get_by_uuid<project>(in_arg.project_id_);

  auto l_rows = select(l_sql)
                    .columns(object<entity_fts>())
                    .from<entity_fts>()
                    .where(
                        c(any_column<entity_fts>()).match(in_arg.query_) &&
                        c(&entity_fts::project_id_) == in_arg.project_id_
                    )
                    .order_by(rank())
                    .order_by(&entity_fts::entity_id_)
                    .offset(l_offset)
                    .limit(l_limit + 1)()
                    .to_vector<entity_fts>();
  const bool l_has_more = l_rows.size() > l_limit;
  if (l_has_more) l_rows.resize(l_limit);

  json l_items = json::array();
  for (const auto& l_row : l_rows) {
    l_items.push_back(
        json{{"id", l_row.entity_id_},
             {"name", l_row.name_},
             {"description", truncate_text(l_row.description_, 500)},
             {"bian_hao", l_row.bian_hao_},
             {"pin_yin_ming_cheng", l_row.pin_yin_ming_cheng_},
             {"project_id", l_row.project_id_},
             {"entity_type_id", l_row.entity_type_id_},
             {"parent_id", l_row.parent_id_}}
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
