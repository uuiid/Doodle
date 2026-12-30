#include "doodle_core/doodle_core_fwd.h"
#include "doodle_core/exception/exception.h"
#include "doodle_core/metadata/person.h"
#include <doodle_core/metadata/seedance2/ai_run.h>

#include <doodle_lib/http_method/seedance2/reg.h>
#include <doodle_lib/sqlite_orm/orm/orm.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include "core/global_function.h"
#include "reg.h"
#include <chrono>
#include <fmt/format.h>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace doodle::http {

// 设置当周人员剩余可使用的 token 数量
orm::update_t add_remaining_tokens_for_person(sqlite_database& in_sql, const uuid& in_person, std::int64_t in_tokens) {
  // DOODLE_CHICK(in_tokens != 0, "in_tokens must not be 0");
  if (in_tokens == 0) return orm::update(in_sql).from<person>();
  using namespace orm;

  return orm::update(in_sql)
      .from<person>()
      .set(c(&person::remaining_completion_tokens_) = c(&person::remaining_completion_tokens_) + in_tokens)
      .where(c(&person::uuid_id_) == in_person);
}
std::int64_t get_remaining_tokens_for_person(const sqlite_database& in_sql, const uuid& in_person) {
  using namespace orm;
  return select(in_sql)
      .columns(&person::remaining_completion_tokens_)
      .from<person>()
      .where(c(&person::uuid_id_) == in_person)()
      .to_optional()
      .value_or(0);
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens, get) {
  co_return std::make_unique<http_body_json_t>(nlohmann::json{
      {"remaining_tokens", person_.person_.remaining_completion_tokens_},
      {"remaining_inference_tokens", person_.person_.remaining_inference_tokens_},
  });
}
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens, post) {
  person_.check_admin();
  auto l_json = in_handle->get_json();
  std::int64_t l_remaining_tokens{200'0000};  // 默认值, 如果没有传入 remaining_tokens 字段, 则设置为 2000000
  if (l_json.contains("remaining_tokens")) l_remaining_tokens = l_json.at("remaining_tokens").get<std::int64_t>();
  std::int64_t l_remaining_inference_tokens{200'0000};
  if (l_json.contains("remaining_inference_tokens"))
    l_remaining_inference_tokens = l_json.at("remaining_inference_tokens").get<std::int64_t>();
  auto l_sql = get_sqlite_database();
  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  l_sqls.emplace_back(
      update(l_sql)
          .from<person>()
          .set(
              c(&person::remaining_completion_tokens_) = l_remaining_tokens,
              c(&person::remaining_inference_tokens_)  = l_remaining_inference_tokens
          )
          .where(c(&person::archived_) == false)
  );
  co_await l_sql.run_sql(std::move(l_sqls));
  co_return std::make_unique<http_body_json_t>(nlohmann::json{
      {"remaining_tokens", l_remaining_tokens},
      {"remaining_inference_tokens", l_remaining_inference_tokens},
  });
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_instance, get) {
  person_.check_producer();
  auto l_others_person = get_sqlite_database().get_by_uuid<person>(person_id_);
  co_return std::make_unique<http_body_json_t>(nlohmann::json{
      {"remaining_tokens", l_others_person.remaining_completion_tokens_},
      {"remaining_inference_tokens", l_others_person.remaining_inference_tokens_},
  });
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_instance, put) {
  auto l_sql           = get_sqlite_database();
  auto l_others_person = l_sql.get_by_uuid<person>(person_id_);

  if (person_.person_.role_ == person_role_type::manager) {
    if (!(l_others_person.ai_studio_id_ == person_.person_.ai_studio_id_ && !person_.person_.ai_studio_id_.is_nil()))
      throw_exception(http_request_error{boost::beast::http::status::unauthorized, "权限不足"});
    // 比较两个人的部门是否有重叠
    auto l_common_departments_fun = [](const std::vector<uuid>& a, const std::vector<uuid>& b) {
      for (const auto& dep_a : a)
        for (const auto& dep_b : b)
          if (dep_a == dep_b) return true;
      return false;
    };

    {
      using namespace orm;
      l_others_person.departments_ = select(l_sql)
                                         .columns(&person_department_link::department_id_)
                                         .from<person_department_link>()
                                         .where(c(&person_department_link::person_id_) == l_others_person.uuid_id_)()
                                         .to_vector();
    }

    if (!l_common_departments_fun(person_.person_.departments_, l_others_person.departments_))
      throw_exception(http_request_error{boost::beast::http::status::unauthorized, "权限不足"});
  } else if (person_.person_.role_ == person_role_type::admin || person_.person_.role_ == person_role_type::producer) {
  } else
    throw_exception(http_request_error{boost::beast::http::status::unauthorized, "权限不足"});

  auto l_json = in_handle->get_json();
  if (!l_json.contains("remaining_tokens"))
    throw_exception(http_request_error{boost::beast::http::status::bad_request, "缺少remaining_tokens字段"});

  std::int64_t l_remaining_tokens = l_json.at("remaining_tokens").get<std::int64_t>();
  const bool l_has_inference_tokens = l_json.contains("remaining_inference_tokens");
  std::int64_t l_remaining_inference_tokens = l_others_person.remaining_inference_tokens_;
  if (l_has_inference_tokens)
    l_remaining_inference_tokens = l_json.at("remaining_inference_tokens").get<std::int64_t>();
  using namespace orm;
  sql_modify_statement_vector_t l_sqls{};
  auto l_update = update(l_sql)
                      .from<person>()
                      .where(c(&person::uuid_id_) == l_others_person.uuid_id_);
  bool l_has_update = false;
  if (l_remaining_tokens != 0) {
    l_update.set(c(&person::remaining_completion_tokens_) = l_remaining_tokens);
    l_has_update = true;
  }
  if (l_has_inference_tokens) {
    l_update.set(c(&person::remaining_inference_tokens_) = l_remaining_inference_tokens);
    l_has_update = true;
  }
  if (l_has_update) {
    l_sqls.emplace_back(std::move(l_update));
    co_await l_sql.run_sql(std::move(l_sqls));
  }
  co_return std::make_unique<http_body_json_t>(nlohmann::json{
      {"remaining_tokens", l_remaining_tokens},
      {"remaining_inference_tokens", l_remaining_inference_tokens},
  });
}
namespace {

struct person_token_t {
  uuid person_id_;
  std::int64_t remaining_tokens_;  // 剩余可用token数量
  std::int64_t remaining_inference_tokens_;
                                   // to json
  friend void to_json(nlohmann::json& j, const person_token_t& p) {
    j["person_id"]                  = p.person_id_;
    j["remaining_tokens"]           = p.remaining_tokens_;
    j["remaining_inference_tokens"] = p.remaining_inference_tokens_;
  }
};
}  // namespace
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_all, get) {
  person_.check_producer();
  auto l_sql = get_sqlite_database();
  using namespace orm;

  std::vector<person_token_t> l_result_map;
  for (const auto& [person_id, max_tokens, max_inference_tokens] :
       select(l_sql)
           .columns(
               &person::uuid_id_, &person::remaining_completion_tokens_, &person::remaining_inference_tokens_
           )
           .from<person>()
           .where(c(&person::archived_) == false)()) {
    l_result_map.push_back(person_token_t{person_id, max_tokens, max_inference_tokens});
  }

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result_map));
}

