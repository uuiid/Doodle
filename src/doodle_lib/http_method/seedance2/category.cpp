#include "doodle_core/doodle_core_fwd.h"
#include <doodle_core/metadata/entity.h>
#include <doodle_core/metadata/seedance2/subproject_directory.h>
#include <doodle_core/metadata/seedance2/ai_generate_entity.h>
#include <doodle_core/metadata/seedance2/media_file.h>

#include <doodle_lib/http_method/seedance2/reg.h>
#include <doodle_lib/sqlite_orm/orm/orm.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include "core/global_function.h"
#include "reg.h"
#include <memory>

namespace doodle::http {
namespace sd2 = doodle::seedance2;

namespace {
subproject_directory get_category_in_subproject(const uuid& in_subproject_id, const uuid& in_category_id) {
  auto l_category = get_sqlite_database().get_by_uuid<subproject_directory>(in_category_id);
  DOODLE_CHICK_HTTP(l_category.subproject_id_ == in_subproject_id, not_found, "类别不存在");
  return l_category;
}

void check_parent_ok(const subproject_directory& in_self, const uuid& in_parent_id) {
  if (in_parent_id.is_nil()) return;
  DOODLE_CHICK_HTTP(in_parent_id != in_self.uuid_id_, bad_request, "类别不能以自身为上级");

  auto l_sql       = get_sqlite_database();
  auto l_parent    = get_category_in_subproject(in_self.subproject_id_, in_parent_id);
  DOODLE_CHICK_HTTP(l_parent.type_ == in_self.type_, bad_request, "上级类别与自身类型不一致");

  auto l_cursor = l_parent.parent_id_;
  while (!l_cursor.is_nil()) {
    DOODLE_CHICK_HTTP(l_cursor != in_self.uuid_id_, bad_request, "上级类别不能是自身的下级类别");
    l_cursor = l_sql.get_by_uuid<subproject_directory>(l_cursor).parent_id_;
  }
}

std::int64_t max_order_in_parent(const uuid& in_subproject_id, const uuid& in_parent_id) {
  using namespace orm;
  auto l_sql = get_sqlite_database();
  auto l_select = select(l_sql).columns(object<subproject_directory>()).from<subproject_directory>();
  if (in_parent_id.is_nil())
    l_select.where(
        c(&subproject_directory::subproject_id_) == in_subproject_id && c(&subproject_directory::parent_id_) == nullptr
    );
  else
    l_select.where(
        c(&subproject_directory::subproject_id_) == in_subproject_id && c(&subproject_directory::parent_id_) == in_parent_id
    );
  auto l_max_order = l_select.order_by(&subproject_directory::order_, false).limit(1)().to_vector();
  if (l_max_order.empty()) return -1;
  return l_max_order.front().order_;
}
}  // namespace

// /api/seedance2/subproject/{subproject_id}/category
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_category, get) {
  person_.check_subproject_access(subproject_id_);

  auto l_sql = get_sqlite_database();
  using namespace orm;
  auto l_result = select(l_sql)
                      .columns(object<subproject_directory>())
                      .from<subproject_directory>()
                      .where(c(&subproject_directory::subproject_id_) == subproject_id_)
                      .order_by(&subproject_directory::order_)
                      .order_by(&subproject_directory::id_)()
                      .to_vector();
  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_category, post) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql      = get_sqlite_database();
  auto l_json     = in_handle->get_json();

  auto l_category            = std::make_shared<subproject_directory>();
  l_json.get_to(*l_category);
  l_category->subproject_id_ = subproject_id_;
  check_parent_ok(*l_category, l_category->parent_id_);
  if (!l_json.contains("order"))
    l_category->order_ = max_order_in_parent(subproject_id_, l_category->parent_id_) + 1;

  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  l_sqls.emplace_back(insert(l_sql).into<subproject_directory>().values(*l_category));
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = *l_category));
}

