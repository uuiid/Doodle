#include "doodle_core/doodle_core_fwd.h"
#include <doodle_core/metadata/entity.h>
#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/seedance2/ai_episode.h>
#include <doodle_core/metadata/seedance2/infinite_canvas.h>
#include <doodle_core/metadata/seedance2/subproject.h>

#include <doodle_lib/http_method/seedance2/reg.h>
#include <doodle_lib/sqlite_orm/orm/orm.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include "core/global_function.h"
#include "reg.h"

namespace doodle::http {
namespace sd2 = doodle::seedance2;

// /api/seedance2/subproject/{subproject_id}/episodes
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_episode, get) {
  person_.check_subproject_access(subproject_id_);

  auto l_sql = get_sqlite_database();
  using namespace orm;
  auto l_result = select(l_sql)
                      .columns(object<sd2::ai_episode>(), object<entity>())
                      .from<sd2::ai_episode>()
                      .join<entity>(&sd2::ai_episode::entity_id_, &entity::uuid_id_)
                      .where(c(&sd2::ai_episode::subproject_id_) == subproject_id_)
                      .order_by(&entity::name_)()
                      .to_vector();
  auto l_json = nlohmann::json::array();
  for (auto&& [l_episode, l_entity] : l_result) {
    nlohmann::json l_item = l_episode;
    l_item["name"]        = l_entity.name_;
    l_item["description"] = l_entity.description_;
    l_json.push_back(std::move(l_item));
  }
  co_return std::make_unique<http_body_json_t>(std::move(l_json));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_episode, post) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql        = get_sqlite_database();
  auto l_json       = in_handle->get_json();
  auto l_subproject = l_sql.get_by_uuid<subproject>(subproject_id_);

  using namespace orm;
  auto l_entity = std::make_shared<entity>();
  if (l_json.contains("entity_id") && !l_json.at("entity_id").get<uuid>().is_nil()) {
    *l_entity = l_sql.get_by_uuid<entity>(l_json.at("entity_id").get<uuid>());
    auto l_entity_type = l_sql.get_by_uuid<asset_type>(l_entity->entity_type_id_);
    DOODLE_CHICK_HTTP(
        l_entity->project_id_ == l_subproject.project_id_ &&
            l_entity_type.entity_category_ == entity_category::episode,
        bad_request, "集数实体不属于当前项目或类型不是 Sequence"
    );
  } else {
    auto l_name = l_json.at("name").get<std::string>();
    auto l_find = select(l_sql)
                      .columns(object<entity>())
                      .from<entity>()
                      .where(c(&entity::project_id_) == l_subproject.project_id_ &&
                             c(&entity::entity_type_id_).in(l_sql.get_entity_type_ids(entity_category::episode)) &&
                             c(&entity::name_) == l_name && c(&entity::parent_id_) == nullptr)()
                      .to_optional();
    if (l_find.has_value()) {
      *l_entity = *l_find;
    } else {
      l_entity->name_           = l_name;
      if (l_json.contains("description") && !l_json.at("description").is_null())
        l_entity->description_ = l_json.at("description").get<std::string>();
      l_entity->project_id_     = l_subproject.project_id_;
      l_entity->entity_type_id_ = asset_type::get_sequence_id();
      l_entity->created_by_     = person_.person_.uuid_id_;
      l_entity->status_         = entity_status::standby;
    }
  }
  auto l_episode = std::make_shared<sd2::ai_episode>();
  l_json.get_to(*l_episode);
  l_episode->subproject_id_ = subproject_id_;
  sql_modify_statement_vector_t l_sqls{};
  if (l_entity->uuid_id_.is_nil()) l_sqls.emplace_back(insert(l_sql).into<entity>().values(*l_entity));
  l_episode->entity_id_ = l_entity->uuid_id_;
  auto l_limit          = std::make_shared<ai_model_authorization>();
  auto l_install_1      = insert(l_sql).into<sd2::ai_episode>().values(*l_episode);
  l_limit->policy_id_   = l_episode->uuid_id_;
  l_limit->model_name_  = "doubao-seedance-2-0-mini-260615";
  l_limit->resolution_  = "480p";
  l_sqls.emplace_back(std::move(l_install_1));
  l_sqls.emplace_back(insert(l_sql).into<ai_model_authorization>().values(*l_limit));
  co_await l_sql.run_sql(std::move(l_sqls));

  nlohmann::json l_result = *l_episode;
  l_result["name"]        = l_entity->name_;
  l_result["description"] = l_entity->description_;
  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

