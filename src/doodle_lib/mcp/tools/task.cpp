#include "reg.h"

#include <doodle_core/metadata/comment.h>
#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/preview_file.h>
#include <doodle_core/metadata/task_status.h>
#include <doodle_core/metadata/task_type.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"
#include <chrono>
#include <map>
#include <vector>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

enum class task_scope { all, open, done, overdue, today };
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    task_scope, {{task_scope::all, "all"}, {task_scope::open, "open"}, {task_scope::done, "done"},
                 {task_scope::overdue, "overdue"}, {task_scope::today, "today"}}
)

enum class detail_level { summary, full };
DOODLE_JSON_SERIALIZE_ENUM_STRICT(detail_level, {{detail_level::summary, "summary"}, {detail_level::full, "full"}})

struct list_tasks_arg {
  static constexpr pagination_option k_page{};
  std::optional<uuid> project_id_{};
  std::optional<uuid> status_id_{};
  std::optional<uuid> assignee_id_{};
  std::optional<uuid> department_id_{};
  std::optional<uuid> task_type_id_{};
  std::optional<uuid> entity_id_{};
  page_arg page_{};
  detail_level detail_{detail_level::full};
  task_scope scope_{task_scope::all};

  static json filter_properties() {
    auto l_properties             = k_page.properties();
    l_properties["project_id"]    = uuid_property("项目 UUID");
    l_properties["status_id"]     = uuid_property("可选，任务状态 UUID，可从 get_project_options 获取");
    l_properties["assignee_id"]   = uuid_property("可选，负责人 UUID，可从 get_project_options 的 members 获取");
    l_properties["department_id"] = uuid_property("可选，部门 UUID，按任务类型所属部门过滤");
    l_properties["task_type_id"]  = uuid_property("可选，任务类型 UUID");
    l_properties["entity_id"]     = uuid_property("可选，实体 UUID");
    return l_properties;
  }

  static json input_schema() {
    auto l_properties = filter_properties();
    l_properties["detail_level"] = {{"type", "string"}, {"enum", {detail_level::summary, detail_level::full}},
                                    {"default", detail_level::full}, {"description", "summary 返回摘要和负责人姓名，full 保留原字段"}};
    return make_input_schema(std::move(l_properties), {"project_id"});
  }

  static list_tasks_arg parse_filters(const json& in_json) {
    return {.project_id_    = optional_uuid(in_json, "project_id"),
            .status_id_     = optional_uuid(in_json, "status_id"),
            .assignee_id_   = optional_uuid(in_json, "assignee_id"),
            .department_id_ = optional_uuid(in_json, "department_id"),
            .task_type_id_  = optional_uuid(in_json, "task_type_id"),
            .entity_id_     = optional_uuid(in_json, "entity_id"),
            .page_          = k_page.parse(in_json)};
  }

  friend void from_json(const json& in_json, list_tasks_arg& io_arg) {
    io_arg = parse_filters(in_json);
    DOODLE_CHICK(io_arg.project_id_, "缺少字符串参数 project_id");
    io_arg.detail_ = in_json.value("detail_level", detail_level::full);
  }
};

class list_tasks_tool final : public mcp_tool_template<list_tasks_tool> {
 public:
  list_tasks_tool()
      : mcp_tool_template("list_tasks", "列出项目任务", "按项目筛选任务。概览优先使用 detail_level=summary，默认 full。") {}

  json call_impl(const mcp_user_t& in_user, const list_tasks_arg& in_arg) const;
};

