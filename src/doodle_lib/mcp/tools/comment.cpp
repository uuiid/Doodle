#include "reg.h"

#include <doodle_core/metadata/comment.h>
#include <doodle_core/metadata/person.h>
#include <doodle_core/metadata/preview_file.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"
#include <map>
#include <utility>
#include <vector>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

struct list_task_comments_arg {
  static constexpr pagination_option k_page{};
  uuid task_id_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties       = k_page.properties();
    l_properties["task_id"] = uuid_property("任务 UUID");
    return make_input_schema(std::move(l_properties), {"task_id"});
  }

  friend void from_json(const json& in_json, list_task_comments_arg& io_arg) {
    io_arg.task_id_ = require_uuid(in_json, "task_id");
    io_arg.page_    = k_page.parse(in_json);
  }
};

class list_task_comments_tool final : public mcp_tool_template<list_task_comments_tool> {
 public:
  list_task_comments_tool()
      : mcp_tool_template(
            "list_task_comments", "列出任务评论", "按创建时间倒序列出指定任务的评论，包含作者和关联预览文件摘要。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const list_task_comments_arg& in_arg) const;
};

struct list_recent_comments_arg {
  static constexpr pagination_option k_page{};
  uuid project_id_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties          = k_page.properties();
    l_properties["project_id"] = uuid_property("项目 UUID");
    return make_input_schema(std::move(l_properties), {"project_id"});
  }

  friend void from_json(const json& in_json, list_recent_comments_arg& io_arg) {
    io_arg.project_id_ = require_uuid(in_json, "project_id");
    io_arg.page_       = k_page.parse(in_json);
  }
};

class list_recent_comments_tool final : public mcp_tool_template<list_recent_comments_tool> {
 public:
  list_recent_comments_tool()
      : mcp_tool_template(
            "list_recent_comments", "列出项目近期评论",
            "按创建时间倒序列出项目内可见任务的评论，包含任务、实体、作者和关联预览文件摘要。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const list_recent_comments_arg& in_arg) const;
};

json comment_page(
    const sqlite_database& in_sql, const orm::dynamic_column_operations& in_where, const page_arg& in_page,
    bool in_include_context
) {
  using namespace orm;
  const auto& [l_limit, l_offset] = in_page;
  auto l_query = select(in_sql)
                     .columns(
                         &comment::uuid_id_, &comment::task_id_, &comment::text_, &comment::created_at_,
                         &comment::updated_at_, &comment::pinned_, &comment::person_id_, &comment::task_status_id_,
                         &task::project_id_, &task::name_, &entity::uuid_id_, &entity::name_, &person::uuid_id_,
                         &person::first_name_, &person::last_name_, &person::has_avatar_
                     )
                     .from<comment>()
                     .join<task>(&comment::task_id_, &task::uuid_id_)
                     .join<entity>(&task::entity_id_, &entity::uuid_id_)
                     .left_outer_join<person>(&comment::person_id_, &person::uuid_id_)
                     .where(in_where)
                     .order_by(&comment::created_at_, false)
                     .order_by(&comment::uuid_id_, false)
                     .offset(l_offset)
                     .limit(l_limit + 1);

  json l_items = json::array();
  std::vector<uuid> l_comment_ids{};
  std::map<std::pair<uuid, uuid>, std::size_t> l_positions{};
  bool l_has_more{false};
  for (const auto& [l_id, l_task_id, l_text, l_created, l_updated, l_pinned, l_person_id, l_status_id, l_project_id,
                    l_task_name, l_entity_id, l_entity_name, l_author_id, l_first_name, l_last_name, l_has_avatar] :
       l_query()) {
    if (l_items.size() == l_limit) {
      l_has_more = true;
      break;
    }
    json l_item = {
        {"id", l_id},
        {"task_id", l_task_id},
        {"text", truncate_text(l_text, 4000)},
        {"created_at", l_created},
        {"updated_at", l_updated},
        {"pinned", l_pinned},
        {"person_id", l_person_id},
        {"task_status_id", l_status_id},
        {"author", nullptr},
        {"previews", json::array()},
    };
    if (!l_author_id.is_nil()) {
      const person l_author{.first_name_ = l_first_name, .last_name_ = l_last_name};
      l_item["author"] = {{"id", l_author_id}, {"name", l_author.get_full_name()}, {"has_avatar", l_has_avatar}};
    }
    if (in_include_context) {
      l_item["project_id"]  = l_project_id;
      l_item["task_name"]   = l_task_name;
      l_item["entity_id"]   = l_entity_id;
      l_item["entity_name"] = l_entity_name;
    }
    l_comment_ids.push_back(l_id);
    l_positions.emplace(std::pair{l_id, l_task_id}, l_items.size());
    l_items.push_back(std::move(l_item));
  }

  if (!l_comment_ids.empty()) {
    for (const auto& [l_preview_id, l_revision, l_extension, l_original_name, l_status, l_comment_id, l_task_id] :
         select(in_sql)
             .columns(
                 &preview_file::uuid_id_, &preview_file::revision_, &preview_file::extension_,
                 &preview_file::original_name_, &preview_file::status_, &comment_preview_link::comment_id_,
                 &preview_file::task_id_
             )
             .from<preview_file>()
             .join<comment_preview_link>(&preview_file::uuid_id_, &comment_preview_link::preview_file_id_)
             .where(c(&comment_preview_link::comment_id_).in(l_comment_ids))()) {
      const auto l_it = l_positions.find({l_comment_id, l_task_id});
      if (l_it == l_positions.end()) continue;
      l_items[l_it->second]["previews"].push_back(
          json{{"id", l_preview_id},
               {"revision", l_revision},
               {"extension", l_extension},
               {"original_name", l_original_name},
               {"status", l_status}}
      );
    }
  }

  return json{
      {"items", std::move(l_items)},
      {"offset", l_offset},
      {"limit", l_limit},
      {"has_more", l_has_more},
  };
}

json list_task_comments_tool::call_impl(const mcp_user_t& in_user, const list_task_comments_arg& in_arg) const {
  using namespace orm;
  auto l_sql        = get_sqlite_database();
  const auto l_task = load_visible_task(l_sql, in_user, in_arg.task_id_);
  auto l_where      = visible_entity_filter(l_sql, in_user);
  l_where.add_condition(c(&comment::task_id_) == l_task.uuid_id_);
  l_where.add_condition(c(&task::project_id_) == l_task.project_id_);
  l_where.add_condition(c(&entity::project_id_) == l_task.project_id_);
  return comment_page(l_sql, l_where, in_arg.page_, false);
}

json list_recent_comments_tool::call_impl(const mcp_user_t& in_user, const list_recent_comments_arg& in_arg) const {
  auto l_sql = get_sqlite_database();
  return comment_page(l_sql, visible_task_filter(l_sql, in_user, in_arg.project_id_), in_arg.page_, true);
}

}

void register_comment_tools(tool_registry& io_registry) {
  io_registry.add<list_task_comments_tool>();
  io_registry.add<list_recent_comments_tool>();
}

}
