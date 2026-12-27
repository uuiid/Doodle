//
// Created by TD on 2026/12/10.
//

#include "face_map_fit_command.h"

#include "data/maya_display.h"
#include <maya_plug/data/face_map_data.h>
#include <maya_plug/node/dna_calib_node.h>

#include <maya/MArgDatabase.h>
#include <maya/MArgList.h>
#include <maya/MFnDependencyNode.h>
#include <maya/MPlug.h>
#include <maya/MSelectionList.h>
#include <maya/MSyntax.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace doodle::maya_plug {

namespace {
struct fit_sample_t {
  std::string channel_;
  double value_{1.0};
  std::vector<double> gui_;
};

std::vector<fit_sample_t> read_samples(const MPlug& in_samples_plug, MStatus& io_status) {
  std::vector<fit_sample_t> l_out{};
  const unsigned int l_count = in_samples_plug.numElements();
  for (unsigned int l_i = 0; l_i < l_count; ++l_i) {
    MPlug l_elem = in_samples_plug.elementByPhysicalIndex(l_i, &io_status);
    if (!io_status) return l_out;

    MPlug l_ch = l_elem.child(dna_calib_node::face_map_sample_channel, &io_status);
    if (!io_status) return l_out;
    MPlug l_val = l_elem.child(dna_calib_node::face_map_sample_value, &io_status);
    if (!io_status) return l_out;
    MPlug l_gui = l_elem.child(dna_calib_node::face_map_sample_gui, &io_status);
    if (!io_status) return l_out;

    fit_sample_t l_s{};
    l_s.channel_ = l_ch.asString().asChar();
    l_s.value_   = l_val.asDouble();
    const unsigned int l_n = l_gui.numElements();
    l_s.gui_.reserve(l_n);
    for (unsigned int l_k = 0; l_k < l_n; ++l_k) {
      MPlug l_g = l_gui.elementByPhysicalIndex(l_k, &io_status);
      if (!io_status) return l_out;
      l_s.gui_.push_back(l_g.asDouble());
    }
    l_out.push_back(std::move(l_s));
  }
  return l_out;
}

std::vector<double> fit_with_samples(const std::vector<fit_sample_t>& in_samples, MStatus& io_status) {
  std::vector<double> l_coef{
      face_map::k_channel_coef_pos.begin(), face_map::k_channel_coef_pos.end()
  };
  l_coef.insert(l_coef.end(), face_map::k_channel_coef_neg.begin(), face_map::k_channel_coef_neg.end());

  struct channel_sum_t {
    double sum_gv_{0.0};
    double sum_vv_{0.0};
  };
  using group_map_t = std::map<std::size_t, std::vector<channel_sum_t>>;
  group_map_t l_groups_pos{};
  group_map_t l_groups_neg{};

  for (const auto& l_s : in_samples) {
    if (std::abs(l_s.value_) < 1e-9) {
      display_error("样本 {} 的值为 0, 无法反解系数", l_s.channel_);
      io_status = MS::kFailure;
      return l_coef;
    }
    if (l_s.gui_.size() != face_map::k_input_count) {
      display_error(
          "样本 {} 的 gui 分量数为 {}, 应为 {}", l_s.channel_, l_s.gui_.size(), face_map::k_input_count
      );
      io_status = MS::kFailure;
      return l_coef;
    }

    auto l_it = std::find(face_map::k_channel_names.begin(), face_map::k_channel_names.end(), l_s.channel_);
    if (l_it == face_map::k_channel_names.end()) {
      display_error("样本通道 {} 不在映射表中", l_s.channel_);
      io_status = MS::kFailure;
      return l_coef;
    }
    const auto l_c      = static_cast<std::size_t>(std::distance(face_map::k_channel_names.begin(), l_it));
    const double l_mag  = std::abs(l_s.value_);
    auto& l_groups      = l_s.value_ > 0.0 ? l_groups_pos : l_groups_neg;
    auto& l_group       = l_groups[l_c];
    if (l_group.empty()) {
      l_group.resize(face_map::k_input_count);
    }
    for (std::size_t l_in = 0; l_in < face_map::k_input_count; ++l_in) {
      l_group[l_in].sum_gv_ += l_s.gui_[l_in] * l_mag;
      l_group[l_in].sum_vv_ += l_mag * l_mag;
    }
  }

  auto solve_groups = [&](const group_map_t& in_groups, std::size_t in_offset) -> bool {
    for (const auto& [l_c, l_group] : in_groups) {
      for (std::size_t l_in = 0; l_in < face_map::k_input_count; ++l_in) {
        const auto& l_sum = l_group[l_in];
        if (l_sum.sum_vv_ < 1e-18) {
          display_error(
              "通道 {} 第 {} 个分量的样本权重和为 0, 无法求解", face_map::k_channel_names[l_c], l_in
          );
          return false;
        }
        const double l_v = l_sum.sum_gv_ / l_sum.sum_vv_;
        if (l_v < -1.0 - 1e-9 || l_v > 1.0 + 1e-9) {
          display_error(
              "通道 {} 第 {} 个分量拟合结果为 {}, 超出 [-1, 1]", face_map::k_channel_names[l_c], l_in, l_v
          );
          return false;
        }
        l_coef[in_offset + l_c * face_map::k_input_count + l_in] = std::clamp(l_v, -1.0, 1.0);
      }
    }
    return true;
  };

  if (!solve_groups(l_groups_pos, 0)) {
    io_status = MS::kFailure;
    return l_coef;
  }
  if (!solve_groups(l_groups_neg, face_map::k_channel_count * face_map::k_input_count)) {
    io_status = MS::kFailure;
    return l_coef;
  }
  return l_coef;
}
}  // namespace

MSyntax face_map_fit_comm_syntax() {
  MSyntax l_syntax{};
  l_syntax.setObjectType(MSyntax::kSelectionList, 1);
  l_syntax.useSelectionAsDefault(true);
  return l_syntax;
}

MStatus face_map_fit_comm::doIt(const MArgList& in_args) {
  MStatus l_status{};
  MArgDatabase const l_arg_data{face_map_fit_comm_syntax(), in_args, &l_status};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);

  MSelectionList l_selection{};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_arg_data.getObjects(l_selection));
  if (l_selection.length() == 0) return display_error("未选择 doodle_dna_calib_node"), MS::kFailure;

  MObject l_node{};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_selection.getDependNode(0, l_node));

  MFnDependencyNode l_fn{l_node, &l_status};
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  if (l_fn.typeId() != dna_calib_node::doodle_id) {
    return display_error("节点 {} 不是 doodle_dna_calib_node", l_fn.name()), MS::kFailure;
  }

  MPlug l_samples_plug = l_fn.findPlug(dna_calib_node::face_map_samples, false, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);

  auto l_samples = read_samples(l_samples_plug, l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  if (l_samples.empty()) return display_warning("节点上没有拟合样本, 未修改矩阵"), MS::kSuccess;

  auto l_coef = fit_with_samples(l_samples, l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);

  MPlug l_coef_plug = l_fn.findPlug(dna_calib_node::face_map_coef, false, &l_status);
  DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
  for (std::size_t l_i = 0; l_i < l_coef.size(); ++l_i) {
    MPlug l_elem = l_coef_plug.elementByLogicalIndex(static_cast<unsigned int>(l_i), &l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_status);
    DOODLE_CHECK_MSTATUS_AND_RETURN_IT(l_elem.setDouble(l_coef[l_i]));
  }

  return display_info("已用 {} 个样本拟合 {} 的映射矩阵", l_samples.size(), l_fn.name()), MS::kSuccess;
}

}  // namespace doodle::maya_plug
