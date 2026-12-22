//
// Created by TD on 25-5-13.
//
#pragma once
#include <doodle_lib/core/http/http_function.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/strand.hpp>

#include <memory>

namespace doodle::exe_warp {
class folder_watcher_anim_fbx;
}

namespace doodle::http::local {

class local_http_fun : public http_function {
  using base_type = http_function;

 protected:
  void parse_header(const session_data_ptr& in_handle) override;
  std::string token_;

 public:
  local_http_fun() : base_type() {}
  virtual ~local_http_fun() = default;
};

// /api/doodle/local_setting
DOODLE_HTTP_FUN(local_setting)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/local_setting")
DOODLE_HTTP_FUN_END()
// /api/doodle/local_setting/tmp_dir/server_task
DOODLE_HTTP_FUN(local_setting_tmp_dir_server_task)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/doodle/local_setting/tmp_dir/server_task")
DOODLE_HTTP_FUN_END()
// /api/doodle/task
DOODLE_HTTP_FUN(task)
void init_ctx();
task() : base_type() { init_ctx(); }
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/doodle/task")
DOODLE_HTTP_FUN_END()
// /api/doodle/task/{id}
DOODLE_HTTP_FUN(task_instance)
private:
class task_local_cancel_manager;
std::shared_ptr<task_local_cancel_manager> cancel_manager_;

public:
std::shared_ptr<task_local_cancel_manager> get_cancel_manager();
DOODLE_HTTP_FUN_OVERRIDE(patch)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/doodle/task/{id_}", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()

// /api/doodle/task/{id}/inspect
DOODLE_HTTP_FUN_C(task_inspect_instance, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/task/{id_}/inspect", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()
// /api/doodle/task/{id}/generate_uesk_file
DOODLE_HTTP_FUN_C(task_instance_generate_uesk_file, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/task/{id_}/generate_uesk_file", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()
DOODLE_HTTP_FUN_C(task_cloth_sim, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/task/cloth_sim")
DOODLE_HTTP_FUN_END()
DOODLE_HTTP_FUN_C(task_replace_file, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/task/replace_file")
DOODLE_HTTP_FUN_END()
DOODLE_HTTP_FUN_C(task_image_to_move, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/task/image_to_move")
DOODLE_HTTP_FUN_END()
DOODLE_HTTP_FUN_C(task_connect_video, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/task/connect_video")
DOODLE_HTTP_FUN_END()
DOODLE_HTTP_FUN_C(task_export_fbx, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/task/export_fbx")
DOODLE_HTTP_FUN_END()

// /api/doodle/task/{id}/log
DOODLE_HTTP_FUN(task_instance_log)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/doodle/task/{id_}/log", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()
// /api/doodle/video/thumbnail
DOODLE_HTTP_FUN(video_thumbnail)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/doodle/video/thumbnail")
DOODLE_HTTP_FUN_END()

// /api/actions/projects/{project_id}/shots/{shot_id}/export-anim-fbx
DOODLE_HTTP_FUN_C(actions_projects_shots_export_anim_fbx_local, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/actions/projects/{project_id_}/shots/{id_}/export-anim-fbx", project_id_, id_)
uuid project_id_{};
uuid id_{};
DOODLE_HTTP_FUN_END()
// /api/actions/projects/{project_id}/shots/{shot_id}/update-sim-abc
DOODLE_HTTP_FUN_C(actions_projects_shots_update_sim_abc_local, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/actions/projects/{project_id_}/shots/{id_}/update-sim-abc", project_id_, id_)
uuid project_id_{};
uuid id_{};
DOODLE_HTTP_FUN_END()
// /api/actions/project/{project_id}/sync
DOODLE_HTTP_FUN_C(actions_project_sync_local, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/actions/project/{project_id_}/sync", project_id_)
uuid project_id_{};
DOODLE_HTTP_FUN_END()
// /api/actions/local/task/{id}/update/ue
DOODLE_HTTP_FUN_C(actions_local_task_update_ue_files, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/actions/local/task/{id_}/update/ue", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()
// // /api/actions/local/task/{id}/update/image
// DOODLE_HTTP_FUN_C(actions_local_task_update_image_files, local_http_fun)
// DOODLE_HTTP_FUN_OVERRIDE(post)
// uuid id_{};
// DOODLE_HTTP_FUN_END()
// /api/actions/local/task/{id}/update/movie
DOODLE_HTTP_FUN_C(actions_local_task_update_movie_files, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/actions/local/task/{id_}/update/movie", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()
// /api/actions/local/task/{id}/update/movie/compose
DOODLE_HTTP_FUN_C(actions_local_task_update_movie_compose, local_http_fun)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/actions/local/task/{id_}/update/movie/compose", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()

// /api/actions/tools/add-watermark
DOODLE_HTTP_FUN(tools_add_watermark)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(put)
DOODLE_HTTP_ROUTE("/api/actions/tools/add-watermark")
DOODLE_HTTP_FUN_END()
// 运行分布式任务后端
// /api/actions/local/task/run
DOODLE_HTTP_FUN_C(actions_local_task_run, local_http_fun)
boost::asio::any_io_executor strand_{boost::asio::make_strand(g_io_context())};
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/actions/local/task/run")
DOODLE_HTTP_FUN_END()
// 监事文件, 自动上传动画文件
// /api/actions/local/watch_file/maya_anim
DOODLE_HTTP_FUN_C(actions_local_watch_file_maya_anim, local_http_fun)
boost::asio::strand<boost::asio::io_context::executor_type> strand_{boost::asio::make_strand(g_io_context())};
std::shared_ptr<doodle::exe_warp::folder_watcher_anim_fbx> folder_watcher_{};
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/actions/local/watch_file/maya_anim")
DOODLE_HTTP_FUN_END()
// 监听本地 ai 会话, 为本地的 ai 会话提供一个和UE的通信接口
// /api/actions/local/ai_session/ue
DOODLE_HTTP_FUN_C(actions_local_ai_session_ue, local_http_fun)
struct impl;
std::shared_ptr<impl> impl_ptr_;
actions_local_ai_session_ue();
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/actions/local/ai_session/ue")
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http::local
