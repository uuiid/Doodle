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

double point_dist(const point_t& in_lhs, const point_t& in_rhs) {
  const auto l_d = point_sub(in_lhs, in_rhs);
  return std::sqrt(l_d[0] * l_d[0] + l_d[1] * l_d[1] + l_d[2] * l_d[2]);
}

point_t de_boor_evaluate(const std::vector<point_t>& in_cvs, float_t in_u, const std::vector<float_t>& in_knots);

std::vector<float_t> make_export_knots(std::size_t in_count) {
  const auto l_span = in_count > 3 ? in_count - 3 : 0;
  std::vector<float_t> l_knots{};
  l_knots.reserve(in_count + 4);
  l_knots.insert(l_knots.end(), 4, 0.f);
  for (std::size_t j = 1; j < l_span; ++j) l_knots.emplace_back(static_cast<float_t>(j));
  l_knots.insert(l_knots.end(), 4, static_cast<float_t>(l_span));
  return l_knots;
}

std::size_t find_span(std::size_t in_count, std::size_t in_degree, float_t in_u, const std::vector<float_t>& in_knots) {
  if (in_u >= in_knots[in_count]) return in_count - 1;
  if (in_u <= in_knots[in_degree]) return in_degree;
  std::size_t l_lo{in_degree};
  std::size_t l_hi{in_count};
  while (l_hi - l_lo > 1) {
    const auto l_mid = (l_lo + l_hi) / 2;
    if (in_u < in_knots[l_mid]) {
      l_hi = l_mid;
    } else {
      l_lo = l_mid;
    }
  }
  return l_lo;
}

point_t de_boor_evaluate(const std::vector<point_t>& in_cvs, float_t in_u, const std::vector<float_t>& in_knots) {
  constexpr std::size_t l_degree{3};
  const auto l_count = in_cvs.size();
  const auto l_span  = find_span(l_count, l_degree, in_u, in_knots);
  std::array<point_t, 4> l_d{};
  for (std::size_t j = 0; j <= l_degree; ++j) l_d[j] = in_cvs[j + l_span - l_degree];
  for (std::size_t r = 1; r <= l_degree; ++r) {
    for (std::size_t j = l_degree; j >= r; --j) {
      const auto l_i     = j + l_span - l_degree;
      const auto l_denom = in_knots[l_i + l_degree + 1 - r] - in_knots[l_i];
      const auto l_alpha = l_denom == 0.0 ? 0.0 : (in_u - in_knots[l_i]) / l_denom;
      l_d[j] = point_add(point_scale(l_d[j - 1], 1.0 - l_alpha), point_scale(l_d[j], l_alpha));
      if (j == r) break;
    }
  }
  return l_d[l_degree];
}

}  // namespace

std::optional<xgen_curve> xgen_curve::create(std::vector<point_t> in_cvs, const xgen_curve_refit_option& in_opt) {
  if (!in_opt.enabled() || in_cvs.size() < 4 || in_cvs.size() < in_opt.min_cvs_) return std::nullopt;

  xgen_curve l_result{};
  l_result.cvs_   = std::move(in_cvs);
  l_result.knots_ = make_export_knots(l_result.cvs_.size());

  const auto l_segment_count = l_result.cvs_.size() - 3;
  l_result.arc_knots_.resize(l_segment_count + 1, 0.0);
  constexpr std::size_t l_sub_steps{8};
  for (std::size_t i = 0; i < l_segment_count; ++i) {
    double l_length{};
    auto l_prev = de_boor_evaluate(l_result.cvs_, static_cast<float_t>(i), l_result.knots_);
    for (std::size_t k = 1; k <= l_sub_steps; ++k) {
      const auto l_u    = static_cast<float_t>(i) + static_cast<float_t>(k) / static_cast<float_t>(l_sub_steps);
      const auto l_cur  = de_boor_evaluate(l_result.cvs_, l_u, l_result.knots_);
      l_length += point_dist(l_prev, l_cur);
      l_prev = l_cur;
    }
    l_result.arc_knots_[i + 1] = l_result.arc_knots_[i] + l_length;
  }
  l_result.length_ = l_result.arc_knots_.back();

  if (!(l_result.length_ > 0.0)) return std::nullopt;

  const auto l_count     = std::ceil(l_result.length_ / in_opt.arc_step_) + 1.0;
  const auto l_min_count = std::max<std::size_t>(in_opt.min_cvs_, 4);
  const auto l_max_count = std::max(l_result.cvs_.size() * std::max<std::size_t>(in_opt.ratio_max_, 1), l_min_count);
  const auto l_need      = static_cast<std::size_t>(l_count);
  DOODLE_CHICK(
      l_need <= l_max_count,
      "xgen 曲线重采样点数 {} 超过上限 {}(控制点 {} 个 × 系数 {}), 请增大 -rs 步长(曲线长度 {})", l_need, l_max_count,
      l_result.cvs_.size(), in_opt.ratio_max_, l_result.length_
  );
  l_result.target_count_ = std::clamp(l_need, l_min_count, l_max_count);
  return l_result;
}

