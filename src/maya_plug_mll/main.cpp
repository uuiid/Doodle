#include <maya_plug/command/dna_gui_names_command.h>
#include <maya_plug/command/dna_gui_value_command.h>
#include <maya_plug/command/face_map_fit_command.h>
#include <maya_plug/data/maya_display.h>
#include <maya_plug/data/maya_register_main.h>
#include <maya_plug/maya_comm/add_entt.h>
#include <maya_plug/maya_comm/chick_export_fbx.h>
#include <maya_plug/maya_comm/clear_scene_comm.h>
#include <maya_plug/maya_comm/create_qcloth_assets.h>
#include <maya_plug/maya_comm/dem_bones_add_weight.h>
#include <maya_plug/maya_comm/dem_bones_comm.h>
#include <maya_plug/maya_comm/doodle_batch_run.h>
#include <maya_plug/maya_comm/doodle_to_ue_fbx.h>
#include <maya_plug/maya_comm/export_abc_file.h>
#include <maya_plug/maya_comm/face_capture_import.h>
#include <maya_plug/maya_comm/file_info_edit.h>
#include <maya_plug/maya_comm/find_duplicate_poly_comm.h>
#include <maya_plug/maya_comm/kitsu_supplement_info.h>
#include <maya_plug/maya_comm/open_doodle_main.h>
#include <maya_plug/maya_comm/ref_file_export.h>
#include <maya_plug/maya_comm/reference_comm.h>
#include <maya_plug/node/dna_calib_node.h>
#include <maya_plug/node/files_info.h>
#include <maya_plug/node/viewport_title_draw_override.h>
#include <maya_plug/node/viewport_title_node.h>
#include <maya_plug_mll/comm/export_xgen_abc.h>

#include <maya/MFnPlugin.h>
#include <stack>
#include <vector>
#include <wil/result.h>

namespace {

using namespace doodle;
std::shared_ptr<::doodle::maya_plug::maya_register> maya_reg{nullptr};

}  // namespace

