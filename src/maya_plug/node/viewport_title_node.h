#pragma once

#include <maya_plug/maya_plug_fwd.h>

#include <maya/MPxLocatorNode.h>
#include <maya/MStatus.h>
#include <maya/MString.h>
#include <maya/MTypeId.h>
#include <string_view>

namespace doodle::maya_plug {
class viewport_title_node : public MPxLocatorNode {
 public:
  static MTypeId doodle_id;
  static MString drawDbClassification;
  static MString drawRegistrantId;
  const static constexpr auto node_type = MPxNode::Type::kLocatorNode;
  const static constexpr std::string_view node_name{"doodle_viewport_title"};

  static void* creator();
  static MStatus initialize();

  bool isBounded() const override;
  bool excludeAsLocator() const override;

  static MObject file_name_override;
  static MObject producer;
  static MObject camera_focal_length;
};
}  // namespace doodle::maya_plug
