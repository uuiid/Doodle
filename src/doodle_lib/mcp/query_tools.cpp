#include "query_tools.h"

#include "tool_registry.h"

#include <doodle_core/exception/exception.h>
#include <doodle_core/metadata/comment.h>
#include <doodle_core/metadata/entity.h>
#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/person.h>
#include <doodle_core/metadata/preview_file.h>
#include <doodle_core/metadata/project.h>
#include <doodle_core/metadata/project_status.h>
#include <doodle_core/metadata/studio.h>
#include <doodle_core/metadata/task.h>
#include <doodle_core/metadata/task_status.h>
#include <doodle_core/metadata/task_type.h>

#include <doodle_lib/core/global_function.h>
#include <doodle_lib/sqlite_orm/orm/alias.h>
#include <doodle_lib/sqlite_orm/orm/select.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <fmt/format.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

std::string truncate_text(const std::string& in_text, std::size_t in_max_bytes) {
  if (in_text.size() <= in_max_bytes) return in_text;
  std::size_t l_len = in_max_bytes;
  while (l_len > 0 && (static_cast<unsigned char>(in_text[l_len]) & 0xC0) == 0x80) --l_len;
  return in_text.substr(0, l_len) + "...";
}

void require_args_object(const json& in_args) {
  DOODLE_CHICK(in_args.is_object(), "arguments 必须是 JSON 对象");
}

void check_allowed_keys(const json& in_args, std::initializer_list<std::string_view> in_allowed) {
  for (const auto& [l_key, l_value] : in_args.items()) {
    const bool l_ok = std::ranges::any_of(in_allowed, [&l_key](std::string_view in_name) {
      return in_name == std::string_view{l_key};
    });
    DOODLE_CHICK(l_ok, "不支持的参数: {}", l_key);
  }
}

std::string require_string(const json& in_args, std::string_view in_key) {
  auto l_it = in_args.find(std::string{in_key});
  DOODLE_CHICK(l_it != in_args.end() && l_it->is_string(), "缺少字符串参数 {}", in_key);
  auto l_value = l_it->get<std::string>();
  DOODLE_CHICK(!l_value.empty(), "参数 {} 不能为空", in_key);
  return l_value;
}

uuid parse_uuid_value(const json& in_value, std::string_view in_key) {
  DOODLE_CHICK(in_value.is_string(), "参数 {} 必须是 UUID 字符串", in_key);
  try {
    return from_uuid_str(in_value.get<std::string>());
  } catch (const std::exception&) {
    DOODLE_CHICK(false, "参数 {} 不是合法的 UUID", in_key);
  }
}

uuid require_uuid(const json& in_args, std::string_view in_key) {
  auto l_it = in_args.find(std::string{in_key});
  DOODLE_CHICK(l_it != in_args.end() && l_it->is_string(), "缺少字符串参数 {}", in_key);
  return parse_uuid_value(*l_it, in_key);
}

std::optional<uuid> optional_uuid(const json& in_args, std::string_view in_key) {
  auto l_it = in_args.find(std::string{in_key});
  if (l_it == in_args.end() || l_it->is_null()) return std::nullopt;
  return parse_uuid_value(*l_it, in_key);
}

std::size_t pagination_value(
    const json& in_args, std::string_view in_key, std::size_t in_default, std::size_t in_min, std::size_t in_max
) {
  auto l_it = in_args.find(std::string{in_key});
  if (l_it == in_args.end() || l_it->is_null()) return in_default;
  DOODLE_CHICK(
      l_it->is_number_integer() || l_it->is_number_unsigned(), "参数 {} 必须是整数", in_key
  );
  const auto l_value = l_it->get<std::int64_t>();
  DOODLE_CHICK(
      l_value >= static_cast<std::int64_t>(in_min) && l_value <= static_cast<std::int64_t>(in_max),
      "参数 {} 超出范围 [{}, {}]", in_key, in_min, in_max
  );
  return static_cast<std::size_t>(l_value);
}

struct get_project_options_arg_t {
  uuid project_id_{};

  friend void from_json(const json& in_json, get_project_options_arg_t& out_arg) {
    require_args_object(in_json);
    check_allowed_keys(in_json, {"project_id"});
    out_arg.project_id_ = require_uuid(in_json, "project_id");
  }
};

