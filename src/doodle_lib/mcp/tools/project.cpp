#include "reg.h"

#include <doodle_core/metadata/department.h>
#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/project_status.h>
#include <doodle_core/metadata/task_status.h>
#include <doodle_core/metadata/task_type.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"
#include <algorithm>
#include <array>
#include <set>
#include <string>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

struct list_projects_arg {
  static constexpr pagination_option k_page{};
  std::string query_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties     = k_page.properties();
    l_properties["query"] = {{"type", "string"}, {"minLength", 1}, {"description", "可选，项目名称或编号关键词"}};
    return make_input_schema(std::move(l_properties));
  }

  friend void from_json(const json& in_json, list_projects_arg& io_arg) {
    if (in_json.contains("query")) io_arg.query_ = require_string(in_json, "query");
    io_arg.page_ = k_page.parse(in_json);
  }
};

class list_projects_tool final : public mcp_tool_template<list_projects_tool> {
 public:
  list_projects_tool()
      : mcp_tool_template("list_projects", "列出项目", "分页列出可访问的 Doodle 项目，可按项目名称或编号筛选。") {}

  json call_impl(const mcp_user_t& in_user, const list_projects_arg& in_arg) const;
};

json list_projects_tool::call_impl(const mcp_user_t& in_user, const list_projects_arg& in_arg) const {
  const auto& [l_limit, l_offset] = in_arg.page_;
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
  if (!in_arg.query_.empty()) {
    const auto l_pattern = "%" + in_arg.query_ + "%";
    l_where.add_condition(c(&project::name_).like(l_pattern) || c(&project::code_).like(l_pattern));
  }

  json l_items = json::array();
  bool l_has_more{false};
  for (auto&& [l_id, l_name, l_code, l_description, l_status_name, l_fps, l_resolution, l_production_type,
               l_start_date, l_end_date] :
       select(l_sql)
           .columns(
               &project::uuid_id_, &project::name_, &project::code_, &project::description_, &project_status::name_,
               &project::fps_, &project::resolution_, &project::production_type_, &project::start_date_, &project::end_date_
           )
           .from<project>()
           .join<project_status>(&project::project_status_id_, &project_status::uuid_id_)
           .where(l_where)
           .order_by(&project::name_)
           .order_by(&project::uuid_id_)
           .offset(l_offset)
           .limit(l_limit + 1)()) {
    if (l_items.size() == l_limit) {
      l_has_more = true;
      break;
    }
    json l_item = json::object();
    l_item["id"]              = l_id;
    l_item["name"]            = l_name;
    l_item["code"]            = l_code;
    l_item["description"]     = truncate_text(l_description, 500);
    l_item["status"]          = l_status_name;
    l_item["fps"]             = l_fps;
    l_item["resolution"]      = l_resolution;
    l_item["production_type"] = l_production_type;
    l_item["start_date"]      = l_start_date;
    l_item["end_date"]        = l_end_date;
    l_items.push_back(std::move(l_item));
  }
  return json{{"items", std::move(l_items)}, {"offset", l_offset}, {"limit", l_limit}, {"has_more", l_has_more}};
}

struct get_project_options_arg {
  static constexpr std::array k_options{"task_statuses", "task_types", "asset_types", "members", "departments"};
  uuid project_id_{};
  std::set<std::string> include_{"task_statuses", "task_types", "asset_types", "members"};

  static json input_schema() {
    json l_properties = json::object();
    l_properties["project_id"] = uuid_property("项目 UUID，可从 list_projects 获取");
    l_properties["include"] = {
        {"type", "array"},
        {"items", {{"type", "string"}, {"enum", k_options}}},
        {"uniqueItems", true},
        {"description", "只查询指定选项，省略时返回任务状态、任务类型、资产类型和成员。"}
    };
    return make_input_schema(std::move(l_properties), {"project_id"});
  }

  friend void from_json(const json& in_json, get_project_options_arg& io_arg) {
    io_arg.project_id_ = require_uuid(in_json, "project_id");
    if (!in_json.contains("include")) return;
    const auto& l_include = in_json.at("include");
    DOODLE_CHICK(l_include.is_array(), "include 必须是字符串数组");
    io_arg.include_.clear();
    for (const auto& l_item : l_include) {
      DOODLE_CHICK(l_item.is_string(), "include 选项必须是字符串");
      const auto& l_key = l_item.get_ref<const std::string&>();
      DOODLE_CHICK(std::find(k_options.begin(), k_options.end(), l_key) != k_options.end(), "未知选项: {}", l_key);
      DOODLE_CHICK(io_arg.include_.insert(l_key).second, "重复选项: {}", l_key);
    }
  }
};

