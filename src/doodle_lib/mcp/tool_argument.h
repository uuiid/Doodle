#pragma once

#include <doodle_core/doodle_core_fwd.h>

#include <cstddef>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace doodle::mcp {

uuid require_uuid(const nlohmann::json& in_args, const std::string& in_key);
std::optional<uuid> optional_uuid(const nlohmann::json& in_args, const std::string& in_key);
std::string require_string(const nlohmann::json& in_args, const std::string& in_key);

struct page_arg {
  std::size_t limit_{};
  std::size_t offset_{};
};

struct pagination_option {
  std::size_t default_limit_{20};
  std::size_t max_limit_{100};
  static constexpr std::size_t k_max_offset = 1'000'000;

  page_arg parse(const nlohmann::json& in_args) const;
  nlohmann::json properties() const;
};

}