struct search_project_arg_t {
  uuid project_id_{};
  std::string query_{};
  std::size_t limit_{10};
  std::size_t offset_{0};

  friend void from_json(const json& in_json, search_project_arg_t& out_arg) {
    require_args_object(in_json);
    check_allowed_keys(in_json, {"project_id", "query", "limit", "offset"});
    out_arg.project_id_ = require_uuid(in_json, "project_id");
    out_arg.query_      = require_string(in_json, "query");
    out_arg.limit_      = pagination_value(in_json, "limit", 10, 1, 50);
    out_arg.offset_     = pagination_value(in_json, "offset", 0, 0, 1'000'000);
  }
};

struct list_tasks_arg_t {
  uuid project_id_{};
  std::optional<uuid> status_id_{};
  std::optional<uuid> assignee_id_{};
  std::optional<uuid> department_id_{};
  std::optional<uuid> task_type_id_{};
  std::optional<uuid> entity_id_{};
  std::size_t limit_{20};
  std::size_t offset_{0};

  friend void from_json(const json& in_json, list_tasks_arg_t& out_arg) {
    require_args_object(in_json);
    check_allowed_keys(
        in_json,
        {"project_id", "status_id", "assignee_id", "department_id", "task_type_id", "entity_id", "limit", "offset"}
    );
    out_arg.project_id_     = require_uuid(in_json, "project_id");
    out_arg.status_id_     = optional_uuid(in_json, "status_id");
    out_arg.assignee_id_   = optional_uuid(in_json, "assignee_id");
    out_arg.department_id_ = optional_uuid(in_json, "department_id");
    out_arg.task_type_id_  = optional_uuid(in_json, "task_type_id");
    out_arg.entity_id_     = optional_uuid(in_json, "entity_id");
    out_arg.limit_         = pagination_value(in_json, "limit", 20, 1, 100);
    out_arg.offset_        = pagination_value(in_json, "offset", 0, 0, 1'000'000);
  }
};

struct get_task_detail_arg_t {
  uuid task_id_{};

  friend void from_json(const json& in_json, get_task_detail_arg_t& out_arg) {
    require_args_object(in_json);
    check_allowed_keys(in_json, {"task_id"});
    out_arg.task_id_ = require_uuid(in_json, "task_id");
  }
};

struct list_task_comments_arg_t {
  uuid task_id_{};
  std::size_t limit_{20};
  std::size_t offset_{0};

  friend void from_json(const json& in_json, list_task_comments_arg_t& out_arg) {
    require_args_object(in_json);
    check_allowed_keys(in_json, {"task_id", "limit", "offset"});
    out_arg.task_id_ = require_uuid(in_json, "task_id");
    out_arg.limit_   = pagination_value(in_json, "limit", 20, 1, 100);
    out_arg.offset_  = pagination_value(in_json, "offset", 0, 0, 1'000'000);
  }
};

struct list_entities_arg_t {
  uuid project_id_{};
  std::optional<uuid> entity_type_id_{};
  std::optional<uuid> source_id_{};
  std::optional<uuid> parent_id_{};
  std::size_t limit_{20};
  std::size_t offset_{0};

  friend void from_json(const json& in_json, list_entities_arg_t& out_arg) {
    require_args_object(in_json);
    check_allowed_keys(in_json, {"project_id", "entity_type_id", "source_id", "parent_id", "limit", "offset"});
    out_arg.project_id_     = require_uuid(in_json, "project_id");
    out_arg.entity_type_id_ = optional_uuid(in_json, "entity_type_id");
    out_arg.source_id_      = optional_uuid(in_json, "source_id");
    out_arg.parent_id_      = optional_uuid(in_json, "parent_id");
    out_arg.limit_          = pagination_value(in_json, "limit", 20, 1, 100);
    out_arg.offset_         = pagination_value(in_json, "offset", 0, 0, 1'000'000);
  }
};

auto authorized_entity_ids(const sqlite_database& in_sql, const mcp_user_t& in_user) {
  using namespace orm;
  DOODLE_CHICK_HTTP(!in_user.person_.studio_id_.is_nil(), forbidden, "未关联外包工作室");
  return select(in_sql)
      .columns(&outsource_studio_authorization::entity_id_)
      .from<outsource_studio_authorization>()
      .where(c(&outsource_studio_authorization::studio_id_) == in_user.person_.studio_id_);
}

