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
#include <vector>

namespace doodle::maya_plug {

MTypeId doodle_face_map_node::doodle_id{0x00000002};

MObject doodle_face_map_node::g_ctrl{};
MObject doodle_face_map_node::semantic{};
MObject doodle_face_map_node::dna_out{};

class doodle_face_map_node::impl_t {
 public:
  static constexpr std::size_t k_semantic_offset{27};
  static constexpr std::size_t k_max_channels{face_map::k_channel_count};

  static constexpr bool is_semantic(std::size_t in_index) { return in_index >= k_semantic_offset; }

  static double contribution(std::size_t in_in, const std::vector<double>& in_g, const std::vector<double>& in_s) {
    double l_sum{};
    for (std::size_t l_c = 0; l_c < k_max_channels; ++l_c) {
      const double l_coef = face_map::k_channel_coef[l_c * face_map::k_input_count + in_in];
      if (l_coef == 0.0) continue;
      const double l_value = is_semantic(l_c) ? in_s[l_c - k_semantic_offset] : in_g[l_c];
      l_sum += l_coef * l_value;
    }
    return l_sum;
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

  std::vector<double> l_g(impl_t::k_semantic_offset, 0.0);
  std::vector<double> l_s(face_map::k_channel_count - impl_t::k_semantic_offset, 0.0);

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

  MStatus l_status{};
  MArrayDataHandle l_out     = in_data_block.outputArrayValue(dna_out, &l_status);
  maya_chick(l_status);
  MArrayDataBuilder l_builder = l_out.builder(&l_status);
  maya_chick(l_status);

  for (std::size_t l_i = 0; l_i < face_map::k_input_count; ++l_i) {
    const double l_value = std::clamp(impl_t::contribution(l_i, l_g, l_s), 0.0, 1.0);
    MDataHandle l_element = l_builder.addElement(static_cast<unsigned int>(l_i), &l_status);
    maya_chick(l_status);
    l_element.setDouble(l_value);
  }

  maya_chick(l_out.set(l_builder));
  maya_chick(l_out.setAllClean());
  return MS::kSuccess;
}

doodle_face_map_node::doodle_face_map_node() : p_i{new impl_t{}} {}
doodle_face_map_node::~doodle_face_map_node() = default;
}  // namespace doodle::maya_plug
