#include "mcp_server.h"

#include <doodle_core/configure/config.h>
#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/base64.h>
#include <doodle_lib/core/core_set.h>
#include <doodle_lib/logger/logger.h>
#include <doodle_lib/mcp/tool_registry.h>
#include <doodle_lib/sqlite_orm/orm/exception.h>

#include <fmt/format.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace doodle::mcp {
namespace {

using boost::beast::http::status;

std::string mcp_server_version() {
  const auto& l_version = doodle::version::build_info::get().version_str;
  return l_version.empty() ? std::string{"1.0.0"} : l_version;
}

void attach_server_info(nlohmann::json& in_result) {
  if (!in_result.contains("_meta") || !in_result.at("_meta").is_object()) in_result["_meta"] = nlohmann::json::object();
  in_result["_meta"]["io.modelcontextprotocol/serverInfo"] =
      nlohmann::json{{"name", "doodle-kitsu"}, {"version", mcp_server_version()}};
}

mcp_response_t make_error_response(
    status in_status, const nlohmann::json& in_id, mcp_error_code in_code, std::string in_message,
    nlohmann::json in_data = nullptr
) {
  return mcp_response_t{
      in_status, make_mcp_error(in_id, in_code, std::move(in_message), std::move(in_data)), true
  };
}

mcp_response_t make_tool_error_response(const nlohmann::json& in_id, std::string in_message) {
  nlohmann::json l_result = nlohmann::json::object();
  l_result["resultType"]  = "complete";
  l_result["content"]     = nlohmann::json::array(
      {nlohmann::json{{"type", "text"}, {"text", std::move(in_message)}}}
  );
  l_result["isError"] = true;
  attach_server_info(l_result);
  return mcp_response_t{boost::beast::http::status::ok, make_mcp_response(in_id, std::move(l_result)), true};
}

bool matches_mcp_name(const std::string& in_header, const std::string& in_name) {
  if (in_header.empty()) return false;
  if (in_header.starts_with("=?base64?") && in_header.ends_with("?="))
    return in_header == fmt::format("=?base64?{}?=", base64_encode(in_name));
  return in_header == in_name && std::ranges::all_of(in_header, [](unsigned char in_char) {
    return (in_char >= 0x20 && in_char <= 0x7e) || in_char == '\t';
  });
}

}  // namespace

nlohmann::json make_mcp_error(
    const nlohmann::json& in_id, mcp_error_code in_code, std::string in_message, nlohmann::json in_data
) {
  nlohmann::json l_error = nlohmann::json::object();
  l_error["code"]        = static_cast<std::int32_t>(in_code);
  l_error["message"]     = std::move(in_message);
  if (!in_data.is_null()) l_error["data"] = std::move(in_data);
  nlohmann::json l_response = nlohmann::json::object();
  l_response["jsonrpc"]     = "2.0";
  if (in_id.is_string() || in_id.is_number_integer()) l_response["id"] = in_id;
  l_response["error"]       = std::move(l_error);
  return l_response;
}

nlohmann::json make_mcp_response(const nlohmann::json& in_id, nlohmann::json in_result) {
  nlohmann::json l_response = nlohmann::json::object();
  l_response["jsonrpc"]     = "2.0";
  l_response["id"]          = in_id;
  l_response["result"]      = std::move(in_result);
  return l_response;
}