auto visible_entity_filter(const sqlite_database& in_sql, const mcp_user_t& in_user) {
  using namespace orm;
  dynamic_column_operations l_filter{};
  if (in_user.is_outsourcer())
    l_filter.add_condition(c(&entity::uuid_id_).in(authorized_entity_ids(in_sql, in_user)));
  return l_filter;
}

task load_visible_task(const sqlite_database& in_sql, const mcp_user_t& in_user, const uuid& in_task_id) {
  using namespace orm;
  auto l_where = visible_entity_filter(in_sql, in_user);
  l_where.add_condition(c(&task::uuid_id_) == in_task_id);
  l_where.add_condition(c(&entity::project_id_) == c(&task::project_id_));
  auto l_task = select(in_sql)
                    .columns(object<task>())
                    .from<task>()
                    .join<entity>(&task::entity_id_, &entity::uuid_id_)
                    .where(l_where)()
                    .to_single();
  in_user.check_task_action_access(l_task);
  return l_task;
}

json list_projects_impl(mcp_user_t& in_user) {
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

json get_project_options_impl(mcp_user_t& in_user, const get_project_options_arg_t& in_arg) {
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

json search_project_impl(mcp_user_t& in_user, const search_project_arg_t& in_arg) {
  const auto l_project_id = in_arg.project_id_;
  const auto l_query      = in_arg.query_;
  const auto l_limit      = in_arg.limit_;
  const auto l_offset     = in_arg.offset_;
  in_user.check_not_outsourcer();
  in_user.check_in_project(l_project_id);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  l_sql.get_by_uuid<project>(l_project_id);

  auto l_rows = select(l_sql)
                    .columns(object<entity_fts>())
                    .from<entity_fts>()
                    .where(
                        c(any_column<entity_fts>()).match(l_query) && c(&entity_fts::project_id_) == l_project_id
                    )
                    .order_by(rank())
                    .offset(l_offset)
                    .limit(l_limit + 1)
                    ()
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

json list_tasks_impl(mcp_user_t& in_user, const list_tasks_arg_t& in_arg) {
  const auto l_project_id    = in_arg.project_id_;
  const auto l_status_id     = in_arg.status_id_;
  const auto l_assignee_id   = in_arg.assignee_id_;
  const auto l_department_id = in_arg.department_id_;
  const auto l_task_type_id  = in_arg.task_type_id_;
  const auto l_entity_id     = in_arg.entity_id_;
  const auto l_limit         = in_arg.limit_;
  const auto l_offset        = in_arg.offset_;
  in_user.check_in_project(l_project_id);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  l_sql.get_by_uuid<project>(l_project_id);

  auto l_where = visible_entity_filter(l_sql, in_user);
  l_where.add_condition(c(&task::project_id_) == l_project_id);
  l_where.add_condition(c(&entity::project_id_) == l_project_id);
  if (l_status_id) l_where.add_condition(c(&task::task_status_id_) == *l_status_id);
  if (l_task_type_id) l_where.add_condition(c(&task::task_type_id_) == *l_task_type_id);
  if (l_entity_id) l_where.add_condition(c(&task::entity_id_) == *l_entity_id);
  if (l_department_id) l_where.add_condition(c(&task_type::department_id_) == *l_department_id);
  if (l_assignee_id)
    l_where.add_condition(
        c(&task::uuid_id_)
            .in(select(l_sql)
                    .columns(&assignees_table::task_id_)
                    .from<assignees_table>()
                    .where(c(&assignees_table::person_id_) == *l_assignee_id))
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
    l_item["id"]                   = l_task.uuid_id_;
    l_item["name"]                 = l_task.name_;
    l_item["description"]          = truncate_text(l_task.description_, 500);
    l_item["project_id"]           = l_task.project_id_;
    l_item["entity_id"]            = l_task.entity_id_;
    l_item["entity_name"]          = l_entity_name;
    l_item["entity_type_name"]     = l_entity_type_name;
    l_item["task_type_id"]         = l_task.task_type_id_;
    l_item["task_type_name"]       = l_type_name;
    l_item["task_type_color"]      = l_type_color;
    l_item["task_status_id"]       = l_task.task_status_id_;
    l_item["task_status_name"]     = l_status_name;
    l_item["task_status_short_name"] = l_status_short_name;
    l_item["task_status_color"]    = l_status_color;
    l_item["assigner_id"]          = l_task.assigner_id_;
    l_item["priority"]             = l_task.priority_;
    l_item["difficulty"]           = l_task.difficulty_;
    l_item["duration"]             = l_task.duration_;
    l_item["estimation"]           = l_task.estimation_;
    l_item["completion_rate"]      = l_task.completion_rate_;
    l_item["retake_count"]         = l_task.retake_count_;
    l_item["start_date"]           = l_task.start_date_;
    l_item["due_date"]             = l_task.due_date_;
    l_item["done_date"]            = l_task.done_date_;
    l_item["last_comment_date"]    = l_task.last_comment_date_;
    l_item["last_preview_file_id"] = l_task.last_preview_file_id_;
    l_item["created_at"]           = l_task.created_at_;
    l_item["updated_at"]           = l_task.updated_at_;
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

json get_task_detail_impl(mcp_user_t& in_user, const get_task_detail_arg_t& in_arg) {
  const auto l_task_id = in_arg.task_id_;
  auto l_sql           = get_sqlite_database();
  using namespace orm;
  const auto l_task = load_visible_task(l_sql, in_user, l_task_id);
  const auto l_status = l_sql.get_by_uuid<task_status>(l_task.task_status_id_);
  const auto l_type   = l_sql.get_by_uuid<task_type>(l_task.task_type_id_);
  const auto l_entity = l_sql.get_by_uuid<entity>(l_task.entity_id_);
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
      select(l_sql)
          .columns(count(&comment::uuid_id_))
          .from<comment>()
          .where(c(&comment::task_id_) == l_task_id)()
          .to_single();
  const auto l_preview_count =
      select(l_sql)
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

json list_task_comments_impl(mcp_user_t& in_user, const list_task_comments_arg_t& in_arg) {
  const auto l_task_id = in_arg.task_id_;
  const auto l_limit   = in_arg.limit_;
  const auto l_offset  = in_arg.offset_;
  auto l_sql           = get_sqlite_database();
  using namespace orm;
  load_visible_task(l_sql, in_user, l_task_id);

  auto l_comments = select(l_sql)
                        .columns(object<comment>())
                        .from<comment>()
                        .where(c(&comment::task_id_) == l_task_id)
                        .order_by(&comment::created_at_, false)
                        .offset(l_offset)
                        .limit(l_limit + 1)
                        ()
                        .to_vector<comment>();
  const bool l_has_more = l_comments.size() > l_limit;
  if (l_has_more) l_comments.resize(l_limit);

  std::vector<uuid> l_person_ids{};
  std::vector<uuid> l_comment_ids{};
  for (const auto& l_comment : l_comments) {
    if (!l_comment.person_id_.is_nil()) l_person_ids.push_back(l_comment.person_id_);
    l_comment_ids.push_back(l_comment.uuid_id_);
  }
  std::ranges::sort(l_person_ids);
  l_person_ids.erase(std::unique(l_person_ids.begin(), l_person_ids.end()), l_person_ids.end());

  std::map<uuid, person> l_person_map{};
  if (!l_person_ids.empty()) {
    for (auto& l_person :
         select(l_sql)
             .columns(object<person>())
             .from<person>()
             .where(c(&person::uuid_id_).in(l_person_ids))()
             .to_vector<person>()) {
      l_person_map[l_person.uuid_id_] = std::move(l_person);
    }
  }

  std::map<uuid, std::vector<json>> l_previews{};
  if (!l_comment_ids.empty()) {
    for (auto&& [l_preview_id, l_revision, l_extension, l_original_name, l_status, l_comment_id] :
         select(l_sql)
             .columns(
                 &preview_file::uuid_id_, &preview_file::revision_, &preview_file::extension_,
                 &preview_file::original_name_, &preview_file::status_, &comment_preview_link::comment_id_
             )
             .from<preview_file>()
             .join<comment_preview_link>(&preview_file::uuid_id_, &comment_preview_link::preview_file_id_)
             .where(c(&comment_preview_link::comment_id_).in(l_comment_ids) && c(&preview_file::task_id_) == l_task_id)()) {
      l_previews[l_comment_id].push_back(
          json{{"id", l_preview_id},
               {"revision", l_revision},
               {"extension", l_extension},
               {"original_name", l_original_name},
               {"status", l_status}}
      );
    }
  }

  json l_items = json::array();
  for (const auto& l_comment : l_comments) {
    json l_item             = json::object();
    l_item["id"]            = l_comment.uuid_id_;
    l_item["task_id"]       = l_comment.task_id_;
    l_item["text"]          = truncate_text(l_comment.text_, 4000);
    l_item["created_at"]    = l_comment.created_at_;
    l_item["updated_at"]    = l_comment.updated_at_;
    l_item["pinned"]        = l_comment.pinned_;
    l_item["person_id"]     = l_comment.person_id_;
    l_item["task_status_id"] = l_comment.task_status_id_;
    if (l_person_map.contains(l_comment.person_id_)) {
      const auto& l_person = l_person_map.at(l_comment.person_id_);
      l_item["author"]     = json{
          {"id", l_person.uuid_id_}, {"name", l_person.get_full_name()}, {"has_avatar", l_person.has_avatar_}
      };
    } else {
      l_item["author"] = nullptr;
    }
    l_item["previews"] = l_previews[l_comment.uuid_id_];
    l_items.push_back(std::move(l_item));
  }
  return json{
      {"items", std::move(l_items)},
      {"offset", l_offset},
      {"limit", l_limit},
      {"has_more", l_has_more},
  };
}

json list_entities_impl(mcp_user_t& in_user, const list_entities_arg_t& in_arg) {
  const auto l_project_id     = in_arg.project_id_;
  const auto l_entity_type_id = in_arg.entity_type_id_;
  const auto l_source_id      = in_arg.source_id_;
  const auto l_parent_id      = in_arg.parent_id_;
  const auto l_limit          = in_arg.limit_;
  const auto l_offset         = in_arg.offset_;
  in_user.check_in_project(l_project_id);
  auto l_sql = get_sqlite_database();
  using namespace orm;
  l_sql.get_by_uuid<project>(l_project_id);

  auto l_where = visible_entity_filter(l_sql, in_user);
  l_where.add_condition(c(&entity::project_id_) == l_project_id);
  if (l_entity_type_id) l_where.add_condition(c(&entity::entity_type_id_) == *l_entity_type_id);
  if (l_source_id) l_where.add_condition(c(&entity::source_id_) == *l_source_id);
  if (l_parent_id) l_where.add_condition(c(&entity::parent_id_) == *l_parent_id);

  std::vector<std::pair<uuid, json>> l_rows{};
  for (auto&& [l_entity, l_type_name, l_type_short_name] :
       select(l_sql)
           .columns(object<entity>(), &asset_type::name_, &asset_type::short_name_)
           .from<entity>()
           .join<asset_type>(&entity::entity_type_id_, &asset_type::uuid_id_)
           .where(l_where)
           .order_by(&asset_type::name_)
           .order_by(&entity::name_)
           .offset(l_offset)
           .limit(l_limit + 1)()) {
    json l_item = json::object();
    l_item["id"]                 = l_entity.uuid_id_;
    l_item["name"]               = l_entity.name_;
    l_item["code"]               = l_entity.code_;
    l_item["description"]        = truncate_text(l_entity.description_, 500);
    l_item["status"]             = l_entity.status_;
    l_item["canceled"]           = l_entity.canceled_;
    l_item["is_shared"]          = l_entity.is_shared_;
    l_item["nb_frames"]          = l_entity.nb_frames_;
    l_item["project_id"]         = l_entity.project_id_;
    l_item["entity_type_id"]     = l_entity.entity_type_id_;
    l_item["entity_type_name"]   = l_type_name;
    l_item["entity_type_short_name"] = l_type_short_name;
    l_item["parent_id"]          = l_entity.parent_id_;
    l_item["source_id"]          = l_entity.source_id_;
    l_item["preview_file_id"]    = l_entity.preview_file_id_;
    l_rows.emplace_back(l_entity.uuid_id_, std::move(l_item));
  }
  const bool l_has_more = l_rows.size() > l_limit;
  if (l_has_more) l_rows.resize(l_limit);

  json l_items = json::array();
  for (auto& l_row : l_rows) l_items.push_back(std::move(l_row.second));
  return json{
      {"items", std::move(l_items)},
      {"offset", l_offset},
      {"limit", l_limit},
      {"has_more", l_has_more},
  };
}

json uuid_property(std::string in_description) {
  return json{{"type", "string"}, {"description", std::move(in_description)}};
}

json pagination_properties(std::size_t in_default_limit, std::size_t in_max_limit) {
  return json{
      {"limit",
       {{"type", "integer"},
        {"minimum", 1},
        {"maximum", in_max_limit},
        {"default", in_default_limit},
        {"description", "返回条数上限"}}},
      {"offset",
       {{"type", "integer"},
        {"minimum", 0},
        {"maximum", 1'000'000},
        {"default", 0},
        {"description", "分页偏移量"}}},
  };
}

void add_pagination_properties(json& io_properties, std::size_t in_default_limit, std::size_t in_max_limit) {
  io_properties.update(pagination_properties(in_default_limit, in_max_limit));
}

json make_input_schema(json in_properties, std::vector<std::string> in_required = {}) {
  json l_schema                = json::object();
  l_schema["type"]             = "object";
  l_schema["properties"]       = std::move(in_properties);
  if (!in_required.empty()) l_schema["required"] = std::move(in_required);
  l_schema["additionalProperties"] = false;
  return l_schema;
}

json get_project_options_input_schema() {
  json l_properties          = json::object();
  l_properties["project_id"] = uuid_property("项目 UUID，可从 list_projects 获取");
  return make_input_schema(std::move(l_properties), {"project_id"});
}

json search_project_input_schema() {
  json l_properties          = json::object();
  l_properties["project_id"] = uuid_property("项目 UUID");
  l_properties["query"]      = json{{"type", "string"}, {"description", "全文搜索关键词"}};
  add_pagination_properties(l_properties, 10, 50);
  return make_input_schema(std::move(l_properties), {"project_id", "query"});
}

json list_tasks_input_schema() {
  json l_properties             = json::object();
  l_properties["project_id"]    = uuid_property("项目 UUID");
  l_properties["status_id"]     = uuid_property("可选，任务状态 UUID，可从 get_project_options 获取");
  l_properties["assignee_id"]   = uuid_property("可选，负责人 UUID，可从 get_project_options 的 members 获取");
  l_properties["department_id"] = uuid_property("可选，部门 UUID，按任务类型所属部门过滤");
  l_properties["task_type_id"]  = uuid_property("可选，任务类型 UUID");
  l_properties["entity_id"]     = uuid_property("可选，实体 UUID");
  add_pagination_properties(l_properties, 20, 100);
  return make_input_schema(std::move(l_properties), {"project_id"});
}

json get_task_detail_input_schema() {
  json l_properties       = json::object();
  l_properties["task_id"] = uuid_property("任务 UUID");
  return make_input_schema(std::move(l_properties), {"task_id"});
}

json list_task_comments_input_schema() {
  json l_properties       = json::object();
  l_properties["task_id"] = uuid_property("任务 UUID");
  add_pagination_properties(l_properties, 20, 100);
  return make_input_schema(std::move(l_properties), {"task_id"});
}

json list_entities_input_schema() {
  json l_properties              = json::object();
  l_properties["project_id"]     = uuid_property("项目 UUID");
  l_properties["entity_type_id"] = uuid_property("可选，实体类型 UUID，可从 get_project_options 的 asset_types 获取");
  l_properties["source_id"]      = uuid_property("可选，来源 UUID（如镜头所属剧集）");
  l_properties["parent_id"]      = uuid_property("可选，父级实体 UUID");
  add_pagination_properties(l_properties, 20, 100);
  return make_input_schema(std::move(l_properties), {"project_id"});
}

class list_projects_tool : public mcp_tool_template<list_projects_tool> {
 public:
  using base_type = mcp_tool_template<list_projects_tool>;
  list_projects_tool()
      : base_type(mcp_tool_meta_t{
            .name_         = "list_projects",
            .title_        = "列出项目",
            .description_  = "列出当前登录用户可访问的 Doodle 项目摘要。",
            .input_schema_ = make_input_schema(json::object()),
        }) {}
  json call_impl(mcp_user_t& in_user) { return list_projects_impl(in_user); }
};

class get_project_options_tool : public mcp_tool_template<get_project_options_tool> {
 public:
  using base_type = mcp_tool_template<get_project_options_tool>;
  get_project_options_tool()
      : base_type(mcp_tool_meta_t{
            .name_         = "get_project_options",
            .title_        = "获取项目筛选选项",
            .description_  = "获取指定项目的任务状态、任务类型、资产类型和项目成员列表，用于构造其他查询工具的参数。",
            .input_schema_ = get_project_options_input_schema(),
        }) {}
  json call_impl(mcp_user_t& in_user, const get_project_options_arg_t& in_arg) {
    return get_project_options_impl(in_user, in_arg);
  }
};

class search_project_tool : public mcp_tool_template<search_project_tool> {
 public:
  using base_type = mcp_tool_template<search_project_tool>;
  search_project_tool()
      : base_type(mcp_tool_meta_t{
            .name_         = "search_project",
            .title_        = "搜索项目实体",
            .description_  = "在指定项目内按关键词搜索实体（资产、镜头等），返回命中的实体摘要。",
            .input_schema_ = search_project_input_schema(),
        }) {}
  json call_impl(mcp_user_t& in_user, const search_project_arg_t& in_arg) {
    return search_project_impl(in_user, in_arg);
  }
};

class list_tasks_tool : public mcp_tool_template<list_tasks_tool> {
 public:
  using base_type = mcp_tool_template<list_tasks_tool>;
  list_tasks_tool()
      : base_type(mcp_tool_meta_t{
            .name_         = "list_tasks",
            .title_        = "列出项目任务",
            .description_  = "按项目及可选条件过滤任务列表，返回紧凑的任务摘要和分页信息。",
            .input_schema_ = list_tasks_input_schema(),
        }) {}
  json call_impl(mcp_user_t& in_user, const list_tasks_arg_t& in_arg) {
    return list_tasks_impl(in_user, in_arg);
  }
};

class get_task_detail_tool : public mcp_tool_template<get_task_detail_tool> {
 public:
  using base_type = mcp_tool_template<get_task_detail_tool>;
  get_task_detail_tool()
      : base_type(mcp_tool_meta_t{
            .name_         = "get_task_detail",
            .title_        = "获取任务详情",
            .description_  = "获取指定任务的详情，包括状态、类型、所属实体、负责人、评论数和预览文件数。",
            .input_schema_ = get_task_detail_input_schema(),
        }) {}
  json call_impl(mcp_user_t& in_user, const get_task_detail_arg_t& in_arg) {
    return get_task_detail_impl(in_user, in_arg);
  }
};

class list_task_comments_tool : public mcp_tool_template<list_task_comments_tool> {
 public:
  using base_type = mcp_tool_template<list_task_comments_tool>;
  list_task_comments_tool()
      : base_type(mcp_tool_meta_t{
            .name_         = "list_task_comments",
            .title_        = "列出任务评论",
            .description_  = "按创建时间倒序列出指定任务的评论，包含作者和关联预览文件摘要。",
            .input_schema_ = list_task_comments_input_schema(),
        }) {}
  json call_impl(mcp_user_t& in_user, const list_task_comments_arg_t& in_arg) {
    return list_task_comments_impl(in_user, in_arg);
  }
};

class list_entities_tool : public mcp_tool_template<list_entities_tool> {
 public:
  using base_type = mcp_tool_template<list_entities_tool>;
  list_entities_tool()
      : base_type(mcp_tool_meta_t{
            .name_         = "list_entities",
            .title_        = "列出项目实体",
            .description_  = "列出指定项目中的镜头、资产、角色等实体摘要，可按实体类型、来源或父级过滤。",
            .input_schema_ = list_entities_input_schema(),
        }) {}
  json call_impl(mcp_user_t& in_user, const list_entities_arg_t& in_arg) {
    return list_entities_impl(in_user, in_arg);
  }
};

}  // namespace

void register_query_tools(tool_registry& io_registry) {
  io_registry.add<list_projects_tool>();
  io_registry.add<get_project_options_tool>();
  io_registry.add<search_project_tool>();
  io_registry.add<list_tasks_tool>();
  io_registry.add<get_task_detail_tool>();
  io_registry.add<list_task_comments_tool>();
  io_registry.add<list_entities_tool>();
}

}  // namespace doodle::mcp
