#include "tool_argument.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/global_function.h>

#include <cstdint>
#include <nlohmann/json.hpp>

namespace doodle::mcp {
namespace {

uuid parse_uuid_value(const nlohmann::json& in_value, const std::string& in_key) {
  DOODLE_CHICK(in_value.is_string(), "参数 {} 必须是 UUID 字符串", in_key);
  try {
    return from_uuid_str(in_value.get_ref<const std::string&>());
  } catch (const std::runtime_error&) {
    throw_exception(doodle_error{"参数 {} 不是合法的 UUID", in_key});
  }
}

std::size_t pagination_value(
    const nlohmann::json& in_args, const std::string& in_key, std::size_t in_default, std::size_t in_min,
    std::size_t in_max
) {
  const auto l_it = in_args.find(in_key);
  if (l_it == in_args.end() || l_it->is_null()) return in_default;
  DOODLE_CHICK(l_it->is_number_integer(), "参数 {} 必须是整数", in_key);
  DOODLE_CHICK(*l_it >= in_min && *l_it <= in_max, "参数 {} 超出范围 [{}, {}]", in_key, in_min, in_max);
  return l_it->get<std::size_t>();
}

}

std::string require_string(const nlohmann::json& in_args, const std::string& in_key) {
  const auto l_it = in_args.find(in_key);
  DOODLE_CHICK(l_it != in_args.end() && l_it->is_string(), "缺少字符串参数 {}", in_key);
  const auto& l_value = l_it->get_ref<const std::string&>();
  DOODLE_CHICK(!l_value.empty(), "参数 {} 不能为空", in_key);
  return l_value;
}

uuid require_uuid(const nlohmann::json& in_args, const std::string& in_key) {
  const auto l_it = in_args.find(in_key);
  DOODLE_CHICK(l_it != in_args.end() && l_it->is_string(), "缺少字符串参数 {}", in_key);
  return parse_uuid_value(*l_it, in_key);
}

std::optional<uuid> optional_uuid(const nlohmann::json& in_args, const std::string& in_key) {
  const auto l_it = in_args.find(in_key);
  if (l_it == in_args.end() || l_it->is_null()) return std::nullopt;
  return parse_uuid_value(*l_it, in_key);
}

page_arg pagination_option::parse(const nlohmann::json& in_args) const {
  return {pagination_value(in_args, "limit", default_limit_, 1, max_limit_),
          pagination_value(in_args, "offset", 0, 0, k_max_offset)};
}

}
