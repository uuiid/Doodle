#include "reg.h"

#include <doodle_core/metadata/comment.h>
#include <doodle_core/metadata/preview_file.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>

#include "query_common.h"
#include <algorithm>
#include <map>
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

json list_task_comments_tool::call_impl(const mcp_user_t& in_user, const list_task_comments_arg& in_arg) const {
  const auto l_task_id           = in_arg.task_id_;
  const auto& [l_limit, l_offset] = in_arg.page_;
  auto l_sql = get_sqlite_database();
  using namespace orm;
  load_visible_task(l_sql, in_user, l_task_id);

  auto l_comments = select(l_sql)
                        .columns(object<comment>())
                        .from<comment>()
                        .where(c(&comment::task_id_) == l_task_id)
                        .order_by(&comment::created_at_, false)
                        .offset(l_offset)
                        .limit(l_limit + 1)()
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
             .where(
                 c(&comment_preview_link::comment_id_).in(l_comment_ids) && c(&preview_file::task_id_) == l_task_id
             )()) {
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
    json l_item              = json::object();
    l_item["id"]             = l_comment.uuid_id_;
    l_item["task_id"]        = l_comment.task_id_;
    l_item["text"]           = truncate_text(l_comment.text_, 4000);
    l_item["created_at"]     = l_comment.created_at_;
    l_item["updated_at"]     = l_comment.updated_at_;
    l_item["pinned"]         = l_comment.pinned_;
    l_item["person_id"]      = l_comment.person_id_;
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

}

void register_comment_tools(tool_registry& io_registry) { io_registry.add<list_task_comments_tool>(); }

}
