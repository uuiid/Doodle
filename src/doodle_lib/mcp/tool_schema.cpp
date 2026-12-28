#include "tool_schema.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/mcp/tool_argument.h>

namespace doodle::mcp {

using json = nlohmann::json;

json uuid_property(std::string in_description) {
  return json{{"type", "string"}, {"description", std::move(in_description)}};
}

json pagination_option::properties() const {
  return json{
      {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", max_limit_}, {"default", default_limit_},
                 {"description", "返回条数上限"}}},
      {"offset", {{"type", "integer"}, {"minimum", 0}, {"maximum", k_max_offset}, {"default", 0},
                  {"description", "分页偏移量"}}},
  };
}

json make_input_schema(json in_properties, std::vector<std::string> in_required) {
  json l_schema = {{"type", "object"}, {"properties", std::move(in_properties)}, {"additionalProperties", false}};
  if (!in_required.empty()) l_schema["required"] = std::move(in_required);
  return l_schema;
}

void validate_argument_keys(const json& in_args, const json& in_schema) {
  DOODLE_CHICK(in_args.is_object(), "arguments 必须是 JSON 对象");
  const auto& l_properties = in_schema.at("properties");
  if (l_properties.empty()) {
    DOODLE_CHICK(in_args.empty(), "该工具不接受任何参数");
    return;
  }
  for (auto l_it = in_args.begin(); l_it != in_args.end(); ++l_it) {
    DOODLE_CHICK(l_properties.contains(l_it.key()), "不支持的参数: {}", l_it.key());
  }
}

}
