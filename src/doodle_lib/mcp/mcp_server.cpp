#include "mcp_server.h"

#include <doodle_core/configure/config.h>
#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/base64.h>
#include <doodle_lib/core/core_set.h>
#include <doodle_lib/logger/logger.h>
#include <doodle_lib/mcp/tool_registry.h>
#include <doodle_lib/sqlite_orm/orm/exception.h>

#include <fmt/format.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace doodle::mcp {
namespace {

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
    boost::beast::http::status in_status, const nlohmann::json& in_id, std::int32_t in_code, std::string in_message,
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

std::optional<std::string> decode_mcp_header_value(std::string_view in_value) {
  constexpr std::string_view l_prefix{"=?base64?"};
  constexpr std::string_view l_suffix{"?="};
  const bool l_has_prefix = in_value.starts_with(l_prefix);
  const bool l_has_suffix = in_value.ends_with(l_suffix);
  if (!l_has_prefix && !l_has_suffix) return std::string{in_value};
  if (!l_has_prefix || !l_has_suffix || in_value.size() < l_prefix.size() + l_suffix.size()) return std::nullopt;
  const std::string l_payload{
      in_value.substr(l_prefix.size(), in_value.size() - l_prefix.size() - l_suffix.size())
  };
  auto l_decoded = base64_decode(l_payload);
  if (l_decoded.empty() && !l_payload.empty()) return std::nullopt;
  return l_decoded;
}

}  // namespace

