#include <doodle_core/metadata/ai_session.h>
#include <doodle_core/metadata/ai_studio.h>
#include <doodle_core/metadata/entity.h>
#include <doodle_core/metadata/person.h>
#include <doodle_core/metadata/seedance2/task.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/core/http/http_function.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/http_client/ai_client_factory.h>
#include <doodle_lib/http_client/seedance2_client.h>
#include <doodle_lib/http_method/http_jwt_fun.h>
#include <doodle_lib/http_method/kitsu.h>
#include <doodle_lib/http_method/kitsu/ai_session.h>
#include <doodle_lib/logger/logger.h>
#include <doodle_lib/sqlite_orm/orm/orm.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include "core/global_function.h"

#include <boost/asio/use_awaitable.hpp>

#include <memory>
#include <optional>
#include <string>

namespace doodle::http {

namespace {

std::string format_sse_event(const sse_event_t& in_event) {
  std::string l_out{};
  if (!in_event.event_.empty()) {
    l_out += "event: ";
    l_out += in_event.event_;
    l_out += '\n';
  }
  std::size_t l_start = 0;
  for (;;) {
    const auto l_pos = in_event.data_.find('\n', l_start);
    l_out += "data: ";
    if (l_pos == std::string::npos) {
      l_out.append(in_event.data_, l_start, std::string::npos);
      l_out += "\n\n";
      break;
    }
    l_out.append(in_event.data_, l_start, l_pos - l_start);
    l_out += '\n';
    l_start = l_pos + 1;
  }
  return l_out;
}

class ai_session_sse_body_t : public http_body_stream_t {
  using stream_type = boost::asio::experimental::generator<ai_client_base::run_infer_task_result_t>;

  std::shared_ptr<seedance2_client> client_;
  stream_type stream_;

 public:
  explicit ai_session_sse_body_t(
      std::shared_ptr<seedance2_client> in_client, const doodle::seedance2::task& in_task
  )
      : http_body_stream_t(), client_(std::move(in_client)), stream_(client_->run_infer_task(in_task)) {}

  boost::asio::experimental::generator<std::string> next_chunk() override {
    return next_chunk_impl(boost::asio::any_io_executor{g_io_context().get_executor()}, this);
  }

 private:
  static boost::asio::experimental::generator<std::string> next_chunk_impl(
      boost::asio::any_io_executor in_executor, ai_session_sse_body_t* in_self
  ) {
    (void)in_executor;
    while (auto l_item = co_await in_self->stream_) {
      auto l_chunk = format_sse_event(l_item->event_);
      if (!l_chunk.empty()) co_yield std::move(l_chunk);
    }
  }
};

}  // namespace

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

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(ai_session_inference_route, post) {
  auto l_sql     = get_sqlite_database();
  auto l_session = l_sql.get_by_uuid<ai_session>(id_);
  auto l_entity  = l_sql.get_by_uuid<entity>(l_session.entity_id_);
  person_.check_project_access(l_entity.project_id_);

  DOODLE_CHICK_HTTP(
      !person_.person_.ai_studio_id_.is_nil(), bad_request, "推理的触发人 {} 未关联 AI 工作室，无法调用推理接口",
      person_.person_.uuid_id_
  );

  using namespace orm;
  auto l_studio = select(l_sql)
                      .columns(object<ai_studio>())
                      .from<ai_studio>()
                      .where(c(&ai_studio::uuid_id_) == person_.person_.ai_studio_id_)()
                      .to_optional();
  DOODLE_CHICK_HTTP(
      l_studio.has_value(), bad_request, "推理找不到 AI 工作室 {}（配置可能已被删除）", person_.person_.ai_studio_id_
  );

  auto l_json = in_handle->get_json();

  doodle::seedance2::task l_task{};
  l_task.type_            = doodle::seedance2::task_type::inference;
  l_task.backend_         = doodle::seedance2::task_backend::seedance2;
  l_task.user_id_         = person_.person_.uuid_id_;
  l_task.ai_studio_id_    = l_studio->uuid_id_;
  l_task.project_uuid_id_ = l_entity.project_id_;
  l_task.data_request_    = l_json;

  auto l_client = std::make_shared<seedance2_client>();
  l_client->set_token(l_studio->seedance2_key_);
  l_client->set_logger(g_logger_ctrl().get_http());
  l_client->set_url_sign_secret(core_set::get_set().ai_client_factory_->get_url_sign_secret());

  co_return std::make_unique<ai_session_sse_body_t>(std::move(l_client), l_task);
}

}  // namespace doodle::http
