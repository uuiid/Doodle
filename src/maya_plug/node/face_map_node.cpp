//
// Created by TD on 2026/12/7.
//

#include "face_map_node.h"

#include <maya_plug/data/face_map_data.h>
#include <maya_plug/data/maya_display.h>
#include <maya_plug/exception/exception.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <maya/MArrayDataBuilder.h>
#include <maya/MArrayDataHandle.h>
#include <maya/MDataBlock.h>
#include <maya/MFnNumericAttribute.h>
#include <maya/MPlug.h>
#include <maya/MTypeId.h>
#include <string>

namespace doodle::maya_plug {

MTypeId doodle_face_map_node::doodle_id{0x00000002};

MObject doodle_face_map_node::g_ctrl{};
MObject doodle_face_map_node::semantic{};
MObject doodle_face_map_node::dna_out{};

class doodle_face_map_node::impl_t {
 public:
  static constexpr std::size_t k_semantic_offset{27};
  static constexpr std::size_t k_max_channels{face_map::k_channel_count};
  static constexpr double k_change_epsilon{1e-6};

  std::array<double, face_map::k_input_count> last_value_{};
  bool has_cache_{false};

  static void accumulate(
      const std::array<double, k_semantic_offset>& in_g,
      const std::array<double, face_map::k_channel_count - k_semantic_offset>& in_s,
      std::array<double, face_map::k_input_count>& io_out
  ) {
    for (std::size_t l_c = 0; l_c < k_max_channels; ++l_c) {
      const double l_value = l_c < k_semantic_offset ? in_g[l_c] : in_s[l_c - k_semantic_offset];
      if (l_value == 0.0) continue;
      const double* l_row = face_map::k_channel_coef.data() + l_c * face_map::k_input_count;
      for (std::size_t l_i = 0; l_i < face_map::k_input_count; ++l_i) {
        io_out[l_i] += l_row[l_i] * l_value;
      }
    }
  }

  bool changed(std::size_t in_index, double in_value) const {
    if (!has_cache_) return true;
    return std::abs(last_value_[in_index] - in_value) > k_change_epsilon;
  }
};

void* doodle_face_map_node::creator() { return new doodle_face_map_node{}; }
doodle_face_map_node::impl_t* doodle_face_map_node::impl() { return p_i.get(); }

void doodle_face_map_node::postConstructor() {}

MStatus doodle_face_map_node::initialize() {
  MStatus l_status{};

  {
    MFnNumericAttribute l_attr{};
    g_ctrl = l_attr.create("g_ctrl", "gct", MFnNumericData::kDouble, 0.0, &l_status);
    maya_chick(l_status);
    l_attr.setStorable(true);
    l_attr.setReadable(true);
    l_attr.setWritable(true);
    l_attr.setArray(true);
    l_attr.setUsesArrayDataBuilder(true);
    maya_chick(addAttribute(g_ctrl));
  }

  {
    MFnNumericAttribute l_attr{};
    semantic = l_attr.create("semantic", "sem", MFnNumericData::kDouble, 0.0, &l_status);
    maya_chick(l_status);
    l_attr.setStorable(true);
    l_attr.setReadable(true);
    l_attr.setWritable(true);
    l_attr.setArray(true);
    l_attr.setUsesArrayDataBuilder(true);
    maya_chick(addAttribute(semantic));
  }

  {
    MFnNumericAttribute l_attr{};
    dna_out = l_attr.create("dna_out", "dno", MFnNumericData::kDouble, 0.0, &l_status);
    maya_chick(l_status);
    l_attr.setStorable(false);
    l_attr.setReadable(true);
    l_attr.setWritable(false);
    l_attr.setArray(true);
    l_attr.setUsesArrayDataBuilder(true);
    maya_chick(addAttribute(dna_out));
  }

  maya_chick(attributeAffects(g_ctrl, dna_out));
  maya_chick(attributeAffects(semantic, dna_out));

  return l_status;
}

MStatus doodle_face_map_node::compute(const MPlug& in_plug, MDataBlock& in_data_block) {
  if (in_plug != dna_out) return MS::kUnknownParameter;

  std::array<double, impl_t::k_semantic_offset> l_g{};
  std::array<double, face_map::k_channel_count - impl_t::k_semantic_offset> l_s{};

  {
    MStatus l_status{};
    MArrayDataHandle l_handle = in_data_block.inputArrayValue(g_ctrl, &l_status);
    maya_chick(l_status);
    const auto l_count = l_handle.elementCount();
    for (std::size_t l_i = 0; l_i < l_count && l_i < l_g.size(); ++l_i) {
      l_handle.jumpToArrayElement(static_cast<unsigned int>(l_i));
      l_g[l_i] = l_handle.inputValue().asDouble();
    }
  }

  {
    MStatus l_status{};
    MArrayDataHandle l_handle = in_data_block.inputArrayValue(semantic, &l_status);
    maya_chick(l_status);
    const auto l_count = l_handle.elementCount();
    for (std::size_t l_i = 0; l_i < l_count && l_i < l_s.size(); ++l_i) {
      l_handle.jumpToArrayElement(static_cast<unsigned int>(l_i));
      l_s[l_i] = l_handle.inputValue().asDouble();
    }
  }

  std::array<double, face_map::k_input_count> l_values{};
  impl_t::accumulate(l_g, l_s, l_values);

  MStatus l_status{};
  MArrayDataHandle l_out = in_data_block.outputArrayValue(dna_out, &l_status);
  maya_chick(l_status);

  std::array<double, face_map::k_input_count> l_clamped{};
  for (std::size_t l_i = 0; l_i < face_map::k_input_count; ++l_i) {
    l_clamped[l_i] = std::clamp(l_values[l_i], 0.0, 1.0);
  }

  if (!impl()->has_cache_) {
    MArrayDataBuilder l_builder = l_out.builder(&l_status);
    maya_chick(l_status);
    for (std::size_t l_i = 0; l_i < face_map::k_input_count; ++l_i) {
      MDataHandle l_element = l_builder.addElement(static_cast<unsigned int>(l_i), &l_status);
      maya_chick(l_status);
      l_element.setDouble(l_clamped[l_i]);
    }
    maya_chick(l_out.set(l_builder));
    impl()->last_value_ = l_clamped;
    impl()->has_cache_  = true;
    return MS::kSuccess;
  }

  for (std::size_t l_i = 0; l_i < face_map::k_input_count; ++l_i) {
    if (!impl()->changed(l_i, l_clamped[l_i])) continue;
    maya_chick(l_out.jumpToArrayElement(static_cast<unsigned int>(l_i)));
    MDataHandle l_element = l_out.inputValue(&l_status);
    maya_chick(l_status);
    l_element.setDouble(l_clamped[l_i]);
  }

  impl()->last_value_ = l_clamped;
  return MS::kSuccess;
}

doodle_face_map_node::doodle_face_map_node() : p_i{new impl_t{}} {}
doodle_face_map_node::~doodle_face_map_node() = default;
}  // namespace doodle::maya_plug
