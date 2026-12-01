//
// Created by TD on 25-5-15.
//

#include "doodle_core/metadata/entity.h"
#include "doodle_core/metadata/seedance2/subproject.h"
#include "doodle_core/metadata/task.h"
#include <doodle_core/metadata/assets_file.h>
#include <doodle_core/metadata/entity_type.h>
#include <doodle_core/metadata/comment.h>
#include <doodle_core/metadata/project_status.h>
#include <doodle_core/metadata/seedance2/ai_category.h>
#include <doodle_core/metadata/seedance2/ai_episode.h>
#include <doodle_core/metadata/seedance2/ai_generate_entity.h>
#include <doodle_core/metadata/seedance2/ai_preview_file.h>
#include <doodle_core/metadata/seedance2/task.h>
#include <doodle_core/metadata/server_task_info.h>
#include <doodle_core/metadata/task_type.h>

#include <doodle_lib/sqlite_orm/sqlite_database.h>
#include <doodle_lib/sqlite_orm/sqlite_upgrade.h>

#include "core/core_set.h"
#include "orm/delete.h"
#include "orm/fwd.h"
#include "sqlite_orm/orm/alias.h"
#include "sqlite_orm/orm/exception.h"
#include "sqlite_orm/orm/select.h"
#include "sqlite_orm/orm/update.h"
#include <chrono>
#include <filesystem>
#include <memory>
#include <spdlog/spdlog.h>
#include <sqlite3.h>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace doodle::details {

void upgrade_init(sqlite_storage& in_data) {
  auto l_s = in_data.create_session();
  l_s.sync_schema();
  auto l_session = sqlite_database{in_data.get_strand(), l_s};

#define DOODLE_ASSET_TYPE(class_name)                            \
  for (const auto& v : class_name::get_all_constant()) {         \
    if (l_session.uuid_to_id<class_name>(v.uuid_id_) == 0) {     \
      auto l_s = std::make_shared<class_name>(v);                \
      orm::insert(l_session).into<class_name>().values (*l_s)(); \
    }                                                            \
  }

  DOODLE_ASSET_TYPE(project_status)
  DOODLE_ASSET_TYPE(assets_helper::database_t)
  DOODLE_ASSET_TYPE(asset_type)
  DOODLE_ASSET_TYPE(task_type)

#undef DOODLE_ASSET_TYPE
}

void upgrade_clear_orphan_task(sqlite_storage& in_data) {
  auto l_s = in_data.create_session();
  using namespace orm;
  update(l_s)
      .from<server_task_info>()
      .set(c(&server_task_info::run_computer_id_) = uuid{})
      .where(c(&server_task_info::status_) == server_task_info_status::running)();
  SPDLOG_INFO("upgrade: 启动清理: 已解绑所有 running 任务的 run_computer_id");

  update(l_s)
      .from<seedance2::task>()
      .set(
          c(&seedance2::task::status_)        = seedance2::task_status::failed,
          c(&seedance2::task::data_response_) = nlohmann::json{{"error", "服务端重启, API易 同步请求的结果已丢失"}},
          c(&seedance2::task::ended_at_) =
              chrono::system_zoned_time{chrono::current_zone(), chrono::system_clock::now()}
      )
      .where((c(&seedance2::task::backend_) == seedance2::task_backend::apipy_image || c(&seedance2::task::backend_) == seedance2::task_backend::gemini_image) && c(&seedance2::task::status_) == seedance2::task_status::running)();
  SPDLOG_INFO("upgrade: 启动清理: 已将残留的 API易 running 任务置为失败");
}

}  // namespace doodle::details
