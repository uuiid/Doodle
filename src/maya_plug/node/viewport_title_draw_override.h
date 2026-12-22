#pragma once

#include <maya_plug/maya_plug_fwd.h>

#include <maya/MDagPath.h>
#include <maya/MPxDrawOverride.h>
#include <maya/MUIDrawManager.h>

namespace doodle::maya_plug {
class viewport_title_draw_override : public MHWRender::MPxDrawOverride {
 public:
  static MHWRender::MPxDrawOverride* Creator(const MObject& in_obj);
  explicit viewport_title_draw_override(const MObject& in_obj);
  ~viewport_title_draw_override() override;

  MHWRender::DrawAPI supportedDrawAPIs() const override;
  bool isBounded(const MDagPath& in_obj_path, const MDagPath& in_camera_path) const override;
  bool hasUIDrawables() const override;

  MUserData* prepareForDraw(
      const MDagPath& in_obj_path,
      const MDagPath& in_camera_path,
      const MHWRender::MFrameContext& in_frame_context,
      MUserData* in_old_data
  ) override;

  void addUIDrawables(
      const MDagPath& in_obj_path,
      MHWRender::MUIDrawManager& in_draw_manager,
      const MHWRender::MFrameContext& in_frame_context,
      const MUserData* in_data
  ) override;
};
}  // namespace doodle::maya_plug
