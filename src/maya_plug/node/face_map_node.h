//
// Created by TD on 2026/12/7.
//

#pragma once

#include <maya_plug/maya_plug_fwd.h>

#include <array>
#include <maya/MPxNode.h>
#include <string>

namespace doodle::maya_plug {
class doodle_face_map_node : public MPxNode {
 public:
  doodle_face_map_node();
  ~doodle_face_map_node() override;
  static MTypeId doodle_id;
  const static constexpr auto node_type = MPxNode::Type::kDependNode;
  static void* creator();
  static MStatus initialize();

  const static constexpr std::string_view node_name{"doodle_face_map_node"};

  static MObject g_ctrl;
  static MObject semantic;
  static MObject dna_out;

  MStatus compute(const MPlug& in_plug, MDataBlock& in_data_block) override;
  void postConstructor() override;

  class impl_t;

 private:
  impl_t* impl();
  std::unique_ptr<impl_t> p_i;
};
}  // namespace doodle::maya_plug
