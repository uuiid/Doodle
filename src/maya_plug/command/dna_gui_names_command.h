//
// Created by TD on 2026/12/17.
//

#pragma once

#include <maya_plug/maya_plug_fwd.h>

namespace doodle::maya_plug {

namespace {
constexpr char dna_gui_names_comm_name[] = "doodle_dna_gui_names";
}

MSyntax dna_gui_names_comm_syntax();

class dna_gui_names_comm
    : public TemplateAction<dna_gui_names_comm, dna_gui_names_comm_name, dna_gui_names_comm_syntax> {
 public:
  MStatus doIt(const MArgList& in_args) override;
};

}  // namespace doodle::maya_plug
