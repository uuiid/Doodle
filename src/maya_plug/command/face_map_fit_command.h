//
// Created by TD on 2026/12/10.
//

#pragma once

#include <maya_plug/maya_plug_fwd.h>

namespace doodle::maya_plug {

namespace {
constexpr char face_map_fit_comm_name[] = "doodle_face_map_fit";
}

MSyntax face_map_fit_comm_syntax();

class face_map_fit_comm
    : public TemplateAction<face_map_fit_comm, face_map_fit_comm_name, face_map_fit_comm_syntax> {
 public:
  MStatus doIt(const MArgList& in_args) override;
};

}  // namespace doodle::maya_plug