namespace {
auto get_date_person_tokens(const decltype(get_sqlite_database())& in_sql, const chrono::sys_days& in_date) {
  std::map<uuid, person_token> l_token_map;
  std::map<uuid, std::set<uuid>> l_project_map;
  using namespace orm;

  chrono::system_zoned_time l_begin{chrono::current_zone(), chrono::sys_days{in_date}};
  chrono::system_zoned_time l_end{chrono::current_zone(), chrono::sys_days{in_date} + chrono::days{1}};
  for (auto&& [l_user_id, l_tokens, l_type, l_project_id] :
       select(in_sql)
           .columns(
               &ai_run::user_id_, &ai_run::completion_tokens_, &ai_run::type_, &ai_run::project_uuid_id_
           )
           .from<ai_run>()
           .where(c(&ai_run::created_at_) >= l_begin && c(&ai_run::created_at_) < l_end)()) {
    if (l_token_map.contains(l_user_id)) {
      l_token_map.at(l_user_id).token_consumed_ += l_tokens;
      ++l_token_map.at(l_user_id).task_count_;
      if (!l_project_map[l_user_id].contains(l_project_id)) {
        ++l_token_map.at(l_user_id).project_count_;
        l_project_map.at(l_user_id).insert(l_project_id);
      }
      if (l_type == ai_run_type::video) ++l_token_map.at(l_user_id).video_count_;
      if (l_type == ai_run_type::picture) ++l_token_map.at(l_user_id).picture_count_;
      if (l_type == ai_run_type::inference) ++l_token_map.at(l_user_id).inference_count_;
    } else {
      l_token_map.emplace(
          l_user_id, person_token{
                         .date_            = chrono::year_month_day{in_date},
                         .person_id_       = l_user_id,
                         .token_consumed_  = l_tokens,
                         .task_count_      = 1,
                         .project_count_   = 1,
                         .video_count_     = (l_type == ai_run_type::video ? 1 : 0),
                         .picture_count_   = (l_type == ai_run_type::picture ? 1 : 0),
                         .inference_count_ = (l_type == ai_run_type::inference ? 1 : 0),
                     }
      );
      l_project_map[l_user_id].insert(l_project_id);
    }
  }
  return l_token_map;
}
}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_date_instance, get) {
  person_.check_producer();
  auto l_sql = get_sqlite_database();
  using namespace orm;
    std::vector<person_token> l_result_map =
      select(l_sql)
          .columns(object<person_token>())
          .from<person_token>()
          .where(c(&person_token::date_) >= date_start_ && c(&person_token::date_) <= date_end_ && c(&person_token::person_id_) == person_id_)()
          .to_vector();

  // 检查是否包含当天
  if (chrono::sys_days l_now{chrono::floor<chrono::days>(chrono::system_clock::now())};
      l_now >= date_start_ && l_now <= date_end_) {
    auto l_today_tokens = get_date_person_tokens(l_sql, l_now);
    if (l_today_tokens.contains(person_id_))
      l_result_map.push_back(l_today_tokens.at(person_id_));  // 添加当天的token消耗量
  }

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result_map));
}
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_date_instance_day, get) {
  person_.check_producer();
  auto l_sql = get_sqlite_database();
  using namespace orm;
    std::vector<person_token> l_result_map;

  // 检查是否包含当天
  if (chrono::sys_days l_now{chrono::floor<chrono::days>(chrono::system_clock::now())}; l_now == date_) {
    auto l_today_tokens = get_date_person_tokens(l_sql, l_now);
    if (l_today_tokens.contains(person_id_))
      l_result_map.push_back(l_today_tokens.at(person_id_));  // 添加当天的token消耗量
  } else {
    l_result_map =
        select(l_sql)
            .columns(object<person_token>())
            .from<person_token>()
            .where(c(&person_token::date_) == date_ && c(&person_token::person_id_) == person_id_)()
            .to_vector();
  }

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result_map));
}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_date_all, get) {
  person_.check_producer();
  auto l_sql = get_sqlite_database();
  using namespace orm;
    std::vector<person_token> l_result_map =
      select(l_sql)
          .columns(object<person_token>())
          .from<person_token>()
          .where(c(&person_token::date_) >= date_start_ && c(&person_token::date_) <= date_end_)()
          .to_vector();
  // 检查是否包含当天
  if (chrono::sys_days l_now{chrono::floor<chrono::days>(chrono::system_clock::now())};
      l_now >= date_start_ && l_now <= date_end_) {
    auto l_today_tokens = get_date_person_tokens(l_sql, l_now);
    l_result_map |= ranges::actions::push_back(l_today_tokens | std::views::values);
  }
  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result_map));
}
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_date, get) {
  person_.check_producer();
  auto l_sql = get_sqlite_database();
  using namespace orm;
    std::vector<person_token> l_result_map;

  // 检查是否包含当天
  if (chrono::sys_days l_now{chrono::floor<chrono::days>(chrono::system_clock::now())}; l_now == date_) {
    auto l_today_tokens = get_date_person_tokens(l_sql, l_now);
    l_result_map        = l_today_tokens | std::views::values | ranges::to<std::vector<person_token>>();
  } else {
    l_result_map = select(l_sql)
                       .columns(object<person_token>())
                       .from<person_token>()
                       .where(c(&person_token::date_) == date_)()
                       .to_vector();
  }
  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result_map));
}
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_tokens_person_date, post) {
  person_.check_admin();
  auto l_sql = get_sqlite_database();
  using namespace orm;

  if (std::vector<person_token> l_result_map = select(l_sql)
                                                        .columns(object<person_token>())
                                                        .from<person_token>()
                                                        .where(c(&person_token::date_) == date_)()
                                                        .to_vector();
      !l_result_map.empty())
    co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result_map));

  std::map<uuid, person_token> l_token_map = get_date_person_tokens(l_sql, date_);
  // 是当天的, 不进行插入, 直接返计算结果
  if (chrono::sys_days l_now{chrono::floor<chrono::days>(chrono::system_clock::now())}; l_now == date_)
    co_return std::make_unique<http_body_json_t>(
        (nlohmann::json{} = l_token_map | std::views::values | ranges::to<std::vector<person_token>>())
    );

  auto l_list_vector = std::make_shared<std::vector<person_token>>();
  for (auto&& [l_person_id, l_tokens] : l_token_map) l_list_vector->emplace_back(l_tokens);
  sql_modify_statement_vector_t l_sqls{};
  if (!l_list_vector->empty())
    l_sqls.emplace_back(insert(l_sql).into<person_token>().set_range(*l_list_vector));
  co_await l_sql.run_sql(std::move(l_sqls));

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = *l_list_vector));
}

