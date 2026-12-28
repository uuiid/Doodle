#include "reg.h"

#include <doodle_core/metadata/comment.h>
#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/preview_file.h>
#include <doodle_core/metadata/task_status.h>
#include <doodle_core/metadata/task_type.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"
#include <map>
#include <vector>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

struct list_tasks_arg {
  static constexpr pagination_option k_page{};
  uuid project_id_{};
  std::optional<uuid> status_id_{};
  std::optional<uuid> assignee_id_{};
  std::optional<uuid> department_id_{};
  std::optional<uuid> task_type_id_{};
  std::optional<uuid> entity_id_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties             = k_page.properties();
    l_properties["project_id"]    = uuid_property("项目 UUID");
    l_properties["status_id"]     = uuid_property("可选，任务状态 UUID，可从 get_project_options 获取");
    l_properties["assignee_id"]   = uuid_property("可选，负责人 UUID，可从 get_project_options 的 members 获取");
    l_properties["department_id"] = uuid_property("可选，部门 UUID，按任务类型所属部门过滤");
    l_properties["task_type_id"]  = uuid_property("可选，任务类型 UUID");
    l_properties["entity_id"]     = uuid_property("可选，实体 UUID");
    return make_input_schema(std::move(l_properties), {"project_id"});
  }

  friend void from_json(const json& in_json, list_tasks_arg& io_arg) {
    io_arg.project_id_    = require_uuid(in_json, "project_id");
    io_arg.status_id_     = optional_uuid(in_json, "status_id");
    io_arg.assignee_id_   = optional_uuid(in_json, "assignee_id");
    io_arg.department_id_ = optional_uuid(in_json, "department_id");
    io_arg.task_type_id_  = optional_uuid(in_json, "task_type_id");
    io_arg.entity_id_     = optional_uuid(in_json, "entity_id");
    io_arg.page_          = k_page.parse(in_json);
  }
};

class list_tasks_tool final : public mcp_tool_template<list_tasks_tool> {
 public:
  list_tasks_tool()
      : mcp_tool_template("list_tasks", "列出项目任务", "按项目及可选条件过滤任务列表，返回紧凑的任务摘要和分页信息。") {}

  json call_impl(const mcp_user_t& in_user, const list_tasks_arg& in_arg) const;
};