// /api/seedance2/subproject/{subproject_id}/category/{category_id}
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_category_instance, get) {
  person_.check_subproject_access(subproject_id_);

  auto l_category = get_category_in_subproject(subproject_id_, category_id_);

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_category));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_category_instance, put) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql  = get_sqlite_database();
  auto l_json = in_handle->get_json();
  auto l_old  = get_category_in_subproject(subproject_id_, category_id_);
  l_json.erase("subproject_id");

  if (l_json.contains("parent_id")) {
    auto l_new = l_old;
    l_json.at("parent_id").get_to(l_new.parent_id_);
    check_parent_ok(l_new, l_new.parent_id_);
  }

  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  auto l_update = update(l_sql).from<subproject_directory>().set_from_ref<subproject_directory>(l_json).where(
      c(&subproject_directory::uuid_id_) == category_id_
  );
  l_sqls.emplace_back(std::move(l_update));
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_sql.get_by_uuid<subproject_directory>(category_id_)));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_category_instance, delete_) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql = get_sqlite_database();
  get_category_in_subproject(subproject_id_, category_id_);
  using namespace orm;
  auto l_child = select(l_sql)
                     .columns(object<subproject_directory>())
                     .from<subproject_directory>()
                     .where(c(&subproject_directory::parent_id_) == category_id_)
                     .limit(1)()
                     .to_vector();
  DOODLE_CHICK_HTTP(l_child.empty(), conflict, "类别下仍有子类别, 请先删除子类别");

  sql_modify_statement_vector_t l_sqls{};
  l_sqls.emplace_back(
      delete_from(l_sql).from<subproject_directory>().where(c(&subproject_directory::uuid_id_) == category_id_)
  );
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>(nlohmann::json{{"category_id", category_id_}});
}

// /api/seedance2/subproject/{subproject_id}/category/{category_id}/entity
namespace {
struct category_entity_with_preview_file : public sd2::ai_generate_entity {
  entity linked_entity_;
  media_file preview_;
  explicit category_entity_with_preview_file(
      const sd2::ai_generate_entity& in_entity, const entity& in_linked, const media_file& in_preview
  )
      : sd2::ai_generate_entity(in_entity), linked_entity_(in_linked), preview_(in_preview) {}
  // to  json
  friend void to_json(nlohmann::json& j, const category_entity_with_preview_file& p) {
    to_json(j, static_cast<const sd2::ai_generate_entity&>(p));
    j["name"]            = p.linked_entity_.name_;
    j["description"]     = p.linked_entity_.description_;
    j["project_uuid_id"] = p.linked_entity_.project_id_;
    if (!p.preview_.uuid_id_.is_nil()) j["preview"] = p.preview_;
  }
};
}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_category_entity, get) {
  person_.check_subproject_access(subproject_id_);
  get_category_in_subproject(subproject_id_, category_id_);

  auto l_sql = get_sqlite_database();
  using namespace orm;
  auto l_result = select(l_sql)
                      .columns(object<sd2::ai_generate_entity>(), object<entity>(), object<media_file>())
                      .from<sd2::ai_generate_entity>()
                      .join<entity>(&sd2::ai_generate_entity::entity_id_, &entity::uuid_id_)
                      .left_outer_join<media_file>(
                          &sd2::ai_generate_entity::preview_file_, &media_file::uuid_id_
                      )
                      .where(c(&sd2::ai_generate_entity::ai_category_id_) == category_id_)()
                      .to_vector<category_entity_with_preview_file>();
  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result));
}

// /api/seedance2/subproject/{subproject_id}/category/{category_id}/child
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_category_child, get) {
  person_.check_subproject_access(subproject_id_);
  get_category_in_subproject(subproject_id_, category_id_);

  auto l_sql = get_sqlite_database();
  using namespace orm;
  auto l_result = select(l_sql)
                      .columns(object<subproject_directory>())
                      .from<subproject_directory>()
                      .where(c(&subproject_directory::parent_id_) == category_id_)
                      .order_by(&subproject_directory::order_)
                      .order_by(&subproject_directory::id_)()
                      .to_vector();
  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result));
}

}  // namespace doodle::http
