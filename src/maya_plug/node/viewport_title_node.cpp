#include "viewport_title_node.h"

#include <maya_plug/exception/exception.h>

#include <maya_plug/data/maya_conv_str.h>

#include <maya/MFnNumericAttribute.h>
#include <maya/MFnStringData.h>
#include <maya/MFnTypedAttribute.h>

namespace doodle::maya_plug {
MTypeId viewport_title_node::doodle_id{0x00000004};
MString viewport_title_node::drawDbClassification{"drawdb/geometry/doodle_viewport_title"};
MString viewport_title_node::drawRegistrantId{"doodle_viewport_title_draw_override"};
MObject viewport_title_node::file_name_override{};
MObject viewport_title_node::producer{};
MObject viewport_title_node::camera_focal_length{};

void* viewport_title_node::creator() { return new viewport_title_node{}; }

bool viewport_title_node::isBounded() const { return false; }

bool viewport_title_node::excludeAsLocator() const { return false; }

MStatus viewport_title_node::initialize() {
  MStatus l_status{};
  {
    MFnTypedAttribute l_typed_attr{};
    file_name_override = l_typed_attr.create(
        "file_name_override", "fno", MFnData::kString, MObject::kNullObj, &l_status
    );
    maya_chick(l_status);
    l_typed_attr.setStorable(true);
    l_typed_attr.setWritable(true);
    l_typed_attr.setReadable(true);
    l_typed_attr.setKeyable(true);
    maya_chick(addAttribute(file_name_override));
  }
  {
    MFnStringData l_string_data{};
    const MObject l_default = l_string_data.create(conv::to_ms("未知"), &l_status);
    maya_chick(l_status);
    MFnTypedAttribute l_typed_attr{};
    producer = l_typed_attr.create("producer", "prd", MFnData::kString, l_default, &l_status);
    maya_chick(l_status);
    l_typed_attr.setStorable(true);
    l_typed_attr.setWritable(true);
    l_typed_attr.setReadable(true);
    l_typed_attr.setKeyable(true);
    maya_chick(addAttribute(producer));
  }
  {
    MFnNumericAttribute l_numeric_attr{};
    camera_focal_length = l_numeric_attr.create(
        "camera_focal_length", "cfl", MFnNumericData::kDouble, 0.0, &l_status
    );
    maya_chick(l_status);
    l_numeric_attr.setStorable(true);
    l_numeric_attr.setWritable(true);
    l_numeric_attr.setReadable(true);
    l_numeric_attr.setKeyable(true);
    l_numeric_attr.setConnectable(true);
    maya_chick(addAttribute(camera_focal_length));
  }
  return MStatus::kSuccess;
}
}  // namespace doodle::maya_plug
