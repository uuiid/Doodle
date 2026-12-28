#include "reg.h"

#include <doodle_core/metadata/department.h>
#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/task_status.h>
#include <doodle_core/metadata/task_type.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"
#include <map>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

enum class summary_group { status, department, assignee };
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    summary_group, {{summary_group::status, "status"}, {summary_group::department, "department"},
                    {summary_group::assignee, "assignee"}}
)

struct task_summary_arg {
  uuid project_id_{};
  summary_group group_by_{summary_group::status};

  static json input_schema() {
    json l_properties = json::object();
    l_properties["project_id"] = uuid_property("项目 UUID");
    l_properties["group_by"] = {
        {"type", "string"},
        {"enum", {summary_group::status, summary_group::department, summary_group::assignee}},
        {"default", summary_group::status},
        {"description", "按任务状态、任务类型所属部门或负责人分组。多人任务在每位负责人名下各计一次。"}
    };
    return make_input_schema(std::move(l_properties), {"project_id"});
  }

  friend void from_json(const json& in_json, task_summary_arg& io_arg) {
    io_arg.project_id_ = require_uuid(in_json, "project_id");
    io_arg.group_by_   = in_json.value("group_by", summary_group::status);
  }
};

struct task_counts_t {
  std::int64_t total_{};
  std::int64_t done_{};

  void add(bool in_done, std::int64_t in_count) {
    total_ += in_count;
    if (in_done) done_ += in_count;
  }

  friend void to_json(json& io_json, const task_counts_t& in_counts) {
    io_json = {{"total", in_counts.total_}, {"done", in_counts.done_}, {"open", in_counts.total_ - in_counts.done_}};
  }
};

struct group_counts_t {
  std::string name_{};
  task_counts_t counts_{};
};

auto visible_tasks(const sqlite_database& in_sql, const orm::dynamic_column_operations& in_where) {
  using namespace orm;
  return select(in_sql)
      .from<task>()
      .join<entity>(&task::entity_id_, &entity::uuid_id_)
      .join<asset_type>(&entity::entity_type_id_, &asset_type::uuid_id_)
      .join<task_type>(&task::task_type_id_, &task_type::uuid_id_)
      .join<task_status>(&task::task_status_id_, &task_status::uuid_id_)
      .where(in_where);
}

class get_project_task_summary_tool final : public mcp_tool_template<get_project_task_summary_tool> {
 public:
  get_project_task_summary_tool()
      : mcp_tool_template(
            "get_project_task_summary", "统计项目任务",
            "返回可见任务总数、已完成和未完成数，按状态、部门或负责人分组。项目总数不重复计算多人任务。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const task_summary_arg& in_arg) const;
};

json get_project_task_summary_tool::call_impl(const mcp_user_t& in_user, const task_summary_arg& in_arg) const {
  using namespace orm;
  const auto l_sql = get_sqlite_database();
  const auto l_where = visible_task_filter(l_sql, in_user, in_arg.project_id_);
  task_counts_t l_total{};
  std::map<uuid, group_counts_t> l_groups;
  if (in_arg.group_by_ == summary_group::assignee) {
    for (const auto& [l_done, l_count] : visible_tasks(l_sql, l_where)
                                             .columns(&task_status::is_done_, count())
                                             .group_by(&task_status::is_done_)()) {
      l_total.add(l_done, l_count);
    }
    auto l_pairs = alias(
        "task_people", visible_tasks(l_sql, l_where)
                           .join<assignees_table>(&task::uuid_id_, &assignees_table::task_id_, join_type::left)
                           .columns(&task::uuid_id_, &task::task_status_id_, &assignees_table::person_id_)
                           .group_by(&task::uuid_id_, &assignees_table::person_id_)
    );
    for (const auto& [l_id, l_first, l_last, l_done, l_count] :
         select(l_sql)
             .columns(&person::uuid_id_, &person::first_name_, &person::last_name_, &task_status::is_done_, count())
             .from(l_pairs)
             .join<task_status>(l_pairs->*&task::task_status_id_, &task_status::uuid_id_)
             .left_outer_join<person>(l_pairs->*&assignees_table::person_id_, &person::uuid_id_)
             .group_by(&person::uuid_id_, &task_status::is_done_)()) {
      auto& l_group = l_groups[l_id];
      const person l_person{.first_name_ = l_first, .last_name_ = l_last};
      l_group.name_ = l_id.is_nil() ? "未分配" : l_person.get_full_name();
      l_group.counts_.add(l_done, l_count);
    }
  } else {
    const auto l_collect = [&](auto in_rows) {
      for (const auto& [l_id, l_name, l_done, l_count] : in_rows) {
        auto& l_group = l_groups[l_id];
        l_group.name_ = l_id.is_nil() ? "未设置部门" : l_name;
        l_group.counts_.add(l_done, l_count);
        l_total.add(l_done, l_count);
      }
    };
    auto l_query = visible_tasks(l_sql, l_where);
    if (in_arg.group_by_ == summary_group::department) {
      l_collect(l_query.join<department>(&task_type::department_id_, &department::uuid_id_, join_type::left)
                    .columns(&department::uuid_id_, &department::name_, &task_status::is_done_, count())
                    .group_by(&department::uuid_id_, &task_status::is_done_)());
    } else {
      l_collect(l_query.columns(&task_status::uuid_id_, &task_status::name_, &task_status::is_done_, count())
                    .group_by(&task_status::uuid_id_, &task_status::is_done_)());
    }
  }
  json l_result = l_total;
  l_result["project_id"] = in_arg.project_id_;
  l_result["group_by"]   = in_arg.group_by_;
  l_result["groups"]     = json::array();
  for (const auto& [l_id, l_group] : l_groups) {
    json l_item = l_group.counts_;
    l_item["id"]   = l_id.is_nil() ? json(nullptr) : json(l_id);
    l_item["name"] = l_group.name_;
    l_result["groups"].push_back(std::move(l_item));
  }
  return l_result;
}

}

void register_task_summary_tools(tool_registry& io_registry) { io_registry.add<get_project_task_summary_tool>(); }

}