MStatus initializePlugin(MObject obj) {
  std::vector<::doodle::maya_plug::kitsu_supplement_instance_t> l_instances{};
#ifndef NDEBUG
  try {
    l_instances = ::doodle::maya_plug::kitsu_supplement_info::list_instances();
  } catch (const wil::ResultException& in_err) {
    ::doodle::maya_plug::display_error("枚举 kitsu_supplement 进程失败: {}", in_err.what());
    return MS::kFailure;
  }
  if (l_instances.empty()) {
    ::doodle::maya_plug::display_error(
        "没有找到运行中的 kitsu_supplement 进程或其监听端口, 请打开索以魔盒并登录后再启动 Maya"
    );
    return MS::kFailure;
  }
#endif

  /**
   * @brief 添加插件注册方法
   */
  MStatus status = MStatus::MStatusCode::kSuccess;
  MFnPlugin k_plugin{
      obj, "doodle", version::build_info::get().version_str.c_str(), fmt::format("{}", MAYA_API_VERSION).c_str()
  };

  maya_reg = std::make_shared<::doodle::maya_plug::maya_register>();

  status   = maya_reg->register_node<doodle::maya_plug::doodle_file_info>(k_plugin);
  CHECK_MSTATUS(status);

  status = maya_reg->register_node<doodle::maya_plug::dna_calib_node>(k_plugin);
  CHECK_MSTATUS(status);

  status = maya_reg->register_node<doodle::maya_plug::viewport_title_node>(k_plugin);
  CHECK_MSTATUS(status);

  status = maya_reg->register_draw_overrider<
      doodle::maya_plug::viewport_title_node, doodle::maya_plug::viewport_title_draw_override>();
  CHECK_MSTATUS(status);

  status = maya_reg->register_command<::doodle::maya_plug::face_map_fit_comm>(k_plugin);
  CHECK_MSTATUS(status);

  status = maya_reg->register_command<::doodle::maya_plug::dna_gui_names_comm>(k_plugin);
  CHECK_MSTATUS(status);

  status = maya_reg->register_command<::doodle::maya_plug::dna_gui_value_comm>(k_plugin);
  CHECK_MSTATUS(status);

  status = maya_reg->register_command<::doodle::maya_plug::face_capture_import>(k_plugin);
  CHECK_MSTATUS(status);

  status = maya_reg->register_command<::doodle::maya_plug::kitsu_supplement_info>(k_plugin);
  CHECK_MSTATUS(status);

  /// 添加文件编辑命令
  status = maya_reg->register_command<::doodle::maya_plug::file_info_edit>(k_plugin);
  CHECK_MSTATUS(status);

  /// 添加清除maya场景命令
  status = maya_reg->register_command<::doodle::maya_plug::clear_scene_comm>(k_plugin);
  CHECK_MSTATUS(status);

  /// 添加寻找重复模型命令
  status = maya_reg->register_command<::doodle::maya_plug::find_duplicate_poly_comm>(k_plugin);
  CHECK_MSTATUS(status);
  /// 添加设置缓存命令
  status = maya_reg->register_command<::doodle::maya_plug::set_cloth_cache_path>(k_plugin);
  CHECK_MSTATUS(status);
  /// 添加导出命令
  status = maya_reg->register_command<::doodle::maya_plug::ref_file_export>(k_plugin);
  CHECK_MSTATUS(status);

  /// 添加解算骨骼命令
  status = maya_reg->register_command<::doodle::maya_plug::dem_bones_comm>(k_plugin);
  CHECK_MSTATUS(status);
  /// 添加解算骨骼命令
  status = maya_reg->register_command<::doodle::maya_plug::dem_bones_add_weight>(k_plugin);
  CHECK_MSTATUS(status);

  /// 添加创建布料命令
  status = maya_reg->register_command<::doodle::maya_plug::create_qcloth_assets>(k_plugin);
  CHECK_MSTATUS(status);

  ///  添加自定义fbx导出
  status = maya_reg->register_command<::doodle::maya_plug::doodle_to_ue_fbx>(k_plugin);
  CHECK_MSTATUS(status);
  ///  添加检查fbx导出命令
  status = maya_reg->register_command<::doodle::maya_plug::chick_export_fbx>(k_plugin);
  CHECK_MSTATUS(status);
  /// 添加abc导出命令
  status = maya_reg->register_command<::doodle::maya_plug::export_abc_file>(k_plugin);
  CHECK_MSTATUS(status);
  /// 添加xgen abc导出命令
  status = maya_reg->register_command<::doodle::maya_plug::xgen_abc_export>(k_plugin);
  CHECK_MSTATUS(status);
  /// 添加批量运行命令
  status = maya_reg->register_command<::doodle::maya_plug::doodle_batch_run>(k_plugin);
  CHECK_MSTATUS(status);
#if MAYA_APP_VERSION >= 2024
  /// 等所有命令完成后加载工具架
  status = MGlobal::executePythonCommandOnIdle(R"(import Doodle_shelf
Doodle_shelf.DoodleUIManage.deleteSelf()
Doodle_shelf.DoodleUIManage.creation()

import doodle.main
doodle.main.main.add_menu()
)");
  CHECK_MSTATUS(status);

  maya_reg->register_unregister_fun([](MFnPlugin& in_plug) {
    return MGlobal::executePythonCommand(R"(import Doodle_shelf
Doodle_shelf.DoodleUIManage.deleteSelf()

import doodle.main
doodle.main.main.remove_menu()
)");
  });
#endif
  status = MGlobal::executeCommandOnIdle(R"(optionVar -iv FileDialogStyle 1;)");
  CHECK_MSTATUS(status);
  maya_reg->register_unregister_fun([](MFnPlugin& in_plug) {
    return MGlobal::executeCommandOnIdle(R"(optionVar -iv FileDialogStyle 2;)");
  });
  return status;
}

MStatus uninitializePlugin(MObject obj) {
  MStatus status{};

  MFnPlugin k_plugin{obj};
  if (maya_reg == nullptr) {
    ::doodle::maya_plug::display_error("插件注册对象为空, 无法卸载插件");
    return MS::kFailure;
  }
  status = maya_reg->unregister(k_plugin);
  CHECK_MSTATUS(status);
  maya_reg.reset();
  return status;
}
