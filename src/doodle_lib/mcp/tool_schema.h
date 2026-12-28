#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace doodle::mcp {

nlohmann::json uuid_property(std::string in_description);
nlohmann::json make_input_schema(nlohmann::json in_properties, std::vector<std::string> in_required = {});
void validate_argument_keys(const nlohmann::json& in_args, const nlohmann::json& in_schema);

}
