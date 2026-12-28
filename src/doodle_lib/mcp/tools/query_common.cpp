#include "query_common.h"

#include <doodle_core/metadata/studio.h>

namespace doodle::mcp {

std::string truncate_text(const std::string& in_text, std::size_t in_max_bytes) {
  if (in_text.size() <= in_max_bytes) return in_text;
  std::size_t l_len = in_max_bytes;
  while (l_len > 0 && (static_cast<unsigned char>(in_text[l_len]) & 0xC0) == 0x80) --l_len;
  return in_text.substr(0, l_len) + "...";
}

orm::dynamic_column_operations visible_entity_filter(const sqlite_database& in_sql, const mcp_user_t& in_user) {
  using namespace orm;
  dynamic_column_operations l_filter{};
  if (!in_user.is_outsourcer()) return l_filter;
  DOODLE_CHICK_HTTP(!in_user.person_.studio_id_.is_nil(), forbidden, "未关联外包工作室");
  auto l_ids = select(in_sql)
                   .columns(&outsource_studio_authorization::entity_id_)
                   .from<outsource_studio_authorization>()
                   .where(c(&outsource_studio_authorization::studio_id_) == in_user.person_.studio_id_);
  l_filter.add_condition(c(&entity::uuid_id_).in(l_ids));
  return l_filter;
}

orm::dynamic_column_operations visible_task_filter(
    const sqlite_database& in_sql, const mcp_user_t& in_user, const std::optional<uuid>& in_project_id
) {
  using namespace orm;
  auto l_where = visible_entity_filter(in_sql, in_user);
  l_where.add_condition(c(&entity::project_id_) == c(&task::project_id_));
  if (in_project_id) {
    in_user.check_in_project(*in_project_id);
    select(in_sql).columns(&project::id_).from<project>().where(c(&project::uuid_id_) == *in_project_id)().to_single();
    l_where.add_condition(c(&task::project_id_) == *in_project_id);
  } else if (!in_user.is_admin()) {
    auto l_projects = select(in_sql)
                          .columns(&project_person_link::project_id_)
                          .from<project_person_link>()
                          .where(c(&project_person_link::person_id_) == in_user.person_.uuid_id_);
    l_where.add_condition(c(&task::project_id_).in(l_projects));
  }
  return l_where;
}

task load_visible_task(const sqlite_database& in_sql, const mcp_user_t& in_user, const uuid& in_task_id) {
  using namespace orm;
  auto l_where = visible_task_filter(in_sql, in_user, std::nullopt);
  l_where.add_condition(c(&task::uuid_id_) == in_task_id);
  return select(in_sql)
      .columns(object<task>())
      .from<task>()
      .join<entity>(&task::entity_id_, &entity::uuid_id_)
      .where(l_where)()
      .to_single();
}

}