double xgen_curve::arc_length_at(double in_u) const {
  const auto l_segment_count = arc_knots_.size() - 1;
  const auto l_scaled        = std::clamp(in_u, 0.0, static_cast<double>(l_segment_count));
  const auto l_index         = std::min(static_cast<std::size_t>(l_scaled), l_segment_count - 1);

  auto l_t                    = std::clamp(l_scaled - static_cast<double>(l_index), 0.0, 1.0);
  const auto l_segment_length = arc_knots_[l_index + 1] - arc_knots_[l_index];
  return arc_knots_[l_index] + l_t * l_segment_length;
}

point_t xgen_curve::evaluate(double in_arc_length) const {
  const auto l_segment_count = arc_knots_.size() - 1;
  const auto l_s             = std::clamp(in_arc_length, 0.0, length_);
  const auto l_it            = std::upper_bound(arc_knots_.begin(), arc_knots_.end(), l_s);
  const auto l_index         = l_it == arc_knots_.begin()
                                   ? std::size_t{0}
                                   : std::min(static_cast<std::size_t>(l_it - arc_knots_.begin()) - 1, l_segment_count - 1);

  const auto l_segment_length = arc_knots_[l_index + 1] - arc_knots_[l_index];
  if (!(l_segment_length > 0.0)) return cvs_[l_index];

  auto l_t = std::clamp((l_s - arc_knots_[l_index]) / l_segment_length, 0.0, 1.0);
  for (std::size_t l_iter = 0; l_iter < 16; ++l_iter) {
    const auto l_u     = static_cast<float_t>(l_index) + static_cast<float_t>(l_t);
    const auto l_cur   = de_boor_evaluate(cvs_, l_u, knots_);
    const auto l_probe = arc_knots_[l_index] + l_t * l_segment_length;
    const auto l_error = l_probe - l_s;
    if (std::abs(l_error) < 1e-10 * std::max(1.0, length_)) break;
    const auto l_step_u = 1e-4;
    const auto l_next   = de_boor_evaluate(cvs_, l_u + static_cast<float_t>(l_step_u), knots_);
    const auto l_speed  = point_dist(l_cur, l_next) / l_step_u;
    if (!(l_speed > 1e-12)) break;
    l_t = std::clamp(l_t - l_error / l_speed, 0.0, 1.0);
  }
  return de_boor_evaluate(cvs_, static_cast<float_t>(l_index) + static_cast<float_t>(l_t), knots_);
}

std::vector<point_t> xgen_curve::resample() const {
  std::vector<point_t> l_points(target_count_);
  for (std::size_t i = 0; i < target_count_; ++i) {
    const auto l_ratio = target_count_ == 1 ? 0.0 : static_cast<double>(i) / static_cast<double>(target_count_ - 1);
    l_points[i]        = evaluate(l_ratio * length_);
  }
  // 这里只按弧长重采样, 不再把重采样点插值反解回控制点:
  // 重采样点数往往远多于原始控制点, 反解的系数矩阵随点数增加急剧病态
  // (十几点的主元量级约 1e-2, 上百点会掉到 1e-12), 插值会把浮点误差
  // 放大上万倍, 控制点飞出型值点包围盒, 渲染成打圈/螺旋。
  // 重采样点已经足够密, 直接作为控制点即可保持形态。
  return l_points;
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
