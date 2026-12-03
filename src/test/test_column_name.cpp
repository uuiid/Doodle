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
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/bind_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>

namespace doodle::http {

namespace {

using attendance_t = attendance_helper::database_t;

}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_column_name, get) {
  using namespace orm;

  auto l_this_executor = co_await boost::asio::this_coro::executor;
  auto& l_storage      = *core_set::get_set().database_;
  co_await boost::asio::dispatch(boost::asio::bind_executor(l_storage.get_strand(), boost::asio::use_awaitable));

  auto l_session = l_storage.create_session();

  nlohmann::json l_result = nlohmann::json::object();

  const column_info_t l_uuid_column{&attendance_t::uuid_id_};
  const column_info_t l_remark_column{&attendance_t::remark_};

  const column_info_t l_person_column{&attendance_t::person_id_};

  l_result["raw_column_name"]   = l_session.get_column_name(&attendance_t::uuid_id_);
  l_result["raw_table_name"]    = l_session.get_table_name<attendance_t>();
  l_result["qualified_uuid_id"] = l_uuid_column.get_qualified_column_name(l_session);
  l_result["qualified_remark"]  = l_remark_column.get_qualified_column_name(l_session);
  l_result["qualified_person"]  = l_person_column.get_qualified_column_name(l_session);

  l_result["column_info_t"] = column_info_t{&attendance_t::uuid_id_}.get_column_name(l_session);
  l_result["alias_column"] =
      alias_column_info_t{&attendance_t::uuid_id_, "ali"}.get_column_name(l_session);
  l_result["count_column"] =
      count_column_info_t{table_columns_t{&attendance_t::uuid_id_}}.get_column_name(l_session);
  l_result["sum_column"] =
      sum_column_info_t{std::make_shared<column_info_t>(&attendance_t::uuid_id_)}.get_column_name(l_session);
  l_result["cte_column"] = cte_column_info_t{&attendance_t::uuid_id_, "test_cte"}.get_column_name(l_session);
  l_result["cte_column_aliased"] =
      cte_column_info_t{&attendance_t::uuid_id_, "test_cte", cte_column_info_t::aliased_tag{}}.get_column_name(
          l_session
      );

  co_await boost::asio::dispatch(boost::asio::bind_executor(l_this_executor, boost::asio::use_awaitable));

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
