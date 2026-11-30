//
// Created by TD on 25-4-1.
//

#pragma once
#include "doodle_core/doodle_core_fwd.h"
#include <doodle_core/metadata/ai_studio.h>
#include <doodle_core/metadata/seedance2/task.h>

#include <doodle_lib/core/http/http_route.h>
#include <doodle_lib/doodle_lib_fwd.h>
#include <doodle_lib/http_client/ai_client_base.h>
#include <doodle_lib/http_method/http_jwt_fun.h>
// make_inference_client / run_inference_task 的声明在同目录的 inference_task.h（那份头是
// 自洽的轻头文件，测试与接缝都可以只依赖它）。注意**只能在命名空间外**包含它 ——
// 在 namespace 里 `#include` 会把那份头的 namespace 嵌套成
// doodle::http::doodle::http，于是内部的 task_status 之类的名字全都找不到。
#include <doodle_lib/http_method/seedance2/inference_task.h>

#include <boost/asio/awaitable.hpp>
#include <core/http/http_function.h>
#include <memory>
#include <sqlite_orm/orm/update.h>

namespace doodle::http {
// 设置当周人员剩余可使用的 token 数量
orm::update_t add_remaining_tokens_for_person(
    sqlite_database& in_sql, const uuid& in_person_id, std::int64_t in_tokens
);
// 获取当周人员可以使用的 token 数量
std::int64_t get_remaining_tokens_for_person(const uuid& in_person_id);

// 推理任务的入口(make_inference_client / run_inference_task)在文件顶部的
// inference_task.h 里声明。

// 任务相关 ------------------
// /api/seedance2/thumbnail/{id}.png
DOODLE_HTTP_JWT_FUN(seedance2_thumbnail)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/thumbnail/{id_}.png", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/pictures/{id}{file_extension}
// 这个路由要把 URL 交给第三方(方舟)取图, 所以除会话鉴权外还接受短时效签名 URL
DOODLE_HTTP_SIGNED_FUN(seedance2_pictures)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/pictures/{id_}{file_extension_}", id_, file_extension_)
uuid id_{};
file_extension_t file_extension_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/pictures_8n_1/{id}{file_extension}
DOODLE_HTTP_SIGNED_FUN(seedance2_pictures_8n_1)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/pictures_8n_1/{id_}{file_extension_}", id_, file_extension_)
uuid id_{};
file_extension_t file_extension_{};
DOODLE_HTTP_FUN_END()
// 等待动画
// /api/seedance2/animation/waiting.mp4
DOODLE_HTTP_JWT_FUN(seedance2_animation_waiting)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/animation/waiting.mp4")
DOODLE_HTTP_FUN_END()

/// 子项目, 参与人员相关 ---------------------
// /api/seedance2/subproject
DOODLE_HTTP_JWT_FUN(seedance2_subproject)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject")
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{id_}", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()
// 添加缩略图
// /api/seedance2/subproject/{id}/preview
DOODLE_HTTP_JWT_FUN(seedance2_subproject_preview)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{id_}/preview", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()

// /api/seedance2/subproject/{subproject_id}/person
DOODLE_HTTP_JWT_FUN(seedance2_subproject_person_link)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{subproject_id_}/person", subproject_id_)
uuid subproject_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/episodes
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_episode)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{subproject_id_}/episodes", subproject_id_)
uuid subproject_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/episodes/{episode_id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_episode_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/episodes/{episode_id_}", subproject_id_, episode_id_
)
uuid subproject_id_{};
uuid episode_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/episodes/{episode_id}/model-resolution-limit
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_episode_model_resolution_limit)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/episodes/{episode_id_}/model-resolution-limit", subproject_id_,
    episode_id_
)
uuid subproject_id_{};
uuid episode_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/model-resolution-limit/{limit_id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_model_resolution_limit_instance)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/model-resolution-limit/{limit_id_}", subproject_id_, limit_id_
)
uuid subproject_id_{};
uuid episode_id_{};
uuid limit_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/entity
DOODLE_HTTP_JWT_FUN(seedance2_subproject_entity)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{subproject_id_}/entity", subproject_id_)
uuid subproject_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/episodes/{episode_id}/entity
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_generate_entity)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/episodes/{episode_id_}/entity", subproject_id_, episode_id_
)
uuid subproject_id_{};
uuid episode_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/entity/{entity_id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_generate_entity_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/entity/{entity_id_}", subproject_id_, entity_id_
)
uuid subproject_id_{};
uuid entity_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/entity/{entity_id}/preview
DOODLE_HTTP_JWT_FUN(seedance2_subproject_entity_preview)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/entity/{entity_id_}/preview", subproject_id_, entity_id_
)
uuid subproject_id_{};
uuid entity_id_{};
DOODLE_HTTP_FUN_END()

