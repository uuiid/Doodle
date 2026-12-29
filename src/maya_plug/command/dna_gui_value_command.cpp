//
// Created by TD on 2026/12/21.
//

#include "dna_gui_value_command.h"

#include "data/maya_display.h"
#include <maya_plug/data/face_map_data.h>
#include <maya_plug/node/dna_calib_node.h>

#include <maya/MArgDatabase.h>
#include <maya/MArgList.h>
#include <maya/MDoubleArray.h>
#include <maya/MFnDependencyNode.h>
#include <maya/MPlug.h>
#include <maya/MPlugArray.h>
#include <maya/MSelectionList.h>
#include <maya/MSyntax.h>

#include <algorithm>

namespace doodle::maya_plug {

MSyntax dna_gui_value_comm_syntax() {
  MSyntax l_syntax{};
  l_syntax.setObjectType(MSyntax::kSelectionList, 1);
  l_syntax.useSelectionAsDefault(true);
  return l_syntax;
}

namespace {
// 只读已有元素, 不创建 plug, 避免触发节点的 setDependentsDirty
template <std::size_t N>
std::array<double, N> read_double_array(const MFnDependencyNode& in_fn, const MObject& in_attr, MStatus& io_status) {
  std::array<double, N> l_value{};
  MPlug const l_plug = in_fn.findPlug(in_attr, false, &io_status);
  if (!io_status) {
    io_status = MS::kSuccess;
    return l_value;
  }
  const unsigned int l_count = l_plug.numElements();
  for (unsigned int l_i = 0; l_i < l_count; ++l_i) {
    MPlug const l_elem = l_plug.elementByPhysicalIndex(l_i);
    const unsigned int l_idx = l_elem.logicalIndex();
    if (l_idx < N) l_value[l_idx] = l_elem.asDouble();
  }
  return l_value;
}

}  // namespace

MStatus dna_gui_value_comm::doIt(const MArgList& in_args) {
  MStatus l_status{};
  MArgDatabase const l_arg_data{dna_gui_value_comm_syntax(), in_args, &l_status};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);

  MSelectionList l_selection{};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_arg_data.getObjects(l_selection));
  if (l_selection.length() == 0) return display_error("未选择 doodle_dna_calib_node"), MS::kFailure;

  MObject l_node{};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_selection.getDependNode(0, l_node));

  MFnDependencyNode l_fn{l_node, &l_status};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  auto l_calib = dynamic_cast<dna_calib_node*>(l_fn.userNode());
  if (!l_calib) return display_error("节点 {} 不是 doodle_dna_calib_node", l_fn.name()), MS::kFailure;

  dna_calib_node::gui_value_array_t l_value =
      read_double_array<face_map::k_input_count>(l_fn, dna_calib_node::gui_control_list, l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);

  MPlug l_switch_plug = l_fn.findPlug(dna_calib_node::use_face_map, false, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  if (l_switch_plug.asBool()) {
    const auto l_g = read_double_array<face_map::k_g_ctrl_count>(l_fn, dna_calib_node::g_ctrl, l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    const auto l_s = read_double_array<face_map::k_semantic_count>(l_fn, dna_calib_node::semantic, l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);

    dna_calib_node::channel_value_array_t l_channel{};
    std::copy(l_g.begin(), l_g.end(), l_channel.begin());
    std::copy(l_s.begin(), l_s.end(), l_channel.begin() + face_map::k_g_ctrl_count);

    dna_calib_node::coef_array_t l_coef_pos{};
    dna_calib_node::coef_array_t l_coef_neg{};
    std::copy(face_map::k_channel_coef_pos.begin(), face_map::k_channel_coef_pos.end(), l_coef_pos.begin());
    std::copy(face_map::k_channel_coef_neg.begin(), face_map::k_channel_coef_neg.end(), l_coef_neg.begin());

    const auto l_coef = read_double_array<face_map::k_channel_count * face_map::k_input_count * 2>(
        l_fn, dna_calib_node::face_map_coef, l_status
    );
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    bool l_has_override = false;
    {
      MPlug const l_coef_plug = l_fn.findPlug(dna_calib_node::face_map_coef, false, &l_status);
      if (l_status) {
        l_has_override = l_coef_plug.numElements() >= l_coef.size();
      }
      l_status = MS::kSuccess;
    }
    if (l_has_override) {
      std::copy(l_coef.begin(), l_coef.begin() + l_coef_pos.size(), l_coef_pos.begin());
      std::copy(l_coef.begin() + l_coef_pos.size(), l_coef.end(), l_coef_neg.begin());
    }

    l_value = dna_calib_node::calc_gui_values(l_channel, l_coef_pos, l_coef_neg);
  }

  MDoubleArray l_result{};
  l_result.setLength(static_cast<unsigned int>(l_value.size()));
  for (std::size_t l_i = 0; l_i < l_value.size(); ++l_i) {
    l_result[static_cast<unsigned int>(l_i)] = l_value[l_i];
  }
  setResult(l_result);
  return MS::kSuccess;
}

}  // namespace doodle::maya_plug
