//
// Created by TD on 2026/12/21.
//

#pragma once

#include <maya_plug/maya_plug_fwd.h>

namespace doodle::maya_plug {

namespace {
constexpr char dna_gui_value_comm_name[] = "doodle_dna_gui_value";
}

MSyntax dna_gui_value_comm_syntax();

class dna_gui_value_comm
    : public TemplateAction<dna_gui_value_comm, dna_gui_value_comm_name, dna_gui_value_comm_syntax> {
 public:
  MStatus doIt(const MArgList& in_args) override;
};

}  // namespace doodle::maya_plug
