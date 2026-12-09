#include "dna_calib_node.h"

#include "maya_plug_fwd.h"
#include <maya_plug/node/dna_calib_node_impl.h>

#include "data/maya_display.h"
#include <data/face_map_data.h>
#include <data/maya_tool.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <fmt/xchar.h>
#include <maya/MAngle.h>
#include <maya/MApiNamespace.h>
#include <maya/MArrayDataBuilder.h>
#include <maya/MArrayDataHandle.h>
#include <maya/MFnDependencyNode.h>
#include <maya/MFnNumericAttribute.h>
#include <maya/MGlobal.h>
#include <maya/MFnTypedAttribute.h>
#include <maya/MFnUnitAttribute.h>
#include <maya/MPlug.h>
#include <maya/MStatus.h>
#include <ranges>

namespace doodle::maya_plug {
MObject dna_calib_node::dna_file_path{};
MObject dna_calib_node::gui_control_list{};
MObject dna_calib_node::g_ctrl{};
MObject dna_calib_node::semantic{};
MObject dna_calib_node::output_join_transforms{};
MObject dna_calib_node::output_join_rotations{};
MObject dna_calib_node::output_join_scales{};
MObject dna_calib_node::output_blendshape_weights{};

MTypeId dna_calib_node::doodle_id = MTypeId{0x00000003};

dna_calib_node::dna_calib_node() : p_i(std::make_unique<impl_t>()) { p_i->self_ = this; }
dna_calib_node::~dna_calib_node() = default;

void* dna_calib_node::creator() { return new dna_calib_node{}; }
dna_calib_node::impl_t* dna_calib_node::impl() { return p_i.get(); }
MStatus dna_calib_node::initialize() {
  MStatus l_status{};

  {  // DNA文件路径
    MFnTypedAttribute l_typed_attr{};
    dna_file_path = l_typed_attr.create("dna_file_path", "dna_p", MFnData::kString, MObject::kNullObj, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_typed_attr.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_typed_attr.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_typed_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_typed_attr.setUsedAsFilename(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(dna_file_path));
  }
  {
    MFnNumericAttribute l_numeric_attr{};
    gui_control_list = l_numeric_attr.create("gui_control_list", "gui_cl", MFnNumericData::kDouble, 0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(gui_control_list));
  }
  {
    MFnNumericAttribute l_numeric_attr{};
    g_ctrl = l_numeric_attr.create("g_ctrl", "gct", MFnNumericData::kDouble, 0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(g_ctrl));
  }
  {
    MFnNumericAttribute l_numeric_attr{};
    semantic = l_numeric_attr.create("semantic", "sem", MFnNumericData::kDouble, 0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(semantic));
  }
  {
    MFnNumericAttribute l_numeric_attr{};
    output_join_transforms =
        l_numeric_attr.create("output_join_transforms", "out_jt", MFnNumericData::kDouble, 0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setUsesArrayDataBuilder(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(output_join_transforms));
  }
  {
    MFnUnitAttribute l_numeric_attr{};
    output_join_rotations =
        l_numeric_attr.create("output_join_rotations", "out_jr", MFnUnitAttribute::kAngle, 0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setUsesArrayDataBuilder(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(output_join_rotations));
  }
  {
    MFnNumericAttribute l_numeric_attr{};
    output_join_scales = l_numeric_attr.create("output_join_scales", "out_js", MFnNumericData::kDouble, 0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setUsesArrayDataBuilder(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(output_join_scales));
  }
  {
    MFnNumericAttribute l_numeric_attr{};
    output_blendshape_weights =
        l_numeric_attr.create("output_blendshape_weights", "out_bsw", MFnNumericData::kFloat, 0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(false));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setUsesArrayDataBuilder(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(output_blendshape_weights));
  }
#define DOODLE_ATTRAFF(attr)                                                          \
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(attributeAffects(attr, output_join_transforms)); \
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(attributeAffects(attr, output_join_rotations));  \
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(attributeAffects(attr, output_join_scales));     \
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(attributeAffects(attr, output_blendshape_weights));
  DOODLE_ATTRAFF(gui_control_list);
  DOODLE_ATTRAFF(g_ctrl);
  DOODLE_ATTRAFF(semantic);
#undef DOODLE_ATTRAFF
  return l_status;
}

void dna_calib_node::postConstructor() {}
MStatus dna_calib_node::setDependentsDirty(const MPlug& plug, MPlugArray& plugArray) {
  if (plug == dna_file_path) {
    display_error("不支持对文件路径进行修改, 请删除节点后重新创建并设置文件路径");
  }
  return MPxNode::setDependentsDirty(plug, plugArray);
}
MStatus dna_calib_node::apply_ctrl_mapping(MDataBlock& in_data_block) {
  std::array<double, 27> l_g{};
  std::array<double, 23> l_s{};

  MStatus l_status{};
  MArrayDataHandle l_gh = in_data_block.inputArrayValue(g_ctrl, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  for (auto l_i = 0; l_i < l_gh.elementCount() && l_i < static_cast<int>(l_g.size()); ++l_i, l_gh.next()) {
    l_g[l_i] = l_gh.inputValue(&l_status).asDouble();
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  }

  MArrayDataHandle l_sh = in_data_block.inputArrayValue(semantic, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  for (auto l_i = 0; l_i < l_sh.elementCount() && l_i < static_cast<int>(l_s.size()); ++l_i, l_sh.next()) {
    l_s[l_i] = l_sh.inputValue(&l_status).asDouble();
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  }

  constexpr auto l_sem_offset = 27;
  constexpr auto l_channel_count = face_map::k_channel_count;
  constexpr auto l_input_count = face_map::k_input_count;

  auto l_gui_count = impl()->dna_calib_dna_reader_->getGUIControlCount();
  for (std::size_t l_in = 0; l_in < l_input_count && l_in < static_cast<std::size_t>(l_gui_count); ++l_in) {
    double l_sum{};
    for (std::size_t l_c = 0; l_c < l_channel_count; ++l_c) {
      const double l_coef = face_map::k_channel_coef[l_c * l_input_count + l_in];
      if (l_coef == 0.0) continue;
      const double l_val = l_c < l_sem_offset ? l_g[l_c] : l_s[l_c - l_sem_offset];
      l_sum += l_coef * l_val;
    }
    impl()->rig_instance_ptr_->setGUIControl(static_cast<std::uint16_t>(l_in), std::clamp(l_sum, 0.0, 1.0));
  }
  return MS::kSuccess;
}

MStatus dna_calib_node::compute(const MPlug& in_plug, MDataBlock& in_data_block) {
  if (in_plug == dna_file_path) {
    auto l_dna_file_path_handle = in_data_block.inputValue(dna_file_path);
    auto l_path                 = conv::to_s(l_dna_file_path_handle.asString());
    if (l_path.empty()) return display_warning("DNA 文件路径为空"), MS::kSuccess;
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(impl()->open_dna_file());
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(impl()->create_rig_data());
    return MS::kSuccess;
  }

  if (in_plug == output_join_transforms || in_plug == output_join_rotations || in_plug == output_join_scales ||
      in_plug == output_blendshape_weights) {
    if (!impl()->rig_instance_ptr_) {
      DOODLE_CHECK_MSTATUS_AND_RETURN_IT(impl()->open_dna_file());
      DOODLE_CHECK_MSTATUS_AND_RETURN_IT(impl()->create_rig_data(0));
    }
    MStatus l_status{};
    // 确保 gui_control_list 的数据被正确读取到内存中, 以便在 rig 计算中使用
    auto l_gui_control = in_data_block.inputArrayValue(gui_control_list, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_gui_control_count = impl()->dna_calib_dna_reader_->getGUIControlCount();
    if (l_gui_control.elementCount() > 0) {
      for (auto i = 0; i < l_gui_control.elementCount(); ++i, l_gui_control.next()) {
        auto l_gui_control_plug = l_gui_control.inputValue(&l_status);
        DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
        auto l_gui_control_value = l_gui_control_plug.asDouble();
        auto l_index             = l_gui_control.elementIndex(&l_status);
        DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
        if (l_index >= l_gui_control_count) {
          display_warning(
              "gui_control_list 中的元素数量 {} 超过了 dna 文件中 GUI Control 的数量 {}, 跳过剩余元素", l_index + 1,
              l_gui_control_count
          );
          break;
        }
        impl()->rig_instance_ptr_->setGUIControl(l_index, l_gui_control_value);
      }
    } else {
      DOODLE_CHECK_MSTATUS_AND_RETURN_IT(apply_ctrl_mapping(in_data_block));
    }
    // {
    //   auto l_gui_control_info = impl()->rig_instance_ptr_->getGUIControlValues();
    //   for (auto i = 0; i < l_gui_control_info.size(); i += 100)
    //     display_info(
    //         "GUI Control Values: {}", fmt::join(l_gui_control_info | std::views::drop(i) | std::views::take(100), ",
    //         ")
    //     );
    // }

    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(impl()->compute());

    auto l_out_j_t = in_data_block.outputArrayValue(output_join_transforms, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_out_j_r = in_data_block.outputArrayValue(output_join_rotations, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_out_j_s = in_data_block.outputArrayValue(output_join_scales, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_out_bsw = in_data_block.outputArrayValue(output_blendshape_weights, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_out_j_t_bl = l_out_j_t.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_out_j_r_bl = l_out_j_r.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_out_j_s_bl = l_out_j_s.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    auto l_out_bsw_bl = l_out_bsw.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    // 清空原有数据
    // DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_t_bl.growArray(0));
    // DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_r_bl.growArray(0));
    // DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_s_bl.growArray(0));
    // DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_bsw_bl.growArray(0));

    // 关节输出数据 [tx, ty, tz, rx, ry, rz, sx, sy, sz] * joint_count
    // todo: 查找文档后, 发现每个关节不是 9 个属性都会计算, 需要对属性进行筛选, 目前先假设每个关节都有完整的 9
    // 个输出属性
    auto l_raw_j      = impl()->rig_instance_ptr_->getJointOutputs();
    auto l_raw_bsw    = impl()->rig_instance_ptr_->getBlendShapeOutputs();
    auto& l_joint_map = impl()->joint_decode_cache(impl()->rig_instance_ptr_->getLOD());

    if (std::ranges::all_of(l_raw_j, [](auto& v) { return v == 0; }))
      display_error("RigLogic 输出的关节属性全为 0 计算失败");

    display_info(
        "dna_calib 调试: raw_j={} raw_bsw={} joint_map={} gui_count={}", l_raw_j.size(), l_raw_bsw.size(),
        l_joint_map.size(), impl()->dna_calib_dna_reader_->getGUIControlCount()
    );
    MGlobal::displayError(conv::to_ms(fmt::format(
        "DOODLE_DBG raw_j={} raw_bsw={} joint_map={} gui={} lod={}", l_raw_j.size(), l_raw_bsw.size(),
        l_joint_map.size(), impl()->dna_calib_dna_reader_->getGUIControlCount(), impl()->rig_instance_ptr_->getLOD()
    )));
    static bool l_dumped = false;
    if (!l_dumped) {
      l_dumped = true;
      std::string l_s;
      for (auto i = 0; i < l_raw_j.size(); ++i) {
        l_s += fmt::format("{} {} {}\n", i, l_joint_map[i].joint_index_, l_joint_map[i].attribute_index_);
      }
      if (auto* l_f = std::fopen("E:/Doodle/build/maya/_scan/joint_row_map.txt", "w")) {
        std::fwrite(l_s.data(), 1, l_s.size(), l_f);
        std::fclose(l_f);
      }
      auto l_var = impl()->dna_calib_dna_reader_->getJointVariableAttributeIndices(impl()->rig_instance_ptr_->getLOD());
      MGlobal::displayError(conv::to_ms(fmt::format(
          "DOODLE_VAR var_attr={} row_count={} joint_count={} lodcount={} raw={}", l_var.size(),
          impl()->dna_calib_dna_reader_->getJointRowCount(), impl()->dna_calib_dna_reader_->getJointCount(),
          impl()->dna_calib_dna_reader_->getLODCount(), l_raw_j.size()
      )));
      for (std::size_t l_i = 0; l_i < std::min<std::size_t>(8, l_var.size()); ++l_i) {
        MGlobal::displayError(conv::to_ms(fmt::format("DOODLE_VAR[{}]={}", l_i, l_var[l_i])));
      }
    }

    if (l_joint_map.size() != l_raw_j.size())
      return display_error(
                 "Joint Decode Cache 的大小 {} 与 RigInstance 输出的关节属性数量 {} 不匹配", l_joint_map.size(),
                 l_raw_j.size()
             ),
             MS::kFailure;

    const auto& l_trans_scale = impl()->trans_scale_;

    const auto& l_to_mangle   = impl()->to_mangle_func_;

    for (auto i = 0; i < l_raw_j.size(); ++i) {
      switch (l_joint_map[i].attribute_index_) {
        case 0:
        case 1:
        case 2:
          l_out_j_t_bl.addElement(i, &l_status).set((l_raw_j[i] + l_joint_map[i].neutral_value_) * l_trans_scale);
          DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
          break;  // tx, ty, tz
        case 3:
        case 4:
        case 5: {
          auto l_h = l_out_j_r_bl.addElement(i, &l_status);
          DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
          l_h.setMAngle(l_to_mangle(l_raw_j[i] + l_joint_map[i].neutral_value_));
        } break;  // rx, ry, rz
        case 6:
        case 7:
        case 8:
          l_out_j_s_bl.addElement(i, &l_status).set(l_raw_j[i] + l_joint_map[i].neutral_value_);
          DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
          break;  // sx, sy, sz
      }
    }
    // // 显示 BlendShape 权重输出数据
    // for (auto i = 0; i < l_raw_bsw.size(); i += 100)
    //   display_info("BlendShape Outputs: {}", fmt::join(l_raw_bsw | std::views::drop(i) | std::views::take(100), ",
    //   "));

    if (impl()->rig_instance_ptr_->getLOD() == 0) {
      auto l_blend_shape_index = impl()->dna_calib_dna_reader_->getBlendShapeChannelOutputIndices();
      auto l_blend_shape_count = impl()->dna_calib_dna_reader_->getBlendShapeChannelCount();
      if (l_blend_shape_index.size() != l_blend_shape_count)
        return display_error(
                   "BlendShape Channel Output Indices 的大小 {} 与 BlendShape Channel Count {} 不匹配",
                   l_blend_shape_index.size(), l_blend_shape_count
               ),
               MS::kFailure;
      for (auto i = 0; i < l_blend_shape_index.size(); ++i) {
        const auto& l_index = l_blend_shape_index[i];
        if (l_index >= l_raw_bsw.size()) {
          display_warning(
              "BlendShape Channel Output Index {} 超过了 RigInstance 输出的 BlendShape 权重数量 {}, 跳过剩余索引",
              l_index, l_raw_bsw.size()
          );
          break;
        }
        // if (l_index == 124) display_info("BlendShape Channel Output Index {} value {}", l_index, l_raw_bsw[l_index]);
        l_out_bsw_bl.addElement(l_index, &l_status).set(l_raw_bsw[l_index]);
        DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
      }
    }

    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_t.set(l_out_j_t_bl));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_r.set(l_out_j_r_bl));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_s.set(l_out_j_s_bl));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_bsw.set(l_out_bsw_bl));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_t.setAllClean());
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_r.setAllClean());
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_s.setAllClean());
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_bsw.setAllClean());
    return MS::kSuccess;
  }
  return MS::kUnknownParameter;
}

}  // namespace doodle::maya_plug