// /api/seedance2/subproject/{subproject_id}/entity/{entity_id}/task
DOODLE_HTTP_JWT_FUN(seedance2_subproject_task)
seedance2_subproject_task();
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/entity/{entity_id_}/task", subproject_id_, entity_id_
)
uuid subproject_id_{};
uuid entity_id_{};
DOODLE_HTTP_FUN_END()
// 设置 entity 对应的次要任务
// /api/seedance2/subproject/{subproject_id}/entity/{entity_id}/task/{task_id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_entity_sub_task)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/entity/{entity_id_}/task/{task_id_}", subproject_id_, entity_id_,
    task_id_
)
uuid subproject_id_{};
uuid entity_id_{};
uuid task_id_{};
DOODLE_HTTP_FUN_END()


// 获取所有可以访问的任务
// /api/seedance2/task
DOODLE_HTTP_JWT_FUN(seedance2_task)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/task")
DOODLE_HTTP_FUN_END()


DOODLE_HTTP_JWT_FUN(seedance2_task_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/task/{task_}", task_)
uuid task_{};
DOODLE_HTTP_FUN_END()


// 任务运行管理器: 获取运行状态 / 启动运行循环
// /api/seedance2/task/run
DOODLE_HTTP_JWT_FUN(seedance2_task_run)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/task/run")
DOODLE_HTTP_FUN_END()
//
// /api/seedance2/task/{date}-{date}
DOODLE_HTTP_JWT_FUN(seedance2_task_date)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/task/{date_start_}-{date_end_}", date_start_, date_end_)
chrono::year_month_day date_start_{};
chrono::year_month_day date_end_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/task/{id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_task_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{subproject_id_}/task/{id_}", subproject_id_, id_)
uuid subproject_id_{};
uuid id_{};
DOODLE_HTTP_FUN_END()
/// 参考实现对应 ai_entity_reference_preview
// /api/seedance2/subproject/{subproject_id}/entity/{entity_id}/reference
DOODLE_HTTP_JWT_FUN(seedance2_subproject_entity_reference)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/entity/{entity_id_}/reference", subproject_id_, entity_id_
)
uuid subproject_id_{};
uuid entity_id_{};
DOODLE_HTTP_FUN_END()
// 删除 ai_entity_reference_preview
// /api/seedance2/subproject/{subproject_id}/reference/{id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_reference_instance)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{subproject_id_}/reference/{id_}", subproject_id_, id_)
uuid subproject_id_{};
uuid id_{};
DOODLE_HTTP_FUN_END()

/// AI 实体类别相关 ------------------------------
// /api/seedance2/subproject/{subproject_id}/category
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_category)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{subproject_id_}/category", subproject_id_)
uuid subproject_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/category/{category_id}
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_category_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/category/{category_id_}", subproject_id_, category_id_
)
uuid subproject_id_{};
uuid category_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/category/{category_id}/entity
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_category_entity)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/category/{category_id_}/entity", subproject_id_, category_id_
)
uuid subproject_id_{};
uuid category_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/subproject/{subproject_id}/category/{category_id}/child
DOODLE_HTTP_JWT_FUN(seedance2_subproject_ai_category_child)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/category/{category_id_}/child", subproject_id_, category_id_
)
uuid subproject_id_{};
uuid category_id_{};
DOODLE_HTTP_FUN_END()