orm::dynamic_column_operations task_filter(
    const sqlite_database& in_sql, const mcp_user_t& in_user, const list_tasks_arg& in_arg
) {
  using namespace orm;
  auto l_where = visible_task_filter(in_sql, in_user, in_arg.project_id_);
  if (in_arg.status_id_) l_where.add_condition(c(&task::task_status_id_) == *in_arg.status_id_);
  if (in_arg.task_type_id_) l_where.add_condition(c(&task::task_type_id_) == *in_arg.task_type_id_);
  if (in_arg.entity_id_) l_where.add_condition(c(&task::entity_id_) == *in_arg.entity_id_);
  if (in_arg.department_id_) l_where.add_condition(c(&task_type::department_id_) == *in_arg.department_id_);
  if (in_arg.assignee_id_)
    l_where.add_condition(
        c(&task::uuid_id_)
            .in(select(in_sql)
                    .columns(&assignees_table::task_id_)
                    .from<assignees_table>()
                    .where(c(&assignees_table::person_id_) == *in_arg.assignee_id_))
    );
  if (in_arg.scope_ == task_scope::done)
    l_where.add_condition(c(&task_status::is_done_) == true);
  else if (in_arg.scope_ != task_scope::all)
    l_where.add_condition(c(&task_status::is_done_) == false || c(&task_status::is_done_) == nullptr);
  if (in_arg.scope_ == task_scope::overdue || in_arg.scope_ == task_scope::today) {
    const auto* l_zone = chrono::current_zone();
    const auto l_today = chrono::floor<chrono::days>(l_zone->to_local(chrono::system_clock::now()));
    const auto l_start = l_zone->to_sys(l_today, chrono::choose::earliest);
    const auto l_midnight = fmt::format("{:%F %T}", l_start);
    if (in_arg.scope_ == task_scope::overdue) {
      l_where.add_condition(c(&task::due_date_) != nullptr);
      l_where.add_condition(c(&task::due_date_) < l_midnight);
    } else {
      const auto l_end = l_zone->to_sys(l_today + chrono::days{1}, chrono::choose::earliest);
      l_where.add_condition(c(&task::due_date_) >= l_midnight);
      l_where.add_condition(c(&task::due_date_) < fmt::format("{:%F %T}", l_end));
    }
  }
  return l_where;
}

using task_rows_t = std::vector<std::pair<uuid, json>>;

json task_page(const sqlite_database& in_sql, task_rows_t in_rows, const page_arg& in_page, detail_level in_detail) {
  using namespace orm;
  const bool l_has_more = in_rows.size() > in_page.limit_;
  if (l_has_more) in_rows.resize(in_page.limit_);
  std::vector<uuid> l_ids;
  std::map<uuid, json> l_people;
  for (const auto& [l_id, l_item] : in_rows) {
    l_ids.push_back(l_id);
    l_people.emplace(l_id, json::array());
  }
  if (!l_ids.empty() && in_detail == detail_level::full) {
    for (const auto& [l_task_id, l_person_id] : select(in_sql)
                                                    .columns(&assignees_table::task_id_, &assignees_table::person_id_)
                                                    .from<assignees_table>()
                                                    .where(c(&assignees_table::task_id_).in(l_ids))
                                                    .order_by(&assignees_table::id_)()) {
      l_people.at(l_task_id).push_back(l_person_id);
    }
  } else if (!l_ids.empty()) {
    for (auto&& [l_task_id, l_person_id, l_first, l_last] :
         select(in_sql)
             .columns(&assignees_table::task_id_, &assignees_table::person_id_, &person::first_name_, &person::last_name_)
             .from<assignees_table>()
             .left_outer_join<person>(&assignees_table::person_id_, &person::uuid_id_)
             .where(c(&assignees_table::task_id_).in(l_ids))
             .group_by(&assignees_table::task_id_, &assignees_table::person_id_)
             .order_by(&assignees_table::person_id_)()) {
      const person l_person{.first_name_ = l_first, .last_name_ = l_last};
      l_people.at(l_task_id).push_back(json{{"id", l_person_id}, {"name", l_person.get_full_name()}});
    }
  }
  json l_items = json::array();
  for (auto& [l_id, l_item] : in_rows) {
    l_item["assignees"] = std::move(l_people.at(l_id));
    l_items.push_back(std::move(l_item));
  }
  return json{
      {"items", std::move(l_items)}, {"offset", in_page.offset_}, {"limit", in_page.limit_}, {"has_more", l_has_more}
  };
}