json list_tasks_tool::call_impl(const mcp_user_t& in_user, const list_tasks_arg& in_arg) const {
  const auto& [l_limit, l_offset] = in_arg.page_;
  in_user.check_in_project(in_arg.project_id_);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  l_sql.get_by_uuid<project>(in_arg.project_id_);

  auto l_where = visible_entity_filter(l_sql, in_user);
  l_where.add_condition(c(&task::project_id_) == in_arg.project_id_);
  l_where.add_condition(c(&entity::project_id_) == in_arg.project_id_);
  if (in_arg.status_id_) l_where.add_condition(c(&task::task_status_id_) == *in_arg.status_id_);
  if (in_arg.task_type_id_) l_where.add_condition(c(&task::task_type_id_) == *in_arg.task_type_id_);
  if (in_arg.entity_id_) l_where.add_condition(c(&task::entity_id_) == *in_arg.entity_id_);
  if (in_arg.department_id_) l_where.add_condition(c(&task_type::department_id_) == *in_arg.department_id_);
  if (in_arg.assignee_id_)
    l_where.add_condition(
        c(&task::uuid_id_)
            .in(select(l_sql)
                    .columns(&assignees_table::task_id_)
                    .from<assignees_table>()
                    .where(c(&assignees_table::person_id_) == *in_arg.assignee_id_))
    );

  auto l_query = select(l_sql)
                     .columns(
                         object<task>(), &task_status::name_, &task_status::short_name_, &task_status::color_,
                         &task_type::name_, &task_type::color_, &entity::name_, &asset_type::name_
                     )
                     .from<task>()
                     .join<task_status>(&task::task_status_id_, &task_status::uuid_id_)
                     .join<task_type>(&task::task_type_id_, &task_type::uuid_id_)
                     .join<entity>(&task::entity_id_, &entity::uuid_id_)
                     .join<asset_type>(&entity::entity_type_id_, &asset_type::uuid_id_)
                     .where(l_where)
                     .order_by(&task::sort_order_)
                     .order_by(&task::name_)
                     .offset(l_offset)
                     .limit(l_limit + 1);

  std::vector<std::pair<uuid, json>> l_rows{};
  for (auto&& [l_task, l_status_name, l_status_short_name, l_status_color, l_type_name, l_type_color,
               l_entity_name, l_entity_type_name] : l_query()) {
    json l_item = json::object();
    l_item["id"]                     = l_task.uuid_id_;
    l_item["name"]                   = l_task.name_;
    l_item["description"]            = truncate_text(l_task.description_, 500);
    l_item["project_id"]             = l_task.project_id_;
    l_item["entity_id"]              = l_task.entity_id_;
    l_item["entity_name"]            = l_entity_name;
    l_item["entity_type_name"]       = l_entity_type_name;
    l_item["task_type_id"]           = l_task.task_type_id_;
    l_item["task_type_name"]         = l_type_name;
    l_item["task_type_color"]        = l_type_color;
    l_item["task_status_id"]         = l_task.task_status_id_;
    l_item["task_status_name"]       = l_status_name;
    l_item["task_status_short_name"] = l_status_short_name;
    l_item["task_status_color"]      = l_status_color;
    l_item["assigner_id"]            = l_task.assigner_id_;
    l_item["priority"]               = l_task.priority_;
    l_item["difficulty"]             = l_task.difficulty_;
    l_item["duration"]               = l_task.duration_;
    l_item["estimation"]             = l_task.estimation_;
    l_item["completion_rate"]        = l_task.completion_rate_;
    l_item["retake_count"]           = l_task.retake_count_;
    l_item["start_date"]             = l_task.start_date_;
    l_item["due_date"]               = l_task.due_date_;
    l_item["done_date"]              = l_task.done_date_;
    l_item["last_comment_date"]      = l_task.last_comment_date_;
    l_item["last_preview_file_id"]   = l_task.last_preview_file_id_;
    l_item["created_at"]             = l_task.created_at_;
    l_item["updated_at"]             = l_task.updated_at_;
    l_rows.emplace_back(l_task.uuid_id_, std::move(l_item));
  }
  const bool l_has_more = l_rows.size() > l_limit;
  if (l_has_more) l_rows.resize(l_limit);

  std::map<uuid, std::vector<uuid>> l_assignees{};
  if (!l_rows.empty()) {
    std::vector<uuid> l_task_ids{};
    l_task_ids.reserve(l_rows.size());
    for (const auto& [l_task_id, l_item] : l_rows) l_task_ids.push_back(l_task_id);
    for (auto&& [l_task_id, l_person_id] :
         select(l_sql)
             .columns(&assignees_table::task_id_, &assignees_table::person_id_)
             .from<assignees_table>()
             .where(c(&assignees_table::task_id_).in(l_task_ids))()) {
      l_assignees[l_task_id].push_back(l_person_id);
    }
  }

  json l_items = json::array();
  for (auto& [l_task_id, l_item] : l_rows) {
    l_item["assignees"] = l_assignees[l_task_id];
    l_items.push_back(std::move(l_item));
  }
  return json{
      {"items", std::move(l_items)},
      {"offset", l_offset},
      {"limit", l_limit},
      {"has_more", l_has_more},
  };
}

struct get_task_detail_arg {
  uuid task_id_{};

  static json input_schema() { return make_input_schema({{"task_id", uuid_property("任务 UUID")}}, {"task_id"}); }

  friend void from_json(const json& in_json, get_task_detail_arg& io_arg) {
    io_arg.task_id_ = require_uuid(in_json, "task_id");
  }
};