/// 限额相关 -----------------------------------
// /api/seedance2/tokens
DOODLE_HTTP_JWT_FUN(seedance2_tokens)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/tokens")
DOODLE_HTTP_FUN_END()
// /api/seedance2/tokens/person/{person_id}
DOODLE_HTTP_JWT_FUN(seedance2_tokens_person_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_ROUTE("/api/seedance2/tokens/person/{person_id_}", person_id_)
uuid person_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/tokens/person/all
DOODLE_HTTP_JWT_FUN(seedance2_tokens_person_all)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/tokens/person/all")
DOODLE_HTTP_FUN_END()
// 获取某人某段时间 token 消耗统计
// /api/seedance2/tokens/person/{person_id}/date/{date}-{date}
DOODLE_HTTP_JWT_FUN(seedance2_tokens_person_date_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/tokens/person/{person_id_}/date/{date_start_}-{date_end_}", person_id_, date_start_, date_end_
)
uuid person_id_{};
chrono::year_month_day date_start_{};
chrono::year_month_day date_end_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/tokens/person/{person_id}/date/{date}
DOODLE_HTTP_JWT_FUN(seedance2_tokens_person_date_instance_day)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/tokens/person/{person_id_}/date/{date_}", person_id_, date_)
uuid person_id_{};
chrono::year_month_day date_{};
DOODLE_HTTP_FUN_END()

// 获取某段时间所有人 token 消耗统计
// /api/seedance2/tokens/person/date/{date}-{date}
DOODLE_HTTP_JWT_FUN(seedance2_tokens_person_date_all)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/tokens/person/date/{date_start_}-{date_end_}", date_start_, date_end_)
chrono::year_month_day date_start_{};
chrono::year_month_day date_end_{};
DOODLE_HTTP_FUN_END()
// 统计所有人, 某天的 token 消耗量
// /api/seedance2/tokens/person/date/{date}
DOODLE_HTTP_JWT_FUN(seedance2_tokens_person_date)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/tokens/person/date/{date_}", date_)
chrono::year_month_day date_{};
DOODLE_HTTP_FUN_END()
// 获取预警信息(task重复度)
// /api/seedance2/task-similarity
DOODLE_HTTP_JWT_FUN(seedance2_task_similarity)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/seedance2/task-similarity")
DOODLE_HTTP_FUN_END()

/// 画布相关 ---------------------
// /api/seedance2/subproject/{subproject_id}/canvas
DOODLE_HTTP_JWT_FUN(canvas_)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/subproject/{subproject_id_}/canvas", subproject_id_)
uuid subproject_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/canvas/{canvas_id}
DOODLE_HTTP_JWT_FUN(canvas_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/canvas/{canvas_id_}", canvas_id_)
uuid canvas_id_{};
DOODLE_HTTP_FUN_END()

/// 画布节点 ---------------------
// /api/seedance2/canvas/{canvas_id}/node
DOODLE_HTTP_JWT_FUN(canvas_node)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/canvas/{canvas_id_}/node", canvas_id_)
uuid canvas_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/canvas/{canvas_id}/node/{node_id}
DOODLE_HTTP_JWT_FUN(canvas_node_instance)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/canvas/{canvas_id_}/node/{node_id_}", canvas_id_, node_id_)
uuid canvas_id_{};
uuid node_id_{};
DOODLE_HTTP_FUN_END()

/// 画布连线 ---------------------
// /api/seedance2/canvas/{canvas_id}/connection
DOODLE_HTTP_JWT_FUN(canvas_connection)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/canvas/{canvas_id_}/connection", canvas_id_)
uuid canvas_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/canvas/{canvas_id}/connection/{connection_id}
DOODLE_HTTP_JWT_FUN(canvas_connection_instance)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/canvas/{canvas_id_}/connection/{connection_id_}", canvas_id_, connection_id_)
uuid canvas_id_{};
uuid connection_id_{};
DOODLE_HTTP_FUN_END()

/// 画布可见人员 ---------------------
// /api/seedance2/canvas/{canvas_id}/person
DOODLE_HTTP_JWT_FUN(canvas_person)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/seedance2/canvas/{canvas_id_}/person", canvas_id_)
uuid canvas_id_{};
DOODLE_HTTP_FUN_END()
// /api/seedance2/canvas_link/{canvas_link_id}
DOODLE_HTTP_JWT_FUN(canvas_person_instance)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/seedance2/canvas_link/{canvas_link_id_}", canvas_link_id_)
uuid canvas_link_id_{};
DOODLE_HTTP_FUN_END()

// /api/seedance2/subproject/{subproject_id}/entity/{entity_id}/depth
DOODLE_HTTP_JWT_FUN(doodle_ai_depth_estimation_video)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE(
    "/api/seedance2/subproject/{subproject_id_}/entity/{entity_id_}/depth", subproject_id_, entity_id_
)
uuid subproject_id_{};
uuid entity_id_{};
DOODLE_HTTP_FUN_END()

// /api/seedance2/depth/{depth_id}  仅内部
DOODLE_HTTP_JWT_FUN(doodle_ai_depth_estimation_file)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_ROUTE("/api/seedance2/depth/{depth_id_}", depth_id_)
uuid depth_id_;
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http