#include <maya_plug/data/xgen_curve.h>

#include <doodle_core/exception/exception.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace doodle::maya_plug {

namespace {

constexpr std::size_t k_gauss_node_count{5};

constexpr std::array<double, k_gauss_node_count> k_gauss_abscissae{
    -0.9061798459386640, -0.5384693101056831, 0.0, 0.5384693101056831, 0.9061798459386640
};

constexpr std::array<double, k_gauss_node_count> k_gauss_weights{
    0.2369268850561891, 0.4786286704993665, 0.5688888888888889, 0.4786286704993665, 0.2369268850561891
};

using point_t   = xgen_curve::point_t;
using bezier_t  = std::array<point_t, 4>;
using float_t   = double;

point_t point_add(const point_t& in_lhs, const point_t& in_rhs) {
  return {in_lhs[0] + in_rhs[0], in_lhs[1] + in_rhs[1], in_lhs[2] + in_rhs[2]};
}

point_t point_sub(const point_t& in_lhs, const point_t& in_rhs) {
  return {in_lhs[0] - in_rhs[0], in_lhs[1] - in_rhs[1], in_lhs[2] - in_rhs[2]};
}

point_t point_scale(const point_t& in_p, double in_s) { return {in_p[0] * in_s, in_p[1] * in_s, in_p[2] * in_s}; }

std::vector<float_t> solve_dense(std::vector<std::vector<float_t>> in_matrix, std::vector<float_t> in_rhs) {
  const auto l_n = in_rhs.size();
  for (std::size_t col = 0; col < l_n; ++col) {
    auto l_pivot = col;
    for (std::size_t r = col + 1; r < l_n; ++r) {
      if (std::abs(in_matrix[r][col]) > std::abs(in_matrix[l_pivot][col])) l_pivot = r;
    }
    DOODLE_CHICK(std::abs(in_matrix[l_pivot][col]) > 1e-14, "xgen 曲线反解的系数矩阵奇异, 列 {}", col);
    std::swap(in_matrix[col], in_matrix[l_pivot]);
    std::swap(in_rhs[col], in_rhs[l_pivot]);
    for (std::size_t r = col + 1; r < l_n; ++r) {
      const auto l_factor = in_matrix[r][col] / in_matrix[col][col];
      if (l_factor == 0.0) continue;
      for (std::size_t c = col; c < l_n; ++c) in_matrix[r][c] -= l_factor * in_matrix[col][c];
      in_rhs[r] -= l_factor * in_rhs[col];
    }
  }
  std::vector<float_t> l_result(l_n);
  for (std::size_t r = l_n; r > 0; --r) {
    const auto l_row = r - 1;
    auto l_sum       = in_rhs[l_row];
    for (std::size_t c = l_row + 1; c < l_n; ++c) l_sum -= in_matrix[l_row][c] * l_result[c];
    l_result[l_row] = l_sum / in_matrix[l_row][l_row];
  }
  return l_result;
}

bezier_t bezier_of_segment(const point_t& in_p0, const point_t& in_p1, const point_t& in_p2, const point_t& in_p3) {
  return {
      in_p0,
      point_scale(point_add(point_scale(in_p0, 2.0), in_p1), 1.0 / 3.0),
      point_scale(point_add(point_scale(in_p1, 2.0), in_p2), 1.0 / 3.0),
      in_p1,
  };
}

point_t bezier_evaluate(const bezier_t& in_b, double in_t) {
  const auto l_u = 1.0 - in_t;
  std::array<point_t, 4> l_work = in_b;
  for (std::size_t l_round = 3; l_round > 0; --l_round) {
    for (std::size_t i = 0; i < l_round; ++i) {
      l_work[i] = point_add(point_scale(l_work[i], l_u), point_scale(l_work[i + 1], in_t));
    }
  }
  return l_work[0];
}

point_t bezier_derivative(const bezier_t& in_b, double in_t) {
  std::array<point_t, 3> l_derivative{
      point_scale(point_sub(in_b[1], in_b[0]), 3.0),
      point_scale(point_sub(in_b[2], in_b[1]), 3.0),
      point_scale(point_sub(in_b[3], in_b[2]), 3.0),
  };
  const auto l_u = 1.0 - in_t;
  for (std::size_t l_round = 2; l_round > 0; --l_round) {
    for (std::size_t i = 0; i < l_round; ++i) {
      l_derivative[i] = point_add(point_scale(l_derivative[i], l_u), point_scale(l_derivative[i + 1], in_t));
    }
  }
  return l_derivative[0];
}

double bezier_speed(const bezier_t& in_b, double in_t) {
  const auto l_d = bezier_derivative(in_b, in_t);
  return std::sqrt(l_d[0] * l_d[0] + l_d[1] * l_d[1] + l_d[2] * l_d[2]);
}

double bezier_length(const bezier_t& in_b) {
  double l_sum{};
  for (std::size_t i = 0; i < k_gauss_node_count; ++i) {
    const auto l_t = 0.5 * (k_gauss_abscissae[i] + 1.0);
    l_sum += k_gauss_weights[i] * bezier_speed(in_b, l_t);
  }
  return 0.5 * l_sum;
}

std::vector<float_t> make_export_knots(std::size_t in_count) {
  const auto l_span = in_count > 3 ? in_count - 3 : 0;
  std::vector<float_t> l_knots{};
  l_knots.reserve(in_count + 4);
  l_knots.insert(l_knots.end(), 4, 0.f);
  for (std::size_t j = 1; j < l_span; ++j) l_knots.emplace_back(static_cast<float_t>(j));
  l_knots.insert(l_knots.end(), 4, static_cast<float_t>(l_span));
  return l_knots;
}

float_t basis_value(std::size_t in_index, std::size_t in_degree, float_t in_u, const std::vector<float_t>& in_knots) {
  if (in_degree == 0) {
    const auto l_inside = in_knots[in_index] <= in_u && in_u < in_knots[in_index + 1];
    const auto l_last   = in_u >= in_knots.back() && in_knots[in_index] <= in_u && in_u <= in_knots[in_index + 1];
    return (l_inside || l_last) ? 1.f : 0.f;
  }
  float_t l_value{};
  if (in_knots[in_index + in_degree] != in_knots[in_index]) {
    l_value += (in_u - in_knots[in_index]) / (in_knots[in_index + in_degree] - in_knots[in_index]) *
               basis_value(in_index, in_degree - 1, in_u, in_knots);
  }
  if (in_knots[in_index + in_degree + 1] != in_knots[in_index + 1]) {
    l_value += (in_knots[in_index + in_degree + 1] - in_u) /
               (in_knots[in_index + in_degree + 1] - in_knots[in_index + 1]) *
               basis_value(in_index + 1, in_degree - 1, in_u, in_knots);
  }
  return l_value;
}

std::vector<point_t> fit_controls(const std::vector<point_t>& in_points) {
  const auto l_n = in_points.size();
  DOODLE_CHICK(l_n >= 4, "xgen 曲线反解至少需要 4 个型值点, 实际 {}", l_n);

  const auto l_knots = make_export_knots(l_n);
  const auto l_lo    = l_knots[0];
  const auto l_hi    = l_knots.back() > l_lo ? l_knots.back() : l_lo + 1.f;

  std::vector<std::vector<float_t>> l_matrix(l_n, std::vector<float_t>(l_n, 0.f));
  for (std::size_t j = 0; j < l_n; ++j) {
    const auto l_u = l_lo + (l_hi - l_lo) * static_cast<float_t>(j) / static_cast<float_t>(l_n - 1);
    for (std::size_t i = 0; i < l_n; ++i) l_matrix[j][i] = basis_value(i, 3, l_u, l_knots);
  }

  std::vector<point_t> l_controls(l_n);
  for (std::size_t k = 0; k < 3; ++k) {
    std::vector<float_t> l_rhs(l_n);
    for (std::size_t j = 0; j < l_n; ++j) l_rhs[j] = static_cast<float_t>(in_points[j][k]);
    const auto l_solved = solve_dense(l_matrix, l_rhs);
    for (std::size_t j = 0; j < l_n; ++j) l_controls[j][k] = l_solved[j];
  }
  return l_controls;
}


}  // namespace

