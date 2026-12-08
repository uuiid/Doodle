#pragma once
#include "doodle_core/doodle_core_fwd.h"
#include <doodle_core/metadata/ai_light/task_payload.h>
#include <doodle_core/metadata/entity.h>
#include <doodle_core/metadata/project.h>
#include <doodle_core/metadata/task.h>

#include <doodle_lib/core/http/http_function.h>
#include <doodle_lib/exe_warp/import_and_render_ue.h>

#include <array>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <doodle_core/metadata/ai_light/task_payload.h>
#include <utility>
#include <vector>

namespace doodle::http {

struct shot_render_light_asset_row {
  entity asset_{};
  entity_asset_extend asset_extend_{};
  std::string ji_shu_lie_name_{};
  std::string kai_shi_ji_shu_name_{};
};

enum class simulation_abc_import {
  with_abc,
  without_abc,
};

DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    simulation_abc_import,

    {{simulation_abc_import::with_abc, "with_abc"}, {simulation_abc_import::without_abc, "without_abc"}}
)

struct shot_render_light_input {
  uuid project_id_{};
  uuid shot_task_id_{};
  project prj_{};
  task shot_task_{};
  entity shot_entity_{};
  entity episode_entity_{};
  entity_shot_extend shot_extend_{};
  std::vector<shot_render_light_asset_row> assets_{};
  shot_render_light_asset_row scene_asset_{};
  simulation_abc_import abc_import_{simulation_abc_import::with_abc};
};

class DOODLELIB_API shot_path_entry_base {
 public:
  virtual ~shot_path_entry_base() = default;
  [[nodiscard]] virtual FSys::path get() const = 0;
};

struct DOODLELIB_API shot_path_identifier {
  std::string project_code_{};
  episodes episodes_{};
  shot shot_{};
  bool is_simulation_task_{false};

  [[nodiscard]] std::string import_suffix() const;
  [[nodiscard]] std::string shot_dir_name() const;
  [[nodiscard]] std::string ep_sc_name() const;
  [[nodiscard]] std::string game_shot_dir() const;
};

class DOODLELIB_API clear_path_entry : public shot_path_entry_base {
 public:
  explicit clear_path_entry(shot_path_identifier in_id);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
};

class DOODLELIB_API movie_pipeline_config_entry : public shot_path_entry_base {
 public:
  explicit movie_pipeline_config_entry(shot_path_identifier in_id);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
};

class DOODLELIB_API level_sequence_import_entry : public shot_path_entry_base {
 public:
  explicit level_sequence_import_entry(shot_path_identifier in_id);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
};

class DOODLELIB_API create_map_entry : public shot_path_entry_base {
 public:
  explicit create_map_entry(shot_path_identifier in_id);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
};

class DOODLELIB_API import_dir_entry : public shot_path_entry_base {
 public:
  explicit import_dir_entry(shot_path_identifier in_id);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
};

class DOODLELIB_API render_map_entry : public shot_path_entry_base {
 public:
  explicit render_map_entry(shot_path_identifier in_id);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
};

class DOODLELIB_API ue_main_project_path_entry : public shot_path_entry_base {
 public:
  ue_main_project_path_entry(FSys::path in_scene_ue_path, FSys::path in_uproject_file);
  [[nodiscard]] FSys::path get() const override;

 private:
  FSys::path scene_ue_path_;
  FSys::path uproject_file_;
};

class DOODLELIB_API out_file_dir_entry : public shot_path_entry_base {
 public:
  out_file_dir_entry(shot_path_identifier in_id, FSys::path in_scene_ue_path);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
  FSys::path scene_ue_path_;
};

class DOODLELIB_API create_move_path_entry : public shot_path_entry_base {
 public:
  explicit create_move_path_entry(FSys::path in_out_file_dir);
  [[nodiscard]] FSys::path get() const override;

 private:
  FSys::path out_file_dir_;
};

class DOODLELIB_API update_ue_path_entry : public shot_path_entry_base {
 public:
  update_ue_path_entry(shot_path_identifier in_id, FSys::path in_scene_ue_path);
  [[nodiscard]] FSys::path get() const override;

 private:
  shot_path_identifier id_;
  FSys::path scene_ue_path_;
};

class DOODLELIB_API original_map_entry : public shot_path_entry_base {
 public:
  explicit original_map_entry(FSys::path in_original_map);
  [[nodiscard]] FSys::path get() const override;

 private:
  FSys::path original_map_;
};

class DOODLELIB_API ground_pretreatment_sequence_entry : public shot_path_entry_base {
 public:
  explicit ground_pretreatment_sequence_entry(FSys::path in_pretreatment_sequence);
  [[nodiscard]] FSys::path get() const override;

 private:
  FSys::path pretreatment_sequence_;
};

class DOODLELIB_API camera_file_path_entry : public shot_path_entry_base {
 public:
  explicit camera_file_path_entry(FSys::path in_camera_file);
  [[nodiscard]] FSys::path get() const override;

 private:
  FSys::path camera_file_;
};

struct scene_resolution {
  FSys::path scene_ue_path_{};
  FSys::path uproject_file_{};
  entity_asset_extend_value scene_extend_value_{};
};

