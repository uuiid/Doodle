#include "face_map_data.h"

namespace doodle::maya_plug::face_map {

static_assert(k_input_count * k_channel_count == k_channel_coef_pos.size());
static_assert(k_input_count * k_channel_count == k_channel_coef_neg.size());
static_assert(k_channel_names.size() == k_channel_count);

}  // namespace doodle::maya_plug::face_map
