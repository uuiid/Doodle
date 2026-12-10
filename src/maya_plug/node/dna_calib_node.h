//
// Created by TD on 2024/1/11.
//

#pragma once

#include <maya_plug/maya_plug_fwd.h>

#include <maya/MPxNode.h>
#include <maya/MStatus.h>

OPENMAYA_MAJOR_NAMESPACE_OPEN
class MDataBlock;
OPENMAYA_NAMESPACE_CLOSE

namespace doodle::maya_plug {
class dna_calib_node : public MPxNode {
 public:
  dna_calib_node();
  ~dna_calib_node() override;
  static MTypeId doodle_id;
  const static constexpr auto node_type = MPxNode::Type::kDependNode;
  static void* creator();
  static MStatus initialize();

  const static constexpr std::string_view node_name{"doodle_dna_calib_node"};

  // DNA文件路径
  static MObject dna_file_path;
  // 控制Gui输入
  static MObject gui_control_list;
  // 简单绑定控制器输入
  static MObject g_ctrl;
  // 语义通道输入
  static MObject semantic;
  // 输入源切换: true 用 g_ctrl + semantic 映射, false 用 gui_control_list
  static MObject use_face_map;
  // 骨骼输出
  static MObject output_join_transforms;
  static MObject output_join_rotations;
  static MObject output_join_scales;
  // 混合变形输出
  static MObject output_blendshape_weights;

  MStatus compute(const MPlug& in_plug, MDataBlock& in_data_block) override;

  void postConstructor() override;
  MStatus setDependentsDirty(const MPlug& plug, MPlugArray& plugArray) override;
  class impl_t;

  impl_t* impl();

  MStatus apply_ctrl_mapping(MDataBlock& in_data_block);

 private:
  std::unique_ptr<impl_t> p_i;
};
}  // namespace doodle::maya_plug