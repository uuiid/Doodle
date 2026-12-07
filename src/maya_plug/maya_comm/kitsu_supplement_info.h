//
// Created by TD on 2026/12/7.
//

#pragma once

#include <maya_plug/main/maya_plug_fwd.h>

namespace doodle::maya_plug {
constexpr char kitsu_supplement_info_name[]{"doodle_kitsu_supplement_info"};
class kitsu_supplement_info
    : public TemplateAction<kitsu_supplement_info, kitsu_supplement_info_name> {
 public:
  kitsu_supplement_info();
  ~kitsu_supplement_info() override;
  MStatus doIt(const MArgList& in_list) override;
};
}  // namespace doodle::maya_plug
