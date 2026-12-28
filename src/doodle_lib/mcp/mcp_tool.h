#pragma once

#include <doodle_core/exception/exception.h>

#include <doodle_lib/mcp/mcp_types.h>

#include <nlohmann/json.hpp>

#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

namespace doodle::mcp {

struct mcp_tool_meta_t {
  std::string name_{};
  std::string title_{};
  std::string description_{};
  nlohmann::json input_schema_{nlohmann::json::object()};
  nlohmann::json output_schema_{};
  mcp_tool_annotations_t annotations_{};

  friend void to_json(nlohmann::json& in_json, const mcp_tool_meta_t& in_meta) {
    in_json = nlohmann::json::object();
    in_json["name"] = in_meta.name_;
    if (!in_meta.title_.empty()) in_json["title"] = in_meta.title_;
    if (!in_meta.description_.empty()) in_json["description"] = in_meta.description_;
    in_json["inputSchema"] = in_meta.input_schema_;
    if (!in_meta.output_schema_.is_null()) in_json["outputSchema"] = in_meta.output_schema_;
    in_json["annotations"] = in_meta.annotations_;
  }
};

class mcp_tool {
 public:
  explicit mcp_tool(mcp_tool_meta_t in_meta) : meta_(std::move(in_meta)) {}
  virtual ~mcp_tool() = default;

  const mcp_tool_meta_t& meta() const { return meta_; }

  nlohmann::json to_json() const {
    nlohmann::json l_json = meta_;
    return l_json;
  }

  virtual nlohmann::json call(mcp_user_t& in_user, const nlohmann::json& in_json) = 0;

 protected:
  mcp_tool_meta_t meta_;
};

template <typename T>
struct mcp_tool_signature_traits;

template <typename Return, typename Class, typename... Args>
struct mcp_tool_signature_traits<Return (Class::*)(mcp_user_t&, Args...)> {
  using return_type = Return;
  using args_tuple  = std::tuple<std::decay_t<Args>...>;
};

template <typename Self, typename ArgsTuple>
struct mcp_tool_args_parser;

template <typename Self>
struct mcp_tool_args_parser<Self, std::tuple<>> {
  static std::tuple<> parse(const nlohmann::json& in_json) {
    DOODLE_CHICK(in_json.is_object(), "arguments 必须是 JSON 对象");
    DOODLE_CHICK(in_json.empty(), "该工具不接受任何参数");
    return {};
  }
};

template <typename Self, typename T>
struct mcp_tool_args_parser<Self, std::tuple<T>> {
  static std::tuple<T> parse(const nlohmann::json& in_json) {
    DOODLE_CHICK(in_json.is_object(), "arguments 必须是 JSON 对象");
    return std::tuple<T>{in_json.get<T>()};
  }
};

template <typename Self>
class mcp_tool_template : public mcp_tool {
 public:
  explicit mcp_tool_template(mcp_tool_meta_t in_meta) : mcp_tool(std::move(in_meta)) {}

  nlohmann::json call(mcp_user_t& in_user, const nlohmann::json& in_json) override {
    using l_traits = mcp_tool_signature_traits<decltype(&Self::call_impl)>;
    using l_args_t = typename l_traits::args_tuple;
    static_assert(
        std::is_same_v<typename l_traits::return_type, nlohmann::json>, "call_impl must return nlohmann::json"
    );
    auto l_args = mcp_tool_args_parser<Self, l_args_t>::parse(in_json);
    return std::apply(
        [this, &in_user](auto&&... args) -> nlohmann::json {
          return static_cast<Self*>(this)->call_impl(in_user, std::forward<decltype(args)>(args)...);
        },
        l_args
    );
  }
};

}  // namespace doodle::mcp
