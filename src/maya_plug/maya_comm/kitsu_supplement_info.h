//
// Created by TD on 2026/12/7.
//

#pragma once

#include <maya_plug/main/maya_plug_fwd.h>

#include <cstdint>
#include <vector>

namespace doodle::maya_plug {
constexpr char kitsu_supplement_info_name[]{"doodle_kitsu_supplement_info"};
struct kitsu_supplement_instance_t {
  std::uint32_t pid_{};
  std::uint16_t port_{};
  FSys::path exe_path_{};
};
class kitsu_supplement_info
    : public TemplateAction<kitsu_supplement_info, kitsu_supplement_info_name> {
 public:
  kitsu_supplement_info();
  ~kitsu_supplement_info() override;
  MStatus doIt(const MArgList& in_list) override;
  static std::vector<kitsu_supplement_instance_t> list_instances();
};
}  // namespace doodle::maya_plug