namespace {
struct task_similarity_person_t {
  std::map<uuid, std::vector<ai_run_similarity>> person_task_maps_;
  // to json
  friend void to_json(nlohmann::json& j, const task_similarity_person_t& p) {
    for (auto&& [person_id, task_similarities] : p.person_task_maps_) {
      j[fmt::to_string(person_id)] = task_similarities;
    }
  }
};
}  // namespace
DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(seedance2_task_similarity, get) {
  person_.check_producer();
  auto l_sql = get_sqlite_database();
  using namespace orm;

  std::int32_t l_offset{0};
  std::int32_t l_limit{5000};
  for (auto&& l_i : in_handle->url_.params()) {
    if (l_i.has_value && l_i.key == "offset") l_offset = std::stoi(l_i.value);
    if (l_i.has_value && l_i.key == "limit") l_limit = std::stoi(l_i.value);
  }

  task_similarity_person_t l_result;
  for (auto&& [l_similarity, l_user_id] : select(l_sql)
                                              .columns(object<ai_run_similarity>(), &ai_run::user_id_)
                                              .from<ai_run_similarity>()
                                              .join<ai_run>(&ai_run_similarity::run_id_, &ai_run::uuid_id_)
                                              .offset(l_offset)
                                              .limit(l_limit)()) {
    l_result.person_task_maps_[l_user_id].push_back(std::move(l_similarity));
  }

  co_return std::make_unique<http_body_json_t>((nlohmann::json{} = l_result));
}
}  // namespace doodle::http
