#include "reg.h"

#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/project_status.h>
#include <doodle_core/metadata/task_status.h>
#include <doodle_core/metadata/task_type.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

class list_projects_tool final : public mcp_tool_template<list_projects_tool> {
 public:
  list_projects_tool()
      : mcp_tool_template("list_projects", "列出项目", "列出当前登录用户可访问的 Doodle 项目摘要。") {}

  json call_impl(const mcp_user_t& in_user) const;
};

json list_projects_tool::call_impl(const mcp_user_t& in_user) const {
  auto l_sql = get_sqlite_database();
  using namespace orm;

  auto l_where = dynamic_column_operations{};
  if (!in_user.is_admin()) {
    l_where.add_condition(
        c(&project::uuid_id_)
            .in(select(l_sql)
                    .columns(&project_person_link::project_id_)
                    .from<project_person_link>()
                    .where(c(&project_person_link::person_id_) == in_user.person_.uuid_id_))
    );
  }
  if (in_user.is_outsourcer()) {
    const auto l_projects = select(l_sql)
                                .columns(&entity::project_id_)
                                .from<entity>()
                                .where(visible_entity_filter(l_sql, in_user));
    l_where.add_condition(c(&project::uuid_id_).in(l_projects));
  }

  json l_items = json::array();
  for (auto&& [l_project, l_status_name] :
       select(l_sql)
           .columns(object<project>(), &project_status::name_)
           .from<project>()
           .join<project_status>(&project::project_status_id_, &project_status::uuid_id_)
           .where(l_where)
           .order_by(&project::name_)()) {
    json l_item = json::object();
    l_item["id"]              = l_project.uuid_id_;
    l_item["name"]            = l_project.name_;
    l_item["code"]            = l_project.code_;
    l_item["description"]     = truncate_text(l_project.description_, 500);
    l_item["status"]          = l_status_name;
    l_item["fps"]             = l_project.fps_;
    l_item["resolution"]      = l_project.resolution_;
    l_item["production_type"] = l_project.production_type_;
    l_item["start_date"]      = l_project.start_date_;
    l_item["end_date"]        = l_project.end_date_;
    l_items.push_back(std::move(l_item));
  }
  return json{{"items", std::move(l_items)}};
}

struct get_project_options_arg {
  uuid project_id_{};

  static json input_schema() {
    return make_input_schema({{"project_id", uuid_property("项目 UUID，可从 list_projects 获取")}}, {"project_id"});
  }

  friend void from_json(const json& in_json, get_project_options_arg& io_arg) {
    io_arg.project_id_ = require_uuid(in_json, "project_id");
  }
};

class get_project_options_tool final : public mcp_tool_template<get_project_options_tool> {
 public:
  get_project_options_tool()
      : mcp_tool_template(
            "get_project_options", "获取项目筛选选项",
            "获取指定项目的任务状态、任务类型、资产类型和项目成员列表，用于构造其他查询工具的参数。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const get_project_options_arg& in_arg) const;
};

json get_project_options_tool::call_impl(const mcp_user_t& in_user, const get_project_options_arg& in_arg) const {
  const auto l_project_id = in_arg.project_id_;
  in_user.check_not_outsourcer();
  in_user.check_in_project(l_project_id);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  l_sql.get_by_uuid<project>(l_project_id);

  json l_statuses = json::array();
  for (const auto& l_status :
       select(l_sql)
           .columns(object<task_status>())
           .from<task_status>()
           .join<project_task_status_link>(&task_status::uuid_id_, &project_task_status_link::task_status_id_)
           .where(c(&project_task_status_link::project_id_) == l_project_id)
           .order_by(&task_status::priority_)()
           .to_vector<task_status>()) {
    l_statuses.push_back(
        json{{"id", l_status.uuid_id_},
             {"name", l_status.name_},
             {"short_name", l_status.short_name_},
             {"color", l_status.color_},
             {"is_done", l_status.is_done_},
             {"priority", l_status.priority_}}
    );
  }

  json l_task_types = json::array();
  for (const auto& l_type :
       select(l_sql)
           .columns(object<task_type>())
           .from<task_type>()
           .join<project_task_type_link>(&task_type::uuid_id_, &project_task_type_link::task_type_id_)
           .where(c(&project_task_type_link::project_id_) == l_project_id)
           .order_by(&task_type::priority_)()
           .to_vector<task_type>()) {
    l_task_types.push_back(
        json{{"id", l_type.uuid_id_},
             {"name", l_type.name_},
             {"short_name", l_type.short_name_},
             {"for_entity", l_type.for_entity_},
             {"color", l_type.color_},
             {"department_id", l_type.department_id_},
             {"archived", l_type.archived_}}
    );
  }

  json l_asset_types = json::array();
  for (const auto& l_type :
       select(l_sql)
           .columns(object<asset_type>())
           .from<asset_type>()
           .join<project_asset_type_link>(&asset_type::uuid_id_, &project_asset_type_link::asset_type_id_)
           .where(c(&project_asset_type_link::project_id_) == l_project_id)
           .order_by(&asset_type::name_)()
           .to_vector<asset_type>()) {
    l_asset_types.push_back(
        json{{"id", l_type.uuid_id_},
             {"name", l_type.name_},
             {"short_name", l_type.short_name_},
             {"archived", l_type.archived_}}
    );
  }

  json l_members = json::array();
  for (const auto& l_person :
       select(l_sql)
           .columns(object<person>())
           .from<person>()
           .join<project_person_link>(&person::uuid_id_, &project_person_link::person_id_)
           .where(c(&project_person_link::project_id_) == l_project_id)
           .order_by(&person::first_name_)()
           .to_vector<person>()) {
    l_members.push_back(
        json{{"id", l_person.uuid_id_},
             {"name", l_person.get_full_name()},
             {"role", l_person.role_},
             {"active", l_person.active_},
             {"has_avatar", l_person.has_avatar_}}
    );
  }

  return json{
      {"project_id", l_project_id},
      {"task_statuses", std::move(l_statuses)},
      {"task_types", std::move(l_task_types)},
      {"asset_types", std::move(l_asset_types)},
      {"members", std::move(l_members)},
  };
}

}

void register_project_tools(tool_registry& io_registry) {
  io_registry.add<list_projects_tool>();
  io_registry.add<get_project_options_tool>();
}

}