std::optional<xgen_curve> xgen_curve::create(std::vector<point_t> in_cvs, const xgen_curve_refit_option& in_opt) {
  if (!in_opt.enabled() || in_cvs.size() < 4 || in_cvs.size() < in_opt.min_cvs_) return std::nullopt;

  xgen_curve l_result{};
  l_result.cvs_ = std::move(in_cvs);

  const auto l_segment_count = l_result.cvs_.size() - 3;
  l_result.arc_knots_.resize(l_segment_count + 1, 0.0);
  for (std::size_t i = 0; i < l_segment_count; ++i) {
    const auto l_bezier = bezier_of_segment(
        l_result.cvs_[i], l_result.cvs_[i + 1], l_result.cvs_[i + 2], l_result.cvs_[i + 3]
    );
    l_result.arc_knots_[i + 1] = l_result.arc_knots_[i] + bezier_length(l_bezier);
  }
  l_result.length_ = l_result.arc_knots_.back();

  if (!(l_result.length_ > 0.0)) return std::nullopt;

  const auto l_count = std::ceil(l_result.length_ / in_opt.arc_step_) + 1.0;
  const auto l_min_count = std::max<std::size_t>(in_opt.min_cvs_, 4);
  l_result.target_count_ =
      std::clamp(static_cast<std::size_t>(l_count), l_min_count, std::max(in_opt.max_cvs_, l_min_count));
  return l_result;
}