json task_summaries(const sqlite_database& in_sql, const mcp_user_t& in_user, const list_tasks_arg& in_arg) {
  using namespace orm;
  auto l_query = select(in_sql)
                     .columns(
                         &task::uuid_id_, &task::name_, &task::project_id_, &task::entity_id_, &entity::name_,
                         &task_type::name_, &task_status::name_, &task::priority_, &task::due_date_
                     )
                     .from<task>()
                     .join<task_status>(&task::task_status_id_, &task_status::uuid_id_)
                     .join<task_type>(&task::task_type_id_, &task_type::uuid_id_)
                     .join<entity>(&task::entity_id_, &entity::uuid_id_)
                     .join<asset_type>(&entity::entity_type_id_, &asset_type::uuid_id_)
                     .where(task_filter(in_sql, in_user, in_arg));
  if (in_arg.scope_ == task_scope::overdue || in_arg.scope_ == task_scope::today)
    l_query.order_by(&task::due_date_);
  else
    l_query.order_by(&task::sort_order_).order_by(&task::name_);
  l_query.order_by(&task::uuid_id_).offset(in_arg.page_.offset_).limit(in_arg.page_.limit_ + 1);
  task_rows_t l_rows;
  for (const auto& [l_id, l_name, l_project, l_entity, l_entity_name, l_type, l_status, l_priority, l_due] : l_query()) {
    l_rows.emplace_back(l_id, json{{"id", l_id}, {"name", l_name}, {"project_id", l_project}, {"entity_id", l_entity},
                                 {"entity_name", l_entity_name}, {"task_type_name", l_type},
                                 {"task_status_name", l_status}, {"priority", l_priority}, {"due_date", l_due}});
  }
  return task_page(in_sql, std::move(l_rows), in_arg.page_, detail_level::summary);
}

json list_tasks_tool::call_impl(const mcp_user_t& in_user, const list_tasks_arg& in_arg) const {
  auto l_sql = get_sqlite_database();
  using namespace orm;
  if (in_arg.detail_ == detail_level::summary) return task_summaries(l_sql, in_user, in_arg);
  const auto& [l_limit, l_offset] = in_arg.page_;
  const auto l_where = task_filter(l_sql, in_user, in_arg);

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
                     .order_by(&task::uuid_id_)
                     .offset(l_offset)
                     .limit(l_limit + 1);

  task_rows_t l_rows{};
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
  return task_page(l_sql, std::move(l_rows), in_arg.page_, detail_level::full);
}

struct my_tasks_arg {
  list_tasks_arg filters_{};

  static json input_schema() {
    auto l_properties = list_tasks_arg::filter_properties();
    l_properties.erase("assignee_id");
    l_properties["project_id"] = uuid_property("可选，省略时查询本人可见的所有项目");
    l_properties["scope"] = {
        {"type", "string"},
        {"enum", {task_scope::open, task_scope::done, task_scope::all, task_scope::overdue, task_scope::today}},
        {"default", task_scope::open},
        {"description", "open 未完成，done 已完成，all 全部，overdue 逾期未完成，today 今天到期且未完成"}
    };
    return make_input_schema(std::move(l_properties));
  }

  friend void from_json(const json& in_json, my_tasks_arg& io_arg) {
    io_arg.filters_        = list_tasks_arg::parse_filters(in_json);
    io_arg.filters_.scope_ = in_json.value("scope", task_scope::open);
  }
};

class list_my_tasks_tool final : public mcp_tool_template<list_my_tasks_tool> {
 public:
  list_my_tasks_tool()
      : mcp_tool_template("list_my_tasks", "我的任务", "查询分配给当前登录人的任务摘要，默认仅未完成，可按项目和状态筛选。") {}

  json call_impl(const mcp_user_t& in_user, const my_tasks_arg& in_arg) const {
    auto l_filters = in_arg.filters_;
    l_filters.assignee_id_ = in_user.person_.uuid_id_;
    return task_summaries(get_sqlite_database(), in_user, l_filters);
  }
};

