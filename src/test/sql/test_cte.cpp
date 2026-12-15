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

#include <cctype>
#include <string_view>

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

  constexpr std::string_view k_seed_attendance_id_1 = "11111111-1111-4111-8111-111111111101";
  constexpr std::string_view k_seed_attendance_id_2 = "11111111-1111-4111-8111-111111111102";
  constexpr std::string_view k_seed_person_id       = "69a8d093-dcab-4890-8f9d-c51ef065d03b";

  const auto l_hex_of = [](std::string_view in_uuid) {
    std::string l_result{};
    for (const char l_ch : in_uuid)
      if (l_ch != '-') l_result.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(l_ch))));
    return l_result;
  };

  {
    auto l_seed_session = l_storage.create_session();
    l_seed_session.exec(fmt::format(
        "INSERT OR REPLACE INTO attendance_tab(uuid_id, start_time, end_time, remark, person_id) VALUES"
        "(X'{}', '2026-01-01 09:00:00', '2026-01-01 18:00:00', 'cte_remark_1', X'{}'),"
        "(X'{}', '2026-01-02 09:00:00', '2026-01-02 18:00:00', 'cte_remark_2', X'{}')",
        l_hex_of(k_seed_attendance_id_1), l_hex_of(k_seed_person_id), l_hex_of(k_seed_attendance_id_2),
        l_hex_of(k_seed_person_id)
    ));
  }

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
  nlohmann::json l_multi_field_rows = nlohmann::json::array();
  for (const auto& [l_att, l_person] : l_multi_rows) {
    nlohmann::json l_item       = nlohmann::json::object();
    l_item["attendance_id"]     = l_att.uuid_id_;
    l_item["attendance_person"] = l_att.person_id_;
    l_item["attendance_remark"] = l_att.remark_;
    l_item["person_id"]         = l_person.uuid_id_;
    l_item["person_full_name"]  = l_person.get_full_name();
    l_multi_field_rows.emplace_back(std::move(l_item));
  }

  // 两表同名列（uuid_id_ / id_ 等）同时进一个 CTE 后，外层必须按表分别取到各自的值。
  // 修复前 cte_column_info_t 只生成 "cte"."列名"，同名列全部指向子查询里的第一列，值互相串位。
  const auto l_multi_raw = select(l_session)
                               .with(l_multi)
                               .columns(
                                   (*l_multi)->*&attendance_t::uuid_id_, (*l_multi)->*&attendance_t::person_id_,
                                   l_multi->object<person>()
                               )
                               .from(l_multi)
                               ()
                               .to_vector<std::tuple<uuid, uuid, person>>();

  bool l_multi_attendance_ok = true;
  bool l_multi_person_ok     = true;
  bool l_multi_rows_ok       = !l_multi_raw.empty();
  nlohmann::json l_multi_mismatch = nlohmann::json::array();
  for (const auto& [l_att_id, l_att_person_id, l_person] : l_multi_raw) {
    if (l_person.uuid_id_ != l_att_person_id) {
      l_multi_person_ok = false;
      nlohmann::json l_item = nlohmann::json::object();
      l_item["attendance_uuid"]         = l_att_id;
      l_item["attendance_person_id"]    = l_att_person_id;
      l_item["decoded_person_uuid"]     = l_person.uuid_id_;
      l_multi_mismatch.emplace_back(std::move(l_item));
    }
    if (l_att_id.is_nil()) l_multi_attendance_ok = false;
  }

  const auto l_multi_definition_sql = l_multi->get_definition_sql(l_session, to_sql_ctx{});
  const bool l_multi_has_table_alias = l_multi_definition_sql.find("AS \"attendance_tab_") != std::string::npos &&
                                       l_multi_definition_sql.find("AS \"person_") != std::string::npos;

  // 同一张表以两个别名进入同一个 CTE，外层必须能分别取到各自的列
  auto l_sequence = alias<entity>("t_sequence");
  auto l_episode  = alias<entity>("t_episode");
  auto l_alias_cte =
      cte("test_alias_cte", select(l_session)
                                .columns(
                                    &entity::uuid_id_, l_sequence->*&entity::name_, l_episode->*&entity::name_
                                )
                                .from<entity>()
                                .left_outer_join(l_sequence, &entity::parent_id_, l_sequence->*&entity::uuid_id_)
                                .left_outer_join(
                                    l_episode, l_sequence->*&entity::parent_id_, l_episode->*&entity::uuid_id_
                                )
                                .order_by(&entity::name_, true)
                                .limit(20));
  const auto l_alias_definition_sql = l_alias_cte->get_definition_sql(l_session, to_sql_ctx{});

  nlohmann::json l_alias_rows = nlohmann::json::array();
  bool l_alias_rows_ok        = false;
  std::string l_alias_error{};
  try {
    for (const auto& [l_uuid, l_sequence_name, l_episode_name] :
         select(l_session)
             .with(l_alias_cte)
             .columns(
                 (*l_alias_cte)->*&entity::uuid_id_, l_alias_cte->alias_column(l_sequence, &entity::name_),
                 l_alias_cte->alias_column(l_episode, &entity::name_)
             )
             .from(l_alias_cte)
             ()
             .to_vector<std::tuple<uuid, std::string, std::string>>()) {
      nlohmann::json l_item         = nlohmann::json::object();
      l_item["uuid"]                = l_uuid;
      l_item["sequence_name"]       = l_sequence_name;
      l_item["episode_name"]        = l_episode_name;
      l_alias_rows.emplace_back(std::move(l_item));
    }
    l_alias_rows_ok = true;
  } catch (const std::exception& e) {
    l_alias_error = e.what();
  }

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
  l_result["multi_count"]        = l_multi_rows.size();
  l_result["multi_fields"]       = l_multi_field_rows;
  l_result["multi_definition_sql"] = l_multi_definition_sql;
  l_result["assert_multi_cte_aliases_columns"] = l_multi_has_table_alias;
  l_result["assert_multi_has_rows"]            = l_multi_rows_ok;
  l_result["assert_multi_attendance_uuid"]     = l_multi_attendance_ok;
  l_result["assert_multi_person_not_crossed"]  = l_multi_person_ok;
  l_result["assert_multi_all_passed"] =
      l_multi_has_table_alias && l_multi_rows_ok && l_multi_attendance_ok && l_multi_person_ok;
  l_result["multi_mismatch"]                   = l_multi_mismatch;
  l_result["alias_cte_definition_sql"]         = l_alias_definition_sql;
  l_result["alias_rows"]                       = l_alias_rows;
  l_result["alias_error"]                      = l_alias_error;
  l_result["assert_alias_rows_ok"]             = l_alias_rows_ok;
  l_result["assert_alias_two_names"] =
      l_alias_definition_sql.find("AS \"t_sequence_name\"") != std::string::npos &&
      l_alias_definition_sql.find("AS \"t_episode_name\"") != std::string::npos;
  l_result["count"]              = l_count;
  l_result["sql"]         = select(l_session)
                                .with(l_top, l_top2, l_bound, l_recent)
                                .columns((*l_top)->*&attendance_t::uuid_id_)
                                .from(l_top)
                                .to_sql(l_session, to_sql_ctx{});

  co_await boost::asio::dispatch(boost::asio::bind_executor(l_this_executor, boost::asio::use_awaitable));

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
