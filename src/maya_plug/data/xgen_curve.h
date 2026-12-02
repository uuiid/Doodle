//
// Created by TD on 2025/9/3.
//

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace doodle::maya_plug {

struct xgen_curve_refit_option {
  double arc_step_{0.0};
  std::size_t min_cvs_{4};
  std::size_t ratio_max_{10};
  [[nodiscard]] bool enabled() const { return arc_step_ > 0.0; }
};

class xgen_curve {
 public:
  using point_t = std::array<double, 3>;

  static std::optional<xgen_curve> create(std::vector<point_t> in_cvs, const xgen_curve_refit_option& in_opt);

  [[nodiscard]] std::size_t target_count() const { return target_count_; }
  [[nodiscard]] std::vector<point_t> resample() const;
  [[nodiscard]] std::vector<double> resample_widths(const std::vector<double>& in_widths) const;

 private:
  std::vector<point_t> cvs_{};
  std::vector<double> knots_{};
  std::vector<double> arc_knots_{};
  std::size_t target_count_{};
  double length_{};

  [[nodiscard]] point_t evaluate(double in_arc_length) const;
  [[nodiscard]] double arc_length_at(double in_u) const;
};

}  // namespace doodle::maya_plug