class get_task_detail_tool final : public mcp_tool_template<get_task_detail_tool> {
 public:
  get_task_detail_tool()
      : mcp_tool_template(
            "get_task_detail", "获取任务详情", "获取指定任务的详情，包括状态、类型、所属实体、负责人、评论数和预览文件数。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const get_task_detail_arg& in_arg) const;
};

json get_task_detail_tool::call_impl(const mcp_user_t& in_user, const get_task_detail_arg& in_arg) const {
  const auto l_task_id = in_arg.task_id_;
  auto l_sql           = get_sqlite_database();
  using namespace orm;
  const auto l_task    = load_visible_task(l_sql, in_user, l_task_id);
  const auto l_status  = l_sql.get_by_uuid<task_status>(l_task.task_status_id_);
  const auto l_type    = l_sql.get_by_uuid<task_type>(l_task.task_type_id_);
  const auto l_entity  = l_sql.get_by_uuid<entity>(l_task.entity_id_);
  const auto l_project = l_sql.get_by_uuid<project>(l_task.project_id_);
  std::string l_entity_type_name{};
  if (!l_entity.entity_type_id_.is_nil() && l_sql.uuid_to_id<asset_type>(l_entity.entity_type_id_) > 0)
    l_entity_type_name = l_sql.get_by_uuid<asset_type>(l_entity.entity_type_id_).name_;

  const auto l_assignees = select(l_sql)
                               .columns(&assignees_table::person_id_)
                               .from<assignees_table>()
                               .where(c(&assignees_table::task_id_) == l_task_id)()
                               .to_vector<uuid>();
  const auto l_comment_count =
      select(l_sql).columns(count(&comment::uuid_id_)).from<comment>().where(c(&comment::task_id_) == l_task_id)().to_single();
  const auto l_preview_count = select(l_sql)
                                   .columns(count(&preview_file::uuid_id_))
                                   .from<preview_file>()
                                   .where(c(&preview_file::task_id_) == l_task_id)()
                                   .to_single();

  return json{
      {"id", l_task.uuid_id_},
      {"name", l_task.name_},
      {"description", truncate_text(l_task.description_, 2000)},
      {"project_id", l_task.project_id_},
      {"project_name", l_project.name_},
      {"entity_id", l_task.entity_id_},
      {"entity_name", l_entity.name_},
      {"entity_code", l_entity.code_},
      {"entity_type_name", l_entity_type_name},
      {"task_type_id", l_task.task_type_id_},
      {"task_type_name", l_type.name_},
      {"task_type_color", l_type.color_},
      {"task_type_department_id", l_type.department_id_},
      {"task_status_id", l_task.task_status_id_},
      {"task_status_name", l_status.name_},
      {"task_status_short_name", l_status.short_name_},
      {"task_status_color", l_status.color_},
      {"task_status_is_done", l_status.is_done_},
      {"assigner_id", l_task.assigner_id_},
      {"assignees", l_assignees},
      {"priority", l_task.priority_},
      {"difficulty", l_task.difficulty_},
      {"duration", l_task.duration_},
      {"estimation", l_task.estimation_},
      {"completion_rate", l_task.completion_rate_},
      {"retake_count", l_task.retake_count_},
      {"start_date", l_task.start_date_},
      {"due_date", l_task.due_date_},
      {"real_start_date", l_task.real_start_date_},
      {"end_date", l_task.end_date_},
      {"done_date", l_task.done_date_},
      {"last_comment_date", l_task.last_comment_date_},
      {"nb_assets_ready", l_task.nb_assets_ready_},
      {"last_preview_file_id", l_task.last_preview_file_id_},
      {"created_at", l_task.created_at_},
      {"updated_at", l_task.updated_at_},
      {"comment_count", l_comment_count},
      {"preview_count", l_preview_count},
  };
}

}

void register_task_tools(tool_registry& io_registry) {
  io_registry.add<list_tasks_tool>();
  io_registry.add<get_task_detail_tool>();
}

}