nlohmann::json make_mcp_error(
    const nlohmann::json& in_id, std::int32_t in_code, std::string in_message, nlohmann::json in_data
) {
  nlohmann::json l_error = nlohmann::json::object();
  l_error["code"]        = in_code;
  l_error["message"]     = std::move(in_message);
  if (!in_data.is_null()) l_error["data"] = std::move(in_data);
  nlohmann::json l_response = nlohmann::json::object();
  l_response["jsonrpc"]     = "2.0";
  l_response["id"]          = in_id;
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
) {
  const nlohmann::json l_null_id = nullptr;
  if (!in_body.is_object())
    return make_error_response(
        boost::beast::http::status::bad_request, l_null_id, -32600, "Request must be a JSON object"
    );

  const bool l_is_notification = !in_body.contains("id");
  const nlohmann::json l_id    = l_is_notification ? l_null_id : in_body.at("id");
  if (!l_is_notification && !(l_id.is_string() || l_id.is_number() || l_id.is_null()))
    return make_error_response(boost::beast::http::status::bad_request, l_null_id, -32600, "Invalid JSON-RPC id");

  if (!in_body.contains("jsonrpc") || !in_body.at("jsonrpc").is_string() ||
      in_body.at("jsonrpc").get<std::string>() != "2.0")
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32600, "Invalid JSON-RPC version"
    );

  if (!in_body.contains("method") || !in_body.at("method").is_string() ||
      in_body.at("method").get<std::string>().empty())
    return make_error_response(boost::beast::http::status::bad_request, l_id, -32600, "Invalid JSON-RPC method");

  const std::string l_method = in_body.at("method").get<std::string>();
  nlohmann::json l_params    = nlohmann::json::object();
  if (in_body.contains("params")) {
    if (!in_body.at("params").is_object())
      return make_error_response(
          boost::beast::http::status::bad_request, l_id, -32600, "params must be a JSON object"
      );
    l_params = in_body.at("params");
  }

  if (in_headers.protocol_version_.empty())
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32020, "Missing MCP-Protocol-Version header"
    );
  if (in_headers.protocol_version_ != k_protocol_version)
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32022, "Unsupported protocol version",
        nlohmann::json{
            {"supported", nlohmann::json::array({std::string{k_protocol_version}})},
            {"requested", in_headers.protocol_version_},
        }
    );

  if (in_headers.method_.empty() || in_headers.method_ != l_method)
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32020,
        fmt::format("Header mismatch: Mcp-Method '{}' does not match body method '{}'", in_headers.method_, l_method)
    );

  if (!l_params.contains("_meta") || !l_params.at("_meta").is_object())
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32600,
        "Missing required _meta fields in params"
    );
  const auto& l_meta = l_params.at("_meta");
  if (!l_meta.contains("io.modelcontextprotocol/protocolVersion") ||
      !l_meta.at("io.modelcontextprotocol/protocolVersion").is_string())
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32600,
        "Missing required _meta.io.modelcontextprotocol/protocolVersion"
    );
  const std::string l_meta_version = l_meta.at("io.modelcontextprotocol/protocolVersion").get<std::string>();
  if (l_meta_version != in_headers.protocol_version_)
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32020,
        fmt::format(
            "Header mismatch: MCP-Protocol-Version '{}' does not match _meta '{}'", in_headers.protocol_version_,
            l_meta_version
        )
    );
  if (!l_meta.contains("io.modelcontextprotocol/clientCapabilities") ||
      !l_meta.at("io.modelcontextprotocol/clientCapabilities").is_object())
    return make_error_response(
        boost::beast::http::status::bad_request, l_id, -32600,
        "Missing required _meta.io.modelcontextprotocol/clientCapabilities"
    );

  std::string l_tool_name{};
  if (l_method == "tools/call") {
    if (!l_params.contains("name") || !l_params.at("name").is_string() ||
        l_params.at("name").get<std::string>().empty())
      return make_error_response(
          boost::beast::http::status::bad_request, l_id, -32602, "Invalid params: missing tool name"
      );
    l_tool_name                 = l_params.at("name").get<std::string>();
    auto l_decoded_header_name = decode_mcp_header_value(in_headers.name_);
    if (!l_decoded_header_name)
      return make_error_response(
          boost::beast::http::status::bad_request, l_id, -32020, "Header mismatch: invalid Mcp-Name encoding"
      );
    if (in_headers.name_.empty())
      return make_error_response(
          boost::beast::http::status::bad_request, l_id, -32020, "Missing Mcp-Name header"
      );
    if (*l_decoded_header_name != l_tool_name)
      return make_error_response(
          boost::beast::http::status::bad_request, l_id, -32020,
          fmt::format(
              "Header mismatch: Mcp-Name '{}' does not match body value '{}'", *l_decoded_header_name, l_tool_name
          )
      );
  }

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
          boost::beast::http::status::internal_server_error, l_id, -32603, "MCP 工具注册表未初始化"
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
          boost::beast::http::status::internal_server_error, l_id, -32603, "MCP 工具注册表未初始化"
      );
    const auto* l_tool     = l_registry->find(l_tool_name);
    default_logger_raw()->info("MCP 工具调用 user={} tool={}", in_person.person_.email_, l_tool_name);
    if (l_tool == nullptr)
      return mcp_response_t{
          boost::beast::http::status::ok,
          make_mcp_error(l_id, -32602, fmt::format("Unknown tool: {}", l_tool_name)), true
      };

    nlohmann::json l_args = nlohmann::json::object();
    if (l_params.contains("arguments")) {
      const auto& l_raw_args = l_params.at("arguments");
      if (l_raw_args.is_object())
        l_args = l_raw_args;
      else if (!l_raw_args.is_null())
        return mcp_response_t{
            boost::beast::http::status::ok,
            make_mcp_error(l_id, -32602, "arguments must be a JSON object"), true
        };
    }

    try {
      nlohmann::json l_structured = l_tool->handler_(in_person, l_args);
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
    } catch (const std::exception& e) {
      default_logger_raw()->log(log_loc(), spdlog::level::err, "MCP 工具 {} 执行失败 {}", l_tool_name, e.what());
      return make_tool_error_response(l_id, "查询失败");
    }
  }

  return make_error_response(
      boost::beast::http::status::not_found, l_id, -32601, fmt::format("Method not found: {}", l_method)
  );
}

}  // namespace doodle::mcp
