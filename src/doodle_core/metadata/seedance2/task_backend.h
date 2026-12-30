#pragma once

#include <doodle_core/doodle_core_fwd.h>

#include <magic_enum/magic_enum.hpp>

namespace doodle {

enum class DOODLE_CORE_API ai_backend {
  seedance2,
  transfer_station,
  apipy_image,
  gemini_image,
  kmt_image,
  sand,
  kling,
  pai,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    ai_backend,
    {{ai_backend::seedance2, "seedance2"},
     {ai_backend::transfer_station, "transfer_station"},
     {ai_backend::apipy_image, "apipy_image"},
     {ai_backend::gemini_image, "gemini_image"},
     {ai_backend::kmt_image, "kmt_image"},
     {ai_backend::sand, "sand"},
     {ai_backend::kling, "kling"},
     {ai_backend::pai, "pai"}}
);

}  // namespace doodle