struct shot_path_context {
  shot_path_identifier id_{};
  FSys::path project_path_{};
  entity episode_entity_{};
  scene_resolution scene_{};
};

struct DOODLELIB_API shot_pretreatment_probe {
  FSys::path original_map_{};
  FSys::path pretreatment_sequence_{};
  std::vector<import_and_render_ue_ns::file_copy_info> asset_copy_{};

  [[nodiscard]] static shot_pretreatment_probe run(const shot_path_context& in_ctx);
};

struct DOODLELIB_API shot_path_entry_ref {
  std::string_view name_;
  const shot_path_entry_base* entry_;
  FSys::path import_and_render_ue_ns::run_ue_assembly_arg::* field_;
};

class DOODLELIB_API shot_render_light_path_set {
 public:
  shot_render_light_path_set(const shot_path_context& in_ctx, FSys::path in_camera_file);

  [[nodiscard]] std::array<shot_path_entry_ref, 13> entries() const;
  [[nodiscard]] std::vector<std::pair<std::string_view, FSys::path>> describe() const;
  void apply_to(import_and_render_ue_ns::run_ue_assembly_arg& out) const;
  [[nodiscard]] const std::vector<import_and_render_ue_ns::file_copy_info>& asset_copy() const { return asset_copy_; }

  clear_path_entry clear_path_;
  movie_pipeline_config_entry movie_pipeline_config_;
  level_sequence_import_entry level_sequence_import_;
  create_map_entry create_map_;
  import_dir_entry import_dir_;
  render_map_entry render_map_;
  ue_main_project_path_entry ue_main_project_path_;
  out_file_dir_entry out_file_dir_;
  create_move_path_entry create_move_path_;
  update_ue_path_entry update_ue_path_;
  original_map_entry original_map_;
  ground_pretreatment_sequence_entry ground_pretreatment_sequence_;
  camera_file_path_entry camera_file_path_;

 private:
  shot_render_light_path_set(
      const shot_path_context& in_ctx, shot_pretreatment_probe in_probe, FSys::path in_camera_file
  );

  std::vector<import_and_render_ue_ns::file_copy_info> asset_copy_{};
};

[[nodiscard]] DOODLELIB_API std::vector<std::pair<std::string, std::size_t>> pair_sim_keys(
    const std::vector<std::string>& in_stems, std::string_view in_shot_file_name
);

struct DOODLELIB_API shot_render_light_sync_result {
  FSys::path render_map_{};
  FSys::path level_sequence_import_{};
  FSys::path movie_pipeline_config_{};
  FSys::path original_map_{};
  std::int32_t begin_time_{};
  std::int32_t end_time_{};

  FSys::path project_dir_{};
  FSys::path uproject_file_name_{};
  FSys::path camera_file_path_{};

  std::vector<::doodle::ai_light::ai_light_assembly_file_t> assembly_files_{};
};

class DOODLELIB_API shot_render_light_builder {
 public:
  explicit shot_render_light_builder(shot_render_light_input in_input);

  [[nodiscard]] import_and_render_ue_ns::run_ue_assembly_arg run();

  [[nodiscard]] shot_render_light_sync_result run_sync_only();

 private:
  struct base_info {
    FSys::path shot_path_dir_{};
    FSys::path sim_shot_path_dir_{};
    std::string shot_file_name_{};
    std::string file_end_str_{};
  };

  [[nodiscard]] bool is_simulation_task() const;
  [[nodiscard]] shot_path_identifier make_identifier() const;
  [[nodiscard]] shot_path_identifier make_sync_identifier() const;
  [[nodiscard]] FSys::path find_shot_camera_file() const;

  [[nodiscard]] base_info fill_base();
  [[nodiscard]] scene_resolution resolve_scene_ue_path();
  void scan_shot_output(const base_info& in_base);
  [[nodiscard]] std::set<std::string> scan_simulation_output(const base_info& in_base);
  void scan_animation_output(const base_info& in_base, const std::set<std::string>& in_sim_output_key);
  void build_asset_keys(const base_info& in_base);
  void pair_simulation_outputs(const base_info& in_base);
  void build_paths(const scene_resolution& in_scene);
  void bind_asset_extends(const scene_resolution& in_scene);
  void check_files();
  void build_assembly_files(const shot_render_light_path_set& in_paths, const scene_resolution& in_scene);
  void drop_abc_assets();
  void conv_asset_game_paths();

  [[nodiscard]] shot_render_light_input input_{};
  import_and_render_ue_ns::run_ue_assembly_arg ret_{};
  std::vector<::doodle::ai_light::ai_light_assembly_file_t> assembly_files_{};
};

import_and_render_ue_ns::run_ue_assembly_arg shot_render_light(
    const uuid& in_project_id, const uuid& in_shot_id,
    simulation_abc_import in_abc_import = simulation_abc_import::with_abc
);

[[nodiscard]] DOODLELIB_API shot_render_light_sync_result shot_render_light_sync_only(
    const uuid& in_project_id, const uuid& in_shot_id,
    simulation_abc_import in_abc_import = simulation_abc_import::with_abc
);
}  // namespace doodle::http