double xgen_curve::arc_length_at(double in_u) const {
  const auto l_segment_count = arc_knots_.size() - 1;
  const auto l_scaled        = std::clamp(in_u, 0.0, static_cast<double>(l_segment_count));
  const auto l_index         = std::min(static_cast<std::size_t>(l_scaled), l_segment_count - 1);
  const auto l_bezier =
      bezier_of_segment(cvs_[l_index], cvs_[l_index + 1], cvs_[l_index + 2], cvs_[l_index + 3]);

  auto l_t                    = std::clamp(l_scaled - static_cast<double>(l_index), 0.0, 1.0);
  const auto l_target         = arc_knots_[l_index] + l_t * (arc_knots_[l_index + 1] - arc_knots_[l_index]);
  const auto l_segment_length = arc_knots_[l_index + 1] - arc_knots_[l_index];
  if (!(l_segment_length > 0.0)) return arc_knots_[l_index];

  for (std::size_t l_iter = 0; l_iter < 8; ++l_iter) {
    const auto l_current = arc_knots_[l_index] + l_t * l_segment_length;
    const auto l_error   = l_current - l_target;
    if (std::abs(l_error) < 1e-12 * std::max(1.0, length_)) break;
    const auto l_speed = bezier_speed(l_bezier, l_t);
    if (!(l_speed > 1e-12)) break;
    const auto l_next = l_t - l_error / l_speed;
    l_t               = std::clamp(l_next, 0.0, 1.0);
  }
  return arc_knots_[l_index] + l_t * l_segment_length;
}

point_t xgen_curve::evaluate(double in_arc_length) const {
  const auto l_segment_count = arc_knots_.size() - 1;
  const auto l_s             = std::clamp(in_arc_length, 0.0, length_);
  const auto l_it            = std::upper_bound(arc_knots_.begin(), arc_knots_.end(), l_s);
  const auto l_index         = l_it == arc_knots_.begin()
                                   ? std::size_t{0}
                                   : std::min(static_cast<std::size_t>(l_it - arc_knots_.begin()) - 1, l_segment_count - 1);
  const auto l_bezier =
      bezier_of_segment(cvs_[l_index], cvs_[l_index + 1], cvs_[l_index + 2], cvs_[l_index + 3]);

  const auto l_segment_length = arc_knots_[l_index + 1] - arc_knots_[l_index];
  if (!(l_segment_length > 0.0)) return cvs_[l_index];

  auto l_t = std::clamp((l_s - arc_knots_[l_index]) / l_segment_length, 0.0, 1.0);
  for (std::size_t l_iter = 0; l_iter < 8; ++l_iter) {
    const auto l_current = arc_knots_[l_index] + l_t * l_segment_length;
    const auto l_error   = l_current - l_s;
    if (std::abs(l_error) < 1e-12 * std::max(1.0, length_)) break;
    const auto l_speed = bezier_speed(l_bezier, l_t);
    if (!(l_speed > 1e-12)) break;
    l_t = std::clamp(l_t - l_error / l_speed, 0.0, 1.0);
  }
  return bezier_evaluate(l_bezier, l_t);
}

std::vector<point_t> xgen_curve::resample() const {
  std::vector<point_t> l_points(target_count_);
  for (std::size_t i = 0; i < target_count_; ++i) {
    const auto l_ratio = target_count_ == 1 ? 0.0 : static_cast<double>(i) / static_cast<double>(target_count_ - 1);
    l_points[i]        = evaluate(l_ratio * length_);
  }
  return fit_controls(l_points);
}

std::vector<double> xgen_curve::resample_widths(const std::vector<double>& in_widths) const {
  if (in_widths.empty()) return {};
  if (in_widths.size() == 1) return std::vector<double>(target_count_, in_widths[0]);

  std::vector<double> l_positions(in_widths.size());
  for (std::size_t i = 0; i < in_widths.size(); ++i) {
    l_positions[i] = arc_length_at(static_cast<double>(i));
  }
  for (std::size_t i = 1; i < l_positions.size(); ++i) {
    if (l_positions[i] < l_positions[i - 1]) l_positions[i] = l_positions[i - 1];
  }
  if (!(l_positions.back() > 0.0)) return std::vector<double>(target_count_, in_widths.back());

  std::vector<double> l_result(target_count_);
  for (std::size_t i = 0; i < target_count_; ++i) {
    const auto l_ratio = target_count_ == 1 ? 0.0 : static_cast<double>(i) / static_cast<double>(target_count_ - 1);
    const auto l_s     = l_ratio * l_positions.back();
    const auto l_it    = std::upper_bound(l_positions.begin(), l_positions.end(), l_s);
    if (l_it == l_positions.begin()) {
      l_result[i] = in_widths.front();
    } else if (l_it == l_positions.end()) {
      l_result[i] = in_widths.back();
    } else {
      const auto l_hi    = static_cast<std::size_t>(l_it - l_positions.begin());
      const auto l_lo    = l_hi - 1;
      const auto l_span  = l_positions[l_hi] - l_positions[l_lo];
      const auto l_alpha = l_span > 0.0 ? (l_s - l_positions[l_lo]) / l_span : 0.0;
      l_result[i]        = in_widths[l_lo] + l_alpha * (in_widths[l_hi] - in_widths[l_lo]);
    }
  }
  return l_result;
}

}  // namespace doodle::maya_plug
