#include "test_sql_shape.h"

#include <doodle_core/lib_warp/json_warp.h>
#include <doodle_core/metadata/attendance.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/http_session_data.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/sqlite_orm/orm/column_operations.h>
#include <doodle_lib/sqlite_orm/orm/create_index.h>
#include <doodle_lib/sqlite_orm/orm/insert.h>
#include <doodle_lib/sqlite_orm/orm/select.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/bind_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>

#include <fmt/format.h>

namespace doodle::http {

namespace {

using attendance_t = attendance_helper::database_t;

}

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_sql_shape, get) {
  using namespace orm;

  auto l_this_executor = co_await boost::asio::this_coro::executor;
  auto& l_storage      = *core_set::get_set().database_;
  co_await boost::asio::dispatch(boost::asio::bind_executor(l_storage.get_strand(), boost::asio::use_awaitable));

  auto l_session = l_storage.create_session();

  nlohmann::json l_result = nlohmann::json::object();

  l_result["select"] = select(l_session)
                           .columns(&attendance_t::uuid_id_, &attendance_t::remark_)
                           .from<attendance_t>()
                           .order_by(&attendance_t::start_time_, false)
                           .limit(10)
                           .to_sql(l_session, to_sql_ctx{.ctx_ = to_sql_ctx::select_sql});

  l_result["select_where"] =
      select(l_session)
          .columns(&attendance_t::uuid_id_)
          .from<attendance_t>()
          .where(c(&attendance_t::remark_) == std::string{"r1"})
          .to_sql(l_session, to_sql_ctx{.ctx_ = to_sql_ctx::select_sql});

  l_result["group_by_order_by"] = select(l_session)
                                      .columns(&attendance_t::person_id_)
                                      .from<attendance_t>()
                                      .group_by(&attendance_t::person_id_)
                                      .order_by(&attendance_t::person_id_, true)
                                      .to_sql(l_session, to_sql_ctx{.ctx_ = to_sql_ctx::select_sql});

  l_result["insert"] = insert(l_session).into<attendance_t>().values(attendance_t{}).to_sql(
      l_session, to_sql_ctx{.ctx_ = to_sql_ctx::insert_sql}
  );

  l_result["create_index"] =
      create_index<attendance_t>()
          .on(&attendance_t::person_id_, &attendance_t::uuid_id_)
          .to_sql(l_session, to_sql_ctx{.ctx_ = to_sql_ctx::create_index_sql});

  l_result["create_unique_index"] =
      create_unique_index<attendance_t>()
          .on(&attendance_t::uuid_id_)
          .to_sql(l_session, to_sql_ctx{.ctx_ = to_sql_ctx::create_index_sql});

  const auto l_table = l_session.get_table_name<attendance_t>();
  l_result["table_name"] = l_table;
  l_result["expected"]   = nlohmann::json::object();
  l_result["expected"]["qualified_uuid"] = fmt::format(R"("{}"."uuid_id")", l_table);
  l_result["expected"]["bare_uuid"]      = R"("uuid_id")";

  co_await boost::asio::dispatch(boost::asio::bind_executor(l_this_executor, boost::asio::use_awaitable));

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
