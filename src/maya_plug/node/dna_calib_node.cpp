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
#include <maya/MFnCompoundAttribute.h>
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
MObject dna_calib_node::use_face_map{};
MObject dna_calib_node::face_map_samples{};
MObject dna_calib_node::face_map_sample{};
MObject dna_calib_node::face_map_sample_channel{};
MObject dna_calib_node::face_map_sample_value{};
MObject dna_calib_node::face_map_sample_gui{};
MObject dna_calib_node::face_map_coef{};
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
    use_face_map = l_numeric_attr.create("use_face_map", "ufm", MFnNumericData::kBoolean, 1, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_numeric_attr.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(use_face_map));
  }
  {
    MFnCompoundAttribute l_comp{};
    face_map_samples = l_comp.create("face_map_samples", "fms", &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.setUsesArrayDataBuilder(true));

    MFnNumericAttribute l_num{};
    face_map_sample_channel = MFnTypedAttribute{}.create(
        "face_map_sample_channel", "fmsch", MFnData::kString, &l_status
    );
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(face_map_sample_channel));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.addChild(face_map_sample_channel));

    face_map_sample_value = l_num.create("face_map_sample_value", "fmsv", MFnNumericData::kDouble, 1.0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(face_map_sample_value));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.addChild(face_map_sample_value));

    face_map_sample_gui = l_num.create("face_map_sample_gui", "fmsg", MFnNumericData::kDouble, 0.0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setUsesArrayDataBuilder(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(face_map_sample_gui));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_comp.addChild(face_map_sample_gui));

    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(face_map_samples));
  }
  {
    MFnNumericAttribute l_num{};
    face_map_coef = l_num.create("face_map_coef", "fmc", MFnNumericData::kDouble, 0.0, &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setStorable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setWritable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setReadable(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setArray(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_num.setUsesArrayDataBuilder(true));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(addAttribute(face_map_coef));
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
  DOODLE_ATTRAFF(use_face_map);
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
dna_calib_node::gui_value_array_t dna_calib_node::calc_gui_values(
    const channel_value_array_t& in_channel, const coef_array_t& in_coef_pos, const coef_array_t& in_coef_neg
) {
  gui_value_array_t l_sum{};
  for (std::size_t l_c = 0; l_c < in_channel.size(); ++l_c) {
    const double l_val = in_channel[l_c];
    if (l_val == 0.0) continue;
    const double l_pos = std::max(l_val, 0.0);
    const double l_neg = std::max(-l_val, 0.0);
    const double* l_row_pos = in_coef_pos.data() + l_c * face_map::k_input_count;
    const double* l_row_neg = in_coef_neg.data() + l_c * face_map::k_input_count;
    for (std::size_t l_in = 0; l_in < face_map::k_input_count; ++l_in) {
      l_sum[l_in] += l_row_pos[l_in] * l_pos + l_row_neg[l_in] * l_neg;
    }
  }
  for (auto&& l_value : l_sum) {
    l_value = std::clamp(l_value, -1.0, 1.0);
  }
  return l_sum;
}

MStatus dna_calib_node::apply_ctrl_mapping(MDataBlock& in_data_block) {
  constexpr auto l_sem_offset    = face_map::k_g_ctrl_count;
  constexpr auto l_channel_count = face_map::k_channel_count;
  constexpr auto l_input_count   = face_map::k_input_count;

  MStatus l_status{};
  channel_value_array_t l_channel{};

  MArrayDataHandle l_gh = in_data_block.inputArrayValue(g_ctrl, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  for (auto l_i = 0; l_i < l_gh.elementCount(); ++l_i, l_gh.next()) {
    const auto l_idx = static_cast<std::size_t>(l_gh.elementIndex(&l_status));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    const double l_value = l_gh.inputValue(&l_status).asDouble();
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    if (l_idx < l_sem_offset) l_channel[l_idx] = l_value;
  }

  MArrayDataHandle l_sh = in_data_block.inputArrayValue(semantic, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  for (auto l_i = 0; l_i < l_sh.elementCount(); ++l_i, l_sh.next()) {
    const auto l_idx = static_cast<std::size_t>(l_sh.elementIndex(&l_status));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    const double l_value = l_sh.inputValue(&l_status).asDouble();
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    if (l_idx < face_map::k_semantic_count) l_channel[l_sem_offset + l_idx] = l_value;
  }

  coef_array_t l_coef_pos{};
  coef_array_t l_coef_neg{};
  std::copy(face_map::k_channel_coef_pos.begin(), face_map::k_channel_coef_pos.end(), l_coef_pos.begin());
  std::copy(face_map::k_channel_coef_neg.begin(), face_map::k_channel_coef_neg.end(), l_coef_neg.begin());

  MArrayDataHandle l_coef_handle = in_data_block.inputArrayValue(face_map_coef, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  if (l_coef_handle.elementCount() >= static_cast<unsigned int>(l_channel_count * l_input_count * 2)) {
    for (std::size_t l_i = 0; l_i < l_coef_pos.size(); ++l_i) {
      const auto l_elem = static_cast<unsigned int>(l_i);
      if (l_coef_handle.elementIndex(&l_status) != l_elem) {
        DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_coef_handle.jumpToArrayElement(l_elem));
      }
      l_coef_pos[l_i] = l_coef_handle.inputValue(&l_status).asDouble();
      DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    }
    for (std::size_t l_i = 0; l_i < l_coef_neg.size(); ++l_i) {
      const auto l_elem = static_cast<unsigned int>(l_coef_pos.size() + l_i);
      if (l_coef_handle.elementIndex(&l_status) != l_elem) {
        DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_coef_handle.jumpToArrayElement(l_elem));
      }
      l_coef_neg[l_i] = l_coef_handle.inputValue(&l_status).asDouble();
      DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    }
  }

  const auto l_sum = calc_gui_values(l_channel, l_coef_pos, l_coef_neg);

  auto l_gui_count = impl()->dna_calib_dna_reader_->getGUIControlCount();
  for (std::size_t l_in = 0; l_in < l_input_count && l_in < static_cast<std::size_t>(l_gui_count); ++l_in) {
    impl()->rig_instance_ptr_->setGUIControl(static_cast<std::uint16_t>(l_in), l_sum[l_in]);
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
    const bool l_use_face_map = in_data_block.inputValue(use_face_map, &l_status).asBool();
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    if (l_use_face_map) {
      DOODLE_CHECK_MSTATUS_AND_RETURN_IT(apply_ctrl_mapping(in_data_block));
    } else {
      auto l_gui_control       = in_data_block.inputArrayValue(gui_control_list, &l_status);
      DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
      auto l_gui_control_count = impl()->dna_calib_dna_reader_->getGUIControlCount();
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

    auto l_raw_j      = impl()->rig_instance_ptr_->getJointOutputs();
    auto l_raw_bsw    = impl()->rig_instance_ptr_->getBlendShapeOutputs();
    auto& l_joint_map = impl()->joint_decode_cache(impl()->rig_instance_ptr_->getLOD());

    if (l_joint_map.size() < static_cast<std::size_t>(impl()->dna_calib_dna_reader_->getJointCount()) * 9)
      return display_error(
                 "Joint Decode Cache 的大小 {} 小于关节总数×9 {}, 无法统一索引", l_joint_map.size(),
                 static_cast<std::size_t>(impl()->dna_calib_dna_reader_->getJointCount()) * 9
             ),
             MS::kFailure;

    const auto& l_trans_scale = impl()->trans_scale_;
    const auto l_rot_unit     = impl()->rot_unit_;
    const auto l_rot_default  = impl()->rot_unit_as_default_;

    const auto l_joint_count = impl()->dna_calib_dna_reader_->getJointCount();
    const auto l_total_rows  = static_cast<std::size_t>(l_joint_count) * 9;

    MArrayDataBuilder l_bt = l_out_j_t.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    MArrayDataBuilder l_br = l_out_j_r.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    MArrayDataBuilder l_bs = l_out_j_s.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    MArrayDataBuilder l_bb = l_out_bsw.builder(&l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);

    for (std::size_t i = 0; i < l_total_rows && i < l_joint_map.size(); ++i) {
      const auto& l_dec         = l_joint_map[i];
      const std::int32_t l_attr = l_dec.attribute_index_;
      const bool l_active       = i < l_raw_j.size();
      const double l_val        = (l_active ? l_raw_j[i] : 0.0) + l_dec.neutral_value_;
      switch (l_attr) {
        case 0:
        case 1:
        case 2:
          l_bt.addElement(static_cast<unsigned int>(i), &l_status).set(l_val * l_trans_scale);
          DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
          break;
        case 3:
        case 4:
        case 5: {
          auto l_h = l_br.addElement(static_cast<unsigned int>(i), &l_status);
          DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
          l_h.setMAngle(l_rot_default ? MAngle(l_val) : MAngle(l_val, l_rot_unit));
        } break;
        case 6:
        case 7:
        case 8:
          l_bs.addElement(static_cast<unsigned int>(i), &l_status).set(l_val);
          DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
          break;
        default: break;
      }
    }

    if (impl()->rig_instance_ptr_->getLOD() == 0) {
      for (const auto& l_index : impl()->blend_shape_index_) {
        if (l_index >= l_raw_bsw.size()) {
          display_warning(
              "BlendShape Channel Output Index {} 超过了 BlendShape 权重数量 {}, 跳过剩余索引", l_index,
              l_raw_bsw.size()
          );
          break;
        }
        l_bb.addElement(l_index, &l_status).set(l_raw_bsw[l_index]);
        DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
      }
    }

    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_t.set(l_bt));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_r.set(l_br));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_s.set(l_bs));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_bsw.set(l_bb));
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_t.setAllClean());
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_r.setAllClean());
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_j_s.setAllClean());
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_out_bsw.setAllClean());
    return MS::kSuccess;
  }
  return MS::kUnknownParameter;
}

}  // namespace doodle::maya_plug
