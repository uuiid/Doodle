#include "test_cte.h"

#include <doodle_core/lib_warp/json_warp.h>
#include <doodle_core/metadata/attendance.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/http_session_data.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/bind_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>

namespace doodle::http {

namespace {

using attendance_t = attendance_helper::database_t;

struct test_cte_row_t {
  uuid uuid_id_;
  chrono::zoned_time<chrono::microseconds> start_time_;
  chrono::zoned_time<chrono::microseconds> end_time_;
  std::string remark_;

  explicit test_cte_row_t(
      uuid in_uuid_id, chrono::zoned_time<chrono::microseconds> in_start_time,
      chrono::zoned_time<chrono::microseconds> in_end_time, std::string in_remark
  )
      : uuid_id_(in_uuid_id),
        start_time_(std::move(in_start_time)),
        end_time_(std::move(in_end_time)),
        remark_(std::move(in_remark)) {}

  friend void to_json(nlohmann::json& j, const test_cte_row_t& p) {
    j["id"]         = p.uuid_id_;
    j["start_time"] = p.start_time_;
    j["end_time"]   = p.end_time_;
    j["remark"]     = p.remark_;
  }
};

template <typename T>
nlohmann::json to_json_array(const std::vector<T>& in_values) {
  nlohmann::json l_result = nlohmann::json::array();
  for (const auto& l_value : in_values) {
    nlohmann::json l_item = nlohmann::json::object();
    to_json(l_item, l_value);
    l_result.emplace_back(std::move(l_item));
  }
  return l_result;
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_cte, get) {
  using namespace orm;

  auto l_this_executor = co_await boost::asio::this_coro::executor;
  auto& l_storage      = *core_set::get_set().database_;
  co_await boost::asio::dispatch(boost::asio::bind_executor(l_storage.get_strand(), boost::asio::use_awaitable));

  auto l_session = l_storage.create_session();

  auto l_top =
      cte("test_cte_top",
          select(l_session)
              .columns(
                  &attendance_t::uuid_id_, &attendance_t::start_time_, &attendance_t::end_time_, &attendance_t::remark_
              )
              .from<attendance_t>()
              .order_by(&attendance_t::start_time_, false)
              .limit(10));
  auto l_top2 =
      cte("test_cte_top2",
          select(l_session)
              .columns(
                  object<attendance_t>()
              )
              .from<attendance_t>()
              .order_by(&attendance_t::start_time_, false)
              .limit(10));
  auto l_multi = cte(
      "test_cte_multi",
      select(l_session)
          .columns(object<attendance_t>(), object<person>())
          .from<attendance_t>()
          .left_outer_join<person>(&attendance_t::person_id_, &person::uuid_id_)
          .order_by(&attendance_t::start_time_, false)
          .limit(10)
  );
  auto l_bound = cte(
      "test_cte_bound",
      select(l_session)
          .columns(
              &attendance_t::uuid_id_, &attendance_t::start_time_, &attendance_t::end_time_, &attendance_t::remark_,
              &attendance_t::person_id_
          )
          .from<attendance_t>()
          .where(c(&attendance_t::remark_) == std::string{"r1"} && c(&attendance_t::remark_) != std::string{"r2"})
          .order_by(&attendance_t::start_time_, false)
  );
  auto l_recent =
      cte("test_cte_recent", select(l_session)
                                 .columns(&attendance_t::uuid_id_)
                                 .from<attendance_t>()
                                 .order_by(&attendance_t::start_time_, false)
                                 .limit(1));

  auto l_rows    = select(l_session)
                       .with(l_top, l_recent)
                       .with(l_top)
                       .columns(
                           (*l_top)->*&attendance_t::uuid_id_, (*l_top)->*&attendance_t::start_time_,
                           (*l_top)->*&attendance_t::end_time_, (*l_top)->*&attendance_t::remark_
                       )
                       .from(l_top)
                       .order_by((*l_top)->*&attendance_t::start_time_, false)()
                       .to_vector<test_cte_row_t>();

  auto l_objects = select(l_session)
                       .with(l_top)
                       .columns(l_top->object<attendance_t>())
                       .from(l_top)
                       .order_by((*l_top)->*&attendance_t::start_time_, false)()
                       .to_vector<attendance_t>();
  auto l_bound_rows = select(l_session)
                          .with(l_bound)
                          .columns(
                              (*l_bound)->*&attendance_t::uuid_id_, (*l_bound)->*&attendance_t::start_time_,
                              (*l_bound)->*&attendance_t::end_time_, (*l_bound)->*&attendance_t::remark_
                          )
                          .from(l_bound)
                          .join<attendance_t>(on(c((*l_bound)->*&attendance_t::uuid_id_) == c(&attendance_t::uuid_id_)))
                          ()
                          .to_vector<test_cte_row_t>();

  auto l_bound_joined =
      select(l_session)
          .with(l_bound)
          .columns(
              (*l_bound)->*&attendance_t::uuid_id_, (*l_bound)->*&attendance_t::remark_, object<person>()
          )
          .from(l_bound)
          .left_outer_join<person>((*l_bound)->*&attendance_t::person_id_, &person::uuid_id_)
          .order_by((*l_bound)->*&attendance_t::start_time_)
          .limit(10)
          ();

  auto l_multi_rows = select(l_session)
                          .with(l_multi)
                          .columns(l_multi->object<attendance_t>(), l_multi->object<person>())
                          .from(l_multi)
                          ()
                          .to_vector<std::tuple<attendance_t, person>>();

  auto l_objects2 = select(l_session)
                       .with(l_top2)
                       .columns(l_top2->object<attendance_t>())
                       .from(l_top2)
                       .order_by((*l_top2)->*&attendance_t::start_time_, false)()
                       .to_vector<attendance_t>();
  auto l_joined =
      select(l_session)
          .with(l_top)
          .columns(
              (*l_top)->*&attendance_t::uuid_id_, (*l_top)->*&attendance_t::start_time_,
              (*l_top)->*&attendance_t::end_time_, (*l_top)->*&attendance_t::remark_
          )
          .from(l_top)
          .join<
              attendance_t>(on(c((*l_top)->*&attendance_t::uuid_id_) == c(&attendance_t::uuid_id_)), join_type::inner)()
          .to_vector<test_cte_row_t>();

  auto l_full = select(l_session)
                    .with(l_top2)
                    .columns(l_top2->object<attendance_t>())
                    .from(l_top2)
                    .order_by((*l_top2)->*&attendance_t::start_time_, false)()
                    .to_vector<attendance_t>();

  auto l_count = select(l_session)
                     .with(l_recent)
                     .columns(count(&attendance_t::uuid_id_))
                     .from<attendance_t>()
                     .where(c(&attendance_t::uuid_id_)
                                .in(select(l_session).columns((*l_recent)->*&attendance_t::uuid_id_).from(l_recent)))()
                     .to_single();

  nlohmann::json l_result = nlohmann::json::object();
  l_result["rows"]        = to_json_array(l_rows);
  l_result["objects"]     = to_json_array(l_objects);
  l_result["joined"]      = to_json_array(l_joined);
  l_result["bound_rows"]  = to_json_array(l_bound_rows);
  l_result["full"]        = to_json_array(l_full);
  l_result["bound_joined_count"] = l_bound_joined.to_vector().size();
  l_result["multi_count"] = l_multi_rows.size();
  l_result["count"]       = l_count;
  l_result["sql"]         = select(l_session)
                                .with(l_top, l_top2, l_bound, l_recent)
                                .columns((*l_top)->*&attendance_t::uuid_id_)
                                .from(l_top)
                                .to_sql(l_session, to_sql_ctx{});

  co_await boost::asio::dispatch(boost::asio::bind_executor(l_this_executor, boost::asio::use_awaitable));

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