class get_project_options_tool final : public mcp_tool_template<get_project_options_tool> {
 public:
  get_project_options_tool()
      : mcp_tool_template(
            "get_project_options", "获取项目筛选选项",
            "按需获取项目筛选选项，含任务状态、任务类型、资产类型、成员和任务类型关联的部门。外包账号不可用。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const get_project_options_arg& in_arg) const;
};

json project_task_statuses(const sqlite_database& in_sql, const uuid& in_project_id) {
  using namespace orm;
  json l_statuses = json::array();
  for (auto&& [l_id, l_name, l_short_name, l_color, l_is_done, l_priority] :
       select(in_sql)
           .columns(
               &task_status::uuid_id_, &task_status::name_, &task_status::short_name_, &task_status::color_,
               &task_status::is_done_, &task_status::priority_
           )
           .from<task_status>()
           .join<project_task_status_link>(&task_status::uuid_id_, &project_task_status_link::task_status_id_)
           .where(c(&project_task_status_link::project_id_) == in_project_id)
           .order_by(&task_status::priority_)
           .order_by(&task_status::uuid_id_)()) {
    l_statuses.push_back(
        json{{"id", l_id}, {"name", l_name}, {"short_name", l_short_name}, {"color", l_color},
             {"is_done", l_is_done}, {"priority", l_priority}}
    );
  }
  return l_statuses;
}

json project_task_types(const sqlite_database& in_sql, const uuid& in_project_id) {
  using namespace orm;
  json l_task_types = json::array();
  for (auto&& [l_id, l_name, l_short_name, l_for_entity, l_color, l_department, l_archived] :
       select(in_sql)
           .columns(
               &task_type::uuid_id_, &task_type::name_, &task_type::short_name_, &task_type::for_entity_,
               &task_type::color_, &task_type::department_id_, &task_type::archived_
           )
           .from<task_type>()
           .join<project_task_type_link>(&task_type::uuid_id_, &project_task_type_link::task_type_id_)
           .where(c(&project_task_type_link::project_id_) == in_project_id)
           .order_by(&task_type::priority_)
           .order_by(&task_type::uuid_id_)()) {
    l_task_types.push_back(
        json{{"id", l_id}, {"name", l_name}, {"short_name", l_short_name}, {"for_entity", l_for_entity},
             {"color", l_color}, {"department_id", l_department}, {"archived", l_archived}}
    );
  }
  return l_task_types;
}

json project_asset_types(const sqlite_database& in_sql, const uuid& in_project_id) {
  using namespace orm;
  json l_asset_types = json::array();
  for (auto&& [l_id, l_name, l_short_name, l_archived] :
       select(in_sql)
           .columns(&asset_type::uuid_id_, &asset_type::name_, &asset_type::short_name_, &asset_type::archived_)
           .from<asset_type>()
           .join<project_asset_type_link>(&asset_type::uuid_id_, &project_asset_type_link::asset_type_id_)
           .where(c(&project_asset_type_link::project_id_) == in_project_id)
           .order_by(&asset_type::name_)
           .order_by(&asset_type::uuid_id_)()) {
    l_asset_types.push_back(
        json{{"id", l_id}, {"name", l_name}, {"short_name", l_short_name}, {"archived", l_archived}}
    );
  }
  return l_asset_types;
}

json project_members(const sqlite_database& in_sql, const uuid& in_project_id) {
  using namespace orm;
  json l_members = json::array();
  for (auto&& [l_id, l_first, l_last, l_role, l_active, l_has_avatar] :
       select(in_sql)
           .columns(
               &person::uuid_id_, &person::first_name_, &person::last_name_, &person::role_, &person::active_,
               &person::has_avatar_
           )
           .from<person>()
           .join<project_person_link>(&person::uuid_id_, &project_person_link::person_id_)
           .where(c(&project_person_link::project_id_) == in_project_id)
           .order_by(&person::first_name_)
           .order_by(&person::last_name_)
           .order_by(&person::uuid_id_)()) {
    const person l_person{.first_name_ = l_first, .last_name_ = l_last};
    l_members.push_back(
        json{{"id", l_id}, {"name", l_person.get_full_name()}, {"role", l_role}, {"active", l_active},
             {"has_avatar", l_has_avatar}}
    );
  }
  return l_members;
}

json project_departments(const sqlite_database& in_sql, const uuid& in_project_id) {
  using namespace orm;
  const auto l_ids = select(in_sql)
                         .columns(&task_type::department_id_)
                         .from<task_type>()
                         .join<project_task_type_link>(&task_type::uuid_id_, &project_task_type_link::task_type_id_)
                         .where(c(&project_task_type_link::project_id_) == in_project_id);
  json l_departments = json::array();
  for (auto&& [l_id, l_name] : select(in_sql)
                                   .columns(&department::uuid_id_, &department::name_)
                                   .from<department>()
                                   .where(c(&department::uuid_id_).in(l_ids))
                                   .order_by(&department::name_)
                                   .order_by(&department::uuid_id_)()) {
    l_departments.push_back(json{{"id", l_id}, {"name", l_name}});
  }
  return l_departments;
}

json get_project_options_tool::call_impl(const mcp_user_t& in_user, const get_project_options_arg& in_arg) const {
  const auto& l_id = in_arg.project_id_;
  in_user.check_not_outsourcer();
  in_user.check_in_project(l_id);
  auto l_sql = get_sqlite_database();
  DOODLE_CHICK_HTTP(l_sql.uuid_to_id<project>(l_id) != 0, not_found, "未找到对应记录");
  json l_result{{"project_id", l_id}};
  if (in_arg.include_.contains("task_statuses")) l_result["task_statuses"] = project_task_statuses(l_sql, l_id);
  if (in_arg.include_.contains("task_types")) l_result["task_types"] = project_task_types(l_sql, l_id);
  if (in_arg.include_.contains("asset_types")) l_result["asset_types"] = project_asset_types(l_sql, l_id);
  if (in_arg.include_.contains("members")) l_result["members"] = project_members(l_sql, l_id);
  if (in_arg.include_.contains("departments")) l_result["departments"] = project_departments(l_sql, l_id);
  return l_result;
}

}

void register_project_tools(tool_registry& io_registry) {
  io_registry.add<list_projects_tool>();
  io_registry.add<get_project_options_tool>();
}

}