// /api/seedance2/subproject/{subproject_id}/episodes/{episode_id}
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_episode_instance, get) {
  person_.check_subproject_access(subproject_id_);

  auto l_sql     = get_sqlite_database();
  auto l_episode = l_sql.get_by_uuid<sd2::ai_episode>(episode_id_);
  auto l_entity  = l_sql.get_by_uuid<entity>(l_episode.entity_id_);

  using namespace orm;
  auto l_visible   = c(&sd2::infinite_canvas::user_id_) == person_.person_.uuid_id_ ||
                     c(&sd2::infinite_canvas::uuid_id_)
                         .in(select(l_sql)
                                 .columns(&sd2::infinite_canvas_person_link::infinite_canvas_id_)
                                 .from<sd2::infinite_canvas_person_link>()
                                 .where(c(&sd2::infinite_canvas_person_link::person_id_) == person_.person_.uuid_id_));
  auto l_canvases  = select(l_sql)
                         .columns(object<sd2::infinite_canvas>())
                         .from<sd2::infinite_canvas>()
                         .where(l_visible && c(&sd2::infinite_canvas::ai_episode_id_) == episode_id_)()
                         .to_vector();

  auto l_json           = nlohmann::json{};
  l_json                = l_episode;
  l_json["name"]        = l_entity.name_;
  l_json["description"] = l_entity.description_;
  l_json["canvas"]      = l_canvases;

  co_return std::make_unique<http_body_json_t>(std::move(l_json));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_episode_instance, put) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql     = get_sqlite_database();
  auto l_json    = in_handle->get_json();
  auto l_episode = l_sql.get_by_uuid<sd2::ai_episode>(episode_id_);

  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  if (l_json.contains("name") || l_json.contains("description")) {
    auto l_update = update(l_sql).from<entity>();
    if (l_json.contains("name")) l_update.set(c(&entity::name_) = l_json.at("name").get<std::string>());
    if (l_json.contains("description"))
      l_update.set(c(&entity::description_) = l_json.at("description").get<std::string>());
    l_update.where(c(&entity::uuid_id_) == l_episode.entity_id_);
    l_sqls.emplace_back(std::move(l_update));
  }
  if (l_json.contains("limit_count")) {
    auto l_update = update(l_sql).from<sd2::ai_episode>().set_from_ref<sd2::ai_episode>(l_json).where(
        c(&sd2::ai_episode::uuid_id_) == episode_id_
    );
    l_sqls.emplace_back(std::move(l_update));
  }
  if (!l_sqls.empty()) co_await l_sql.run_sql(std::move(l_sqls));

  auto l_new_episode      = l_sql.get_by_uuid<sd2::ai_episode>(episode_id_);
  auto l_entity           = l_sql.get_by_uuid<entity>(l_new_episode.entity_id_);
  nlohmann::json l_result = l_new_episode;
  l_result["name"]        = l_entity.name_;
  l_result["description"] = l_entity.description_;
  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_episode_instance, delete_) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql = get_sqlite_database();
  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  l_sqls.emplace_back(delete_from(l_sql).from<sd2::ai_episode>().where(c(&sd2::ai_episode::uuid_id_) == episode_id_));
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>(nlohmann::json{{"episode_id", episode_id_}});
}

// /api/seedance2/subproject/{subproject_id}/episodes/{episode_id}/model-resolution-limit
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_episode_model_resolution_limit, get) {
  person_.check_subproject_access(subproject_id_);

  auto l_sql = get_sqlite_database();
  using namespace orm;
  auto l_result = select(l_sql)
                      .columns(object<ai_model_authorization>())
                      .from<ai_model_authorization>()
                      .where(c(&ai_model_authorization::policy_id_) == episode_id_)()
                      .to_vector();
  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_ai_episode_model_resolution_limit, post) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql              = get_sqlite_database();
  auto l_json             = in_handle->get_json();

  auto l_limit            = std::make_shared<ai_model_authorization>();
  l_limit->policy_id_ = episode_id_;
  l_json.get_to(*l_limit);

  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  l_sqls.emplace_back(insert(l_sql).into<ai_model_authorization>().values(*l_limit));
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = *l_limit));
}

// /api/seedance2/subproject/{subproject_id}/model-resolution-limit/{limit_id}
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_subproject_model_resolution_limit_instance, delete_) {
  person_.check_manager();
  person_.check_not_outsourcer();
  auto l_sql = get_sqlite_database();
  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  l_sqls.emplace_back(delete_from(l_sql).from<ai_model_authorization>().where(
      c(&ai_model_authorization::uuid_id_) == limit_id_
  ));
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>(nlohmann::json{{"limit_id", limit_id_}});
}

}  // namespace doodle::http
