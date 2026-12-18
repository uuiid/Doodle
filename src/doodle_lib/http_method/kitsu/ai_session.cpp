#include <doodle_core/metadata/ai_session.h>
#include <doodle_core/metadata/entity.h>
#include <doodle_core/metadata/person.h>

#include <doodle_lib/core/http/http_function.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/http_method/http_jwt_fun.h>
#include <doodle_lib/http_method/kitsu.h>
#include <doodle_lib/http_method/kitsu/ai_session.h>
#include <doodle_lib/sqlite_orm/orm/orm.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include "core/global_function.h"

#include <memory>

namespace doodle::http {

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(ai_entity_session_route, post) {
  auto l_sql    = get_sqlite_database();
  auto l_entity = l_sql.get_by_uuid<entity>(id_);
  person_.check_project_access(l_entity.project_id_);

  auto l_json = in_handle->get_json();
  ai_session l_session{};
  l_json.get_to(l_session);
  l_session.entity_id_  = id_;
  l_session.created_by_ = person_.person_.uuid_id_;
  if (l_session.title_.empty()) l_session.title_ = l_entity.name_;

  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  l_sqls.emplace_back(insert(l_sql).into<ai_session>().values(l_session));
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_session));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(ai_entity_session_route, get) {
  auto l_sql    = get_sqlite_database();
  auto l_entity = l_sql.get_by_uuid<entity>(id_);
  person_.check_project_access(l_entity.project_id_);

  using namespace orm;
  auto l_sessions = select(l_sql)
                        .columns(object<ai_session>())
                        .from<ai_session>()
                        .where(c(&ai_session::entity_id_) == id_)
                        .order_by(&ai_session::id_, false)()
                        .to_vector();
  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_sessions));
}

}  // namespace doodle::http
