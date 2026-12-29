//
// Created by TD on 2024/1/11.
//

#pragma once

#include <maya_plug/data/face_map_data.h>
#include <maya_plug/maya_plug_fwd.h>

#include <maya/MPxNode.h>
#include <maya/MStatus.h>

#include <array>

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

  using channel_value_array_t = std::array<double, face_map::k_channel_count>;
  using gui_value_array_t     = std::array<double, face_map::k_input_count>;
  using coef_array_t          = std::array<double, face_map::k_channel_count * face_map::k_input_count>;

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
  // 拟合样本: 复合属性, 存放 (通道名, 值, gui 向量) 的单通道样本
  static MObject face_map_samples;
  static MObject face_map_sample;
  static MObject face_map_sample_channel;
  static MObject face_map_sample_value;
  static MObject face_map_sample_gui;
  // 拟合结果: 覆盖编译期默认矩阵, 空则用默认值
  static MObject face_map_coef;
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

  static gui_value_array_t calc_gui_values(
      const channel_value_array_t& in_channel, const coef_array_t& in_coef_pos, const coef_array_t& in_coef_neg
  );

 private:
  std::unique_ptr<impl_t> p_i;
};
}  // namespace doodle::maya_plug