struct overdue_tasks_arg {
  list_tasks_arg filters_{};

  static json input_schema() { return make_input_schema(list_tasks_arg::filter_properties(), {"project_id"}); }

  friend void from_json(const json& in_json, overdue_tasks_arg& io_arg) {
    io_arg.filters_ = list_tasks_arg::parse_filters(in_json);
    DOODLE_CHICK(io_arg.filters_.project_id_, "缺少字符串参数 project_id");
    io_arg.filters_.scope_ = task_scope::overdue;
  }
};

class list_overdue_tasks_tool final : public mcp_tool_template<list_overdue_tasks_tool> {
 public:
  list_overdue_tasks_tool()
      : mcp_tool_template("list_overdue_tasks", "项目逾期任务", "查询截止日期早于服务器本地今天且未完成的任务，最早到期在前。") {}

  json call_impl(const mcp_user_t& in_user, const overdue_tasks_arg& in_arg) const {
    return task_summaries(get_sqlite_database(), in_user, in_arg.filters_);
  }
};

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
  auto l_where = visible_task_filter(l_sql, in_user, std::nullopt);
  l_where.add_condition(c(&task::uuid_id_) == l_task_id);
  const auto [l_task, l_project_name, l_entity_name, l_entity_code, l_entity_type_name, l_type_name, l_type_color,
              l_department_id, l_status_name, l_status_short_name, l_status_color, l_is_done] =
      select(l_sql)
          .columns(
              object<task>(), &project::name_, &entity::name_, &entity::code_, &asset_type::name_, &task_type::name_,
              &task_type::color_, &task_type::department_id_, &task_status::name_, &task_status::short_name_,
              &task_status::color_, &task_status::is_done_
          )
          .from<task>()
          .join<project>(&task::project_id_, &project::uuid_id_)
          .join<entity>(&task::entity_id_, &entity::uuid_id_)
          .join<task_type>(&task::task_type_id_, &task_type::uuid_id_)
          .join<task_status>(&task::task_status_id_, &task_status::uuid_id_)
          .left_outer_join<asset_type>(&entity::entity_type_id_, &asset_type::uuid_id_)
          .where(l_where)()
          .to_single();

  const auto l_assignees = select(l_sql)
                               .columns(&assignees_table::person_id_)
                               .from<assignees_table>()
                               .where(c(&assignees_table::task_id_) == l_task_id)()
                               .to_vector<uuid>();
  const auto l_comment_count = select(l_sql)
                                   .columns(count(&comment::uuid_id_))
                                   .from<comment>()
                                   .where(c(&comment::task_id_) == l_task_id)()
                                   .to_single();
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
      {"project_name", l_project_name},
      {"entity_id", l_task.entity_id_},
      {"entity_name", l_entity_name},
      {"entity_code", l_entity_code},
      {"entity_type_name", l_entity_type_name},
      {"task_type_id", l_task.task_type_id_},
      {"task_type_name", l_type_name},
      {"task_type_color", l_type_color},
      {"task_type_department_id", l_department_id},
      {"task_status_id", l_task.task_status_id_},
      {"task_status_name", l_status_name},
      {"task_status_short_name", l_status_short_name},
      {"task_status_color", l_status_color},
      {"task_status_is_done", l_is_done},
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

nlohmann::json entity_task_summaries(
    const sqlite_database& in_sql, const mcp_user_t& in_user, const uuid& in_project_id, const uuid& in_entity_id,
    const page_arg& in_page
) {
  return task_summaries(
      in_sql, in_user, list_tasks_arg{.project_id_ = in_project_id, .entity_id_ = in_entity_id, .page_ = in_page}
  );
}

void register_task_tools(tool_registry& io_registry) {
  io_registry.add<list_tasks_tool>();
  io_registry.add<get_task_detail_tool>();
  io_registry.add<list_my_tasks_tool>();
  io_registry.add<list_overdue_tasks_tool>();
}

}
