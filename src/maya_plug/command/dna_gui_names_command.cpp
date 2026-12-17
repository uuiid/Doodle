//
// Created by TD on 2026/12/17.
//

#include "dna_gui_names_command.h"

#include "data/maya_display.h"
#include <maya_plug/node/dna_calib_node.h>
#include <maya_plug/node/dna_calib_node_impl.h>

#include <maya/MArgDatabase.h>
#include <maya/MArgList.h>
#include <maya/MFnDependencyNode.h>
#include <maya/MSelectionList.h>
#include <maya/MStringArray.h>
#include <maya/MSyntax.h>

namespace doodle::maya_plug {

MSyntax dna_gui_names_comm_syntax() {
  MSyntax l_syntax{};
  l_syntax.setObjectType(MSyntax::kSelectionList, 1);
  l_syntax.useSelectionAsDefault(true);
  return l_syntax;
}

MStatus dna_gui_names_comm::doIt(const MArgList& in_args) {
  MStatus l_status{};
  MArgDatabase const l_arg_data{dna_gui_names_comm_syntax(), in_args, &l_status};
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

  auto l_impl = l_calib->impl();
  if (!l_impl->dna_calib_dna_reader_) {
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_impl->open_dna_file());
  }

  const auto l_count = l_impl->dna_calib_dna_reader_->getGUIControlCount();
  MStringArray l_result{};
  l_result.setLength(static_cast<unsigned int>(l_count));
  for (std::uint16_t l_i = 0; l_i < l_count; ++l_i) {
    l_result[static_cast<unsigned int>(l_i)] = l_impl->dna_calib_dna_reader_->getGUIControlName(l_i).c_str();
  }

  setResult(l_result);
  return MS::kSuccess;
}

}  // namespace doodle::maya_plug