mcp_response_t handle_mcp_request(
    const nlohmann::json& in_body, const mcp_request_headers_t& in_headers, mcp_user_t& in_person
) try {
  if (!in_body.is_object())
    return make_error_response(
        status::bad_request, nullptr, mcp_error_code::invalid_request, "Request must be a JSON object"
    );

  const bool l_is_notification = !in_body.contains("id");
  const nlohmann::json l_no_id = nullptr;
  const auto& l_id = l_is_notification ? l_no_id : in_body.at("id");
  if (!l_is_notification && !l_id.is_string() && !l_id.is_number_integer())
    return make_error_response(status::bad_request, nullptr, mcp_error_code::invalid_request, "Invalid JSON-RPC id");

  if (!in_body.contains("jsonrpc") || in_body.at("jsonrpc") != "2.0" || in_body.contains("result") ||
      in_body.contains("error"))
    return make_error_response(status::bad_request, l_id, mcp_error_code::invalid_request, "Invalid JSON-RPC request");

  if (!in_body.contains("method") || !in_body.at("method").is_string() ||
      in_body.at("method").get_ref<const std::string&>().empty())
    return make_error_response(status::bad_request, l_id, mcp_error_code::invalid_request, "Invalid JSON-RPC method");

  const auto& l_method = in_body.at("method").get_ref<const std::string&>();
  if (!in_body.contains("params") || !in_body.at("params").is_object())
    return make_error_response(status::bad_request, l_id, mcp_error_code::invalid_params, "params must be an object");
  const auto& l_params = in_body.at("params");
  if (!l_params.contains("_meta") || !l_params.at("_meta").is_object())
    return make_error_response(
        status::bad_request, l_id, mcp_error_code::invalid_params,
        "Missing required _meta fields in params"
    );
  const auto& l_meta = l_params.at("_meta");
  if (!l_meta.contains("io.modelcontextprotocol/protocolVersion") ||
      !l_meta.at("io.modelcontextprotocol/protocolVersion").is_string() ||
      l_meta.at("io.modelcontextprotocol/protocolVersion") == "")
    return make_error_response(
        status::bad_request, l_id, mcp_error_code::invalid_params,
        "Missing required _meta.io.modelcontextprotocol/protocolVersion"
    );
  if (!l_meta.contains("io.modelcontextprotocol/clientCapabilities") ||
      !l_meta.at("io.modelcontextprotocol/clientCapabilities").is_object())
    return make_error_response(
        status::bad_request, l_id, mcp_error_code::invalid_params,
        "Missing required _meta.io.modelcontextprotocol/clientCapabilities"
    );

  std::string l_tool_name{};
  if (l_method == "tools/call") {
    if (!l_params.contains("name") || !l_params.at("name").is_string() ||
        l_params.at("name").get<std::string>().empty())
      return make_error_response(
          status::bad_request, l_id, mcp_error_code::invalid_params, "Invalid params: missing tool name"
      );
    l_tool_name = l_params.at("name").get<std::string>();
    if (l_params.contains("arguments") && !l_params.at("arguments").is_object())
      return make_error_response(
          status::bad_request, l_id, mcp_error_code::invalid_params, "arguments must be a JSON object"
      );
  }

  if (in_headers.protocol_version_ != l_meta.at("io.modelcontextprotocol/protocolVersion").get_ref<const std::string&>())
    return make_error_response(
        status::bad_request, l_id, mcp_error_code::header_mismatch, "Missing or mismatched MCP-Protocol-Version"
    );
  if (in_headers.method_ != l_method)
    return make_error_response(
        status::bad_request, l_id, mcp_error_code::header_mismatch, "Missing or mismatched Mcp-Method"
    );
  if (l_method == "tools/call" && !matches_mcp_name(in_headers.name_, l_tool_name))
    return make_error_response(
        status::bad_request, l_id, mcp_error_code::header_mismatch, "Missing or mismatched Mcp-Name"
    );
  if (in_headers.protocol_version_ != k_protocol_version)
    return make_error_response(
        status::bad_request, l_id, mcp_error_code::unsupported_protocol_version, "Unsupported protocol version",
        nlohmann::json{
            {"supported", nlohmann::json::array({std::string{k_protocol_version}})},
            {"requested", in_headers.protocol_version_},
        }
    );

  if (l_is_notification) return mcp_response_t{boost::beast::http::status::accepted, nlohmann::json{}, false};

  if (l_method == "server/discover") {
    nlohmann::json l_result = nlohmann::json::object();
    l_result["resultType"]  = "complete";
    l_result["supportedVersions"] = nlohmann::json::array({std::string{k_protocol_version}});
    l_result["capabilities"]      = nlohmann::json{{"tools", nlohmann::json{{"listChanged", false}}}};
    l_result["instructions"] =
        "Doodle 只读数据查询服务。所有工具只返回当前用户有权限查看的数据，参数中的 UUID 可从项目、任务、实体"
        "等查询结果获得。";
    attach_server_info(l_result);
    return mcp_response_t{
        boost::beast::http::status::ok, make_mcp_response(l_id, std::move(l_result)), true
    };
  }

  if (l_method == "tools/list") {
    const auto& l_registry = core_set::get_set().mcp_tool_registry_;
    if (!l_registry)
      return make_error_response(
          status::internal_server_error, l_id, mcp_error_code::internal_error, "MCP 工具注册表未初始化"
      );
    nlohmann::json l_result = nlohmann::json::object();
    l_result["resultType"]  = "complete";
    l_result["tools"]       = l_registry->list_tools_json();
    attach_server_info(l_result);
    return mcp_response_t{
        boost::beast::http::status::ok, make_mcp_response(l_id, std::move(l_result)), true
    };
  }

  if (l_method == "tools/call") {
    const auto& l_registry = core_set::get_set().mcp_tool_registry_;
    if (!l_registry)
      return make_error_response(
          status::internal_server_error, l_id, mcp_error_code::internal_error, "MCP 工具注册表未初始化"
      );
    auto* l_tool           = l_registry->find(l_tool_name);
    default_logger_raw()->info("MCP 工具调用 user={} tool={}", in_person.person_.email_, l_tool_name);
    if (l_tool == nullptr)
      return make_error_response(
          status::bad_request, l_id, mcp_error_code::invalid_params, fmt::format("Unknown tool: {}", l_tool_name)
      );

    const auto l_empty_args = nlohmann::json::object();
    const auto& l_args = l_params.contains("arguments") ? l_params.at("arguments") : l_empty_args;
    try {
      nlohmann::json l_structured = l_tool->call(in_person, l_args);
      nlohmann::json l_result     = nlohmann::json::object();
      l_result["resultType"]      = "complete";
      l_result["content"]         = nlohmann::json::array(
          {nlohmann::json{{"type", "text"}, {"text", l_structured.dump()}}}
      );
      l_result["structuredContent"] = std::move(l_structured);
      attach_server_info(l_result);
      return mcp_response_t{
          boost::beast::http::status::ok, make_mcp_response(l_id, std::move(l_result)), true
      };
    } catch (const doodle::doodle_error& e) {
      return make_tool_error_response(l_id, e.what());
    } catch (const doodle::orm::sqlite_orm_exception& e) {
      default_logger_raw()->log(
          log_loc(), spdlog::level::err, "MCP 工具 {} 数据库查询失败 {}", l_tool_name, e.what()
      );
      std::string l_message = "查询失败";
      if (e.code_status_() == boost::beast::http::status::not_found)
        l_message = "未找到对应记录";
      else if (e.code_status_() == boost::beast::http::status::bad_request)
        l_message = "查询参数不合法";
      return make_tool_error_response(l_id, std::move(l_message));
    } catch (const nlohmann::json::exception& e) {
      default_logger_raw()->log(
          log_loc(), spdlog::level::err, "MCP 工具 {} 参数解析失败 {}", l_tool_name, e.what()
      );
      return make_tool_error_response(l_id, "参数格式错误");
    }
  }

  return make_error_response(
      status::not_found, l_id, mcp_error_code::method_not_found, fmt::format("Method not found: {}", l_method)
  );
} catch (const std::exception& in_error) {
  default_logger_raw()->error("MCP 请求处理异常: {}", in_error.what());
  const auto l_id = in_body.find("id");
  return make_error_response(
      status::internal_server_error, l_id == in_body.end() ? nlohmann::json(nullptr) : *l_id,
      mcp_error_code::internal_error, "Internal error"
  );
}

}  // namespace doodle::mcp
