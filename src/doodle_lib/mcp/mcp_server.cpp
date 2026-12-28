#include "mcp_server.h"

#include <doodle_core/configure/config.h>
#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/base64.h>
#include <doodle_lib/logger/logger.h>
#include <doodle_lib/mcp/tool_registry.h>
#include <doodle_lib/sqlite_orm/orm/exception.h>

#include <algorithm>
#include <cstdint>
#include <fmt/format.h>
#include <string>
#include <utility>

namespace doodle::mcp {
namespace {

using boost::beast::http::status;
using json = nlohmann::json;

struct mcp_request_t {
  const json& id_;
  const std::string& method_;
  const json& params_;
  const std::string& protocol_version_;

  bool is_notification() const { return id_.is_null(); }
  const std::string& tool_name() const { return params_.at("name").get_ref<const std::string&>(); }
};

struct protocol_error : doodle_error {
  mcp_error_code code_;
  json data_{};

  protocol_error(mcp_error_code in_code, const std::string& in_message, status in_status = status::bad_request,
                 json in_data = nullptr)
      : doodle_error(in_status, in_message), code_(in_code), data_(std::move(in_data)) {}
};

bool valid_id(const json& in_id) { return in_id.is_string() || in_id.is_number_integer(); }

bool has_string(const json& in_object, const std::string& in_key) {
  const auto l_it = in_object.find(in_key);
  return l_it != in_object.end() && l_it->is_string() && !l_it->get_ref<const std::string&>().empty();
}

mcp_request_t parse_request(const json& in_body, const json& in_id) {
  if (!in_body.is_object())
    throw_exception(protocol_error{mcp_error_code::invalid_request, "Request must be a JSON object"});
  if (in_body.contains("id") && !valid_id(in_id))
    throw_exception(protocol_error{mcp_error_code::invalid_request, "Invalid JSON-RPC id"});
  if (!in_body.contains("jsonrpc") || in_body.at("jsonrpc") != "2.0" || in_body.contains("result") ||
      in_body.contains("error"))
    throw_exception(protocol_error{mcp_error_code::invalid_request, "Invalid JSON-RPC request"});
  if (!has_string(in_body, "method"))
    throw_exception(protocol_error{mcp_error_code::invalid_request, "Invalid JSON-RPC method"});
  if (!in_body.contains("params") || !in_body.at("params").is_object())
    throw_exception(protocol_error{mcp_error_code::invalid_params, "params must be an object"});

  const auto& l_method = in_body.at("method").get_ref<const std::string&>();
  const auto& l_params = in_body.at("params");
  if (!l_params.contains("_meta") || !l_params.at("_meta").is_object())
    throw_exception(protocol_error{mcp_error_code::invalid_params, "Missing required _meta fields in params"});
  const auto& l_meta = l_params.at("_meta");
  if (!has_string(l_meta, "io.modelcontextprotocol/protocolVersion"))
    throw_exception(protocol_error{
        mcp_error_code::invalid_params, "Missing required _meta.io.modelcontextprotocol/protocolVersion"
    });
  if (!l_meta.contains("io.modelcontextprotocol/clientCapabilities") ||
      !l_meta.at("io.modelcontextprotocol/clientCapabilities").is_object())
    throw_exception(protocol_error{
        mcp_error_code::invalid_params, "Missing required _meta.io.modelcontextprotocol/clientCapabilities"
    });

  if (l_method == "tools/call") {
    if (!has_string(l_params, "name"))
      throw_exception(protocol_error{mcp_error_code::invalid_params, "Invalid params: missing tool name"});
    if (l_params.contains("arguments") && !l_params.at("arguments").is_object())
      throw_exception(protocol_error{mcp_error_code::invalid_params, "arguments must be a JSON object"});
  }
  return {in_id, l_method, l_params, l_meta.at("io.modelcontextprotocol/protocolVersion").get_ref<const std::string&>()};
}

bool matches_mcp_name(const std::string& in_header, const std::string& in_name) {
  if (in_header.empty()) return false;
  if (in_header.starts_with("=?base64?") && in_header.ends_with("?="))
    return in_header == fmt::format("=?base64?{}?=", base64_encode(in_name));
  return in_header == in_name && std::ranges::all_of(in_header, [](unsigned char in_char) {
    return (in_char >= 0x20 && in_char <= 0x7e) || in_char == '\t';
  });
}

void validate_request_headers(const mcp_request_t& in_request, const mcp_request_headers_t& in_headers) {
  if (in_headers.protocol_version_ != in_request.protocol_version_)
    throw_exception(protocol_error{mcp_error_code::header_mismatch, "Missing or mismatched MCP-Protocol-Version"});
  if (in_headers.method_ != in_request.method_)
    throw_exception(protocol_error{mcp_error_code::header_mismatch, "Missing or mismatched Mcp-Method"});
  if (in_request.method_ == "tools/call" && !matches_mcp_name(in_headers.name_, in_request.tool_name()))
    throw_exception(protocol_error{mcp_error_code::header_mismatch, "Missing or mismatched Mcp-Name"});
  if (in_request.protocol_version_ != k_protocol_version)
    throw_exception(protocol_error{
        mcp_error_code::unsupported_protocol_version, "Unsupported protocol version", status::bad_request,
        json{{"supported", json::array({std::string{k_protocol_version}})}, {"requested", in_request.protocol_version_}}
    });
}

mcp_response_t complete(const json& in_id, json in_result) {
  const auto& l_version = version::build_info::get().version_str;
  in_result["resultType"] = "complete";
  in_result["_meta"]["io.modelcontextprotocol/serverInfo"] =
      json{{"name", "doodle-kitsu"}, {"version", l_version.empty() ? "1.0.0" : l_version}};
  json l_body = {{"jsonrpc", "2.0"}, {"id", in_id}};
  l_body["result"] = std::move(in_result);
  return {status::ok, std::move(l_body)};
}

mcp_response_t server_discover(const mcp_request_t& in_request) {
  json l_result = {{"ttlMs", 0}, {"cacheScope", "private"}};
  l_result["supportedVersions"] = json::array({std::string{k_protocol_version}});
  l_result["capabilities"]      = {{"tools", {{"listChanged", false}}}};
  l_result["instructions"] =
      "Doodle 提供权限范围内的数据查询和项目创建。参数中的 UUID 可从项目、任务、实体等查询结果获得。"
      "create_project 会写入数据库，重复调用会重复创建。";
  return complete(in_request.id_, std::move(l_result));
}

mcp_response_t list_tools(const mcp_request_t& in_request, const tool_registry& in_registry) {
  json l_result = {{"ttlMs", 0}, {"cacheScope", "private"}};
  l_result["tools"] = in_registry.list_tools_json();
  return complete(in_request.id_, std::move(l_result));
}

mcp_response_t tool_error(const json& in_id, const std::string& in_message) {
  json l_result = json::object();
  l_result["isError"] = true;
  l_result["content"] = json::array({json{{"type", "text"}, {"text", in_message}}});
  return complete(in_id, std::move(l_result));
}

boost::asio::awaitable<mcp_response_t> call_tool(
    const mcp_request_t& in_request, const tool_registry& in_registry, const mcp_user_t& in_user
) {
  const auto& l_name = in_request.tool_name();
  const auto* l_tool = in_registry.find(l_name);
  default_logger_raw()->info("MCP 工具调用 user={} tool={}", in_user.person_.email_, l_name);
  if (!l_tool)
    throw_exception(protocol_error{mcp_error_code::invalid_params, fmt::format("Unknown tool: {}", l_name)});

  const auto l_empty_args = json::object();
  const auto& l_args = in_request.params_.contains("arguments") ? in_request.params_.at("arguments") : l_empty_args;
  try {
    auto l_structured = co_await l_tool->call(in_user, l_args);
    json l_result = json::object();
    l_result["content"] = json::array({json{{"type", "text"}, {"text", l_structured.dump()}}});
    l_result["structuredContent"] = std::move(l_structured);
    co_return complete(in_request.id_, std::move(l_result));
  } catch (const doodle_error& in_error) {
    co_return tool_error(in_request.id_, in_error.what());
  } catch (const orm::sqlite_orm_exception& in_error) {
    default_logger_raw()->error("MCP 工具 {} 数据库操作失败 {}", l_name, in_error.what());
    if (in_error.code_status_() == status::not_found) co_return tool_error(in_request.id_, "未找到对应记录");
    if (!l_tool->meta().annotations_.read_only_hint_) co_return tool_error(in_request.id_, "数据库写入失败");
    if (in_error.code_status_() == status::bad_request) co_return tool_error(in_request.id_, "查询参数不合法");
    co_return tool_error(in_request.id_, "查询失败");
  } catch (const json::exception& in_error) {
    default_logger_raw()->error("MCP 工具 {} 参数解析失败 {}", l_name, in_error.what());
    co_return tool_error(in_request.id_, "参数格式错误");
  }
}

}

nlohmann::json make_mcp_error(
    const nlohmann::json& in_id, mcp_error_code in_code, std::string in_message, nlohmann::json in_data
) {
  json l_error = {{"code", static_cast<std::int32_t>(in_code)}, {"message", std::move(in_message)}};
  if (!in_data.is_null()) l_error["data"] = std::move(in_data);
  json l_response = {{"jsonrpc", "2.0"}, {"error", std::move(l_error)}};
  if (valid_id(in_id)) l_response["id"] = in_id;
  return l_response;
}

boost::asio::awaitable<mcp_response_t> handle_mcp_request(
    const nlohmann::json& in_body, const mcp_request_headers_t& in_headers, const mcp_user_t& in_person,
    const tool_registry& in_registry
) {
  const json l_no_id = nullptr;
  const auto& l_id = in_body.contains("id") ? in_body.at("id") : l_no_id;
  try {
    const auto l_request = parse_request(in_body, l_id);
    validate_request_headers(l_request, in_headers);
    if (l_request.is_notification()) co_return mcp_response_t{status::accepted, nullptr, false};
    if (l_request.method_ == "server/discover") co_return server_discover(l_request);
    if (l_request.method_ == "tools/list") co_return list_tools(l_request, in_registry);
    if (l_request.method_ == "tools/call") co_return co_await call_tool(l_request, in_registry, in_person);
    throw_exception(protocol_error{
        mcp_error_code::method_not_found, fmt::format("Method not found: {}", l_request.method_), status::not_found
    });
  } catch (const protocol_error& in_error) {
    co_return mcp_response_t{
        in_error.code_status_(), make_mcp_error(l_id, in_error.code_, in_error.what(), in_error.data_)
    };
  } catch (const std::exception& in_error) {
    default_logger_raw()->error("MCP 请求处理异常: {}", in_error.what());
    co_return mcp_response_t{
        status::internal_server_error, make_mcp_error(l_id, mcp_error_code::internal_error, "Internal error")
    };
  }
}

}
