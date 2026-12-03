#include "test_column_name.h"

#include <doodle_core/lib_warp/json_warp.h>
#include <doodle_core/metadata/attendance.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/http_session_data.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/sqlite_orm/orm/alias.h>
#include <doodle_lib/sqlite_orm/orm/count.h>
#include <doodle_lib/sqlite_orm/orm/cte.h>
#include <doodle_lib/sqlite_orm/orm/sum.h>
#include <doodle_lib/sqlite_orm/orm/to_sql_ctx.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/bind_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>

#include <string_view>
#include <vector>

namespace doodle::http {

namespace {

using attendance_t = attendance_helper::database_t;

constexpr std::string_view k_column = "uuid_id";
constexpr std::string_view k_table  = "attendance_tab";

struct ctx_case_t {
  std::string_view name_;
  orm::to_sql_ctx ctx_;
};

std::vector<ctx_case_t> ctx_cases() {
  using orm::to_sql_ctx;
  const auto l_select_where =
      static_cast<to_sql_ctx::to_sql_ctx_e>(to_sql_ctx::select_sql | to_sql_ctx::where_sql);
  const auto l_insert_where =
      static_cast<to_sql_ctx::to_sql_ctx_e>(to_sql_ctx::insert_sql | to_sql_ctx::where_sql);
  return {
      {"select", to_sql_ctx{.ctx_ = to_sql_ctx::select_sql}},
      {"where", to_sql_ctx{.ctx_ = to_sql_ctx::where_sql}},
      {"alias", to_sql_ctx{.ctx_ = to_sql_ctx::alias_sql}},
      {"select_where", to_sql_ctx{.ctx_ = l_select_where}},
      {"insert", to_sql_ctx{.ctx_ = to_sql_ctx::insert_sql}},
      {"update", to_sql_ctx{.ctx_ = to_sql_ctx::update_sql}},
      {"delete", to_sql_ctx{.ctx_ = to_sql_ctx::delete_sql}},
      {"insert_where", to_sql_ctx{.ctx_ = l_insert_where}},
      {"create_table", to_sql_ctx{.ctx_ = to_sql_ctx::create_table_sql}},
      {"create_index", to_sql_ctx{.ctx_ = to_sql_ctx::create_index_sql}},
      {"create_trigger", to_sql_ctx{.ctx_ = to_sql_ctx::create_trigger_sql}},
      {"default", to_sql_ctx{}},
  };
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_column_name, get) {
  using namespace orm;

  auto l_this_executor = co_await boost::asio::this_coro::executor;
  auto& l_storage      = *core_set::get_set().database_;
  co_await boost::asio::dispatch(boost::asio::bind_executor(l_storage.get_strand(), boost::asio::use_awaitable));

  auto l_session = l_storage.create_session();

  nlohmann::json l_result = nlohmann::json::object();

  l_result["raw_column_name"] = l_session.get_column_name(&attendance_t::uuid_id_, to_sql_ctx{});
  l_result["raw_table_name"]  = l_session.get_table_name<attendance_t>();
  l_result["column_info"]     = l_session.get_column_info(table_columns_t{&attendance_t::uuid_id_}).name_;

  nlohmann::json l_plain       = nlohmann::json::object();
  nlohmann::json l_alias       = nlohmann::json::object();
  nlohmann::json l_count       = nlohmann::json::object();
  nlohmann::json l_sum         = nlohmann::json::object();
  nlohmann::json l_cte         = nlohmann::json::object();
  nlohmann::json l_cte_aliased = nlohmann::json::object();
  for (const auto& l_case : ctx_cases()) {
    l_plain[l_case.name_] = column_info_t{&attendance_t::uuid_id_}.get_column_name(l_session, l_case.ctx_);
    l_alias[l_case.name_] =
        alias_column_info_t{&attendance_t::uuid_id_, "ali"}.get_column_name(l_session, l_case.ctx_);
    l_count[l_case.name_] =
        count_column_info_t{table_columns_t{&attendance_t::uuid_id_}}.get_column_name(l_session, l_case.ctx_);
    l_sum[l_case.name_] = sum_column_info_t{std::make_shared<column_info_t>(&attendance_t::uuid_id_)}.get_column_name(
        l_session, l_case.ctx_
    );
    l_cte[l_case.name_] =
        cte_column_info_t{&attendance_t::uuid_id_, "test_cte"}.get_column_name(l_session, l_case.ctx_);
    l_cte_aliased[l_case.name_] = cte_column_info_t{
        &attendance_t::uuid_id_, "test_cte", cte_column_info_t::aliased_tag{}
    }.get_column_name(l_session, l_case.ctx_);
  }

  l_result["column_info_t"]      = l_plain;
  l_result["alias_column"]       = l_alias;
  l_result["count_column"]       = l_count;
  l_result["sum_column"]         = l_sum;
  l_result["cte_column"]         = l_cte;
  l_result["cte_column_aliased"] = l_cte_aliased;
  l_result["expected_column"]    = std::string{k_column};
  l_result["expected_table"]     = std::string{k_table};

  co_await boost::asio::dispatch(boost::asio::bind_executor(l_this_executor, boost::asio::use_awaitable));

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
