#pragma once

#include <doodle_core/exception/exception.h>

#include <doodle_lib/mcp/mcp_types.h>
#include <doodle_lib/mcp/tool_schema.h>

#include <boost/asio/awaitable.hpp>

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
  nlohmann::json input_schema_{};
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

  virtual boost::asio::awaitable<nlohmann::json> call(
      const mcp_user_t& in_user, const nlohmann::json& in_json
  ) const = 0;

 private:
  const mcp_tool_meta_t meta_;
};

template <typename T>
struct mcp_tool_signature_traits;

template <typename Return, typename Class, typename... Args>
struct mcp_tool_signature_traits<Return (Class::*)(const mcp_user_t&, Args...) const> {
  using return_type = Return;
  using args_tuple  = std::tuple<std::decay_t<Args>...>;
};

template <typename Self, typename ArgsTuple>
struct mcp_tool_args_parser;

template <typename Self>
struct mcp_tool_args_parser<Self, std::tuple<>> {
  static nlohmann::json input_schema() { return make_input_schema(nlohmann::json::object()); }

  static std::tuple<> parse(const nlohmann::json&) { return {}; }
};

template <typename Self, typename T>
struct mcp_tool_args_parser<Self, std::tuple<T>> {
  static nlohmann::json input_schema() { return T::input_schema(); }
  static std::tuple<T> parse(const nlohmann::json& in_json) { return std::tuple<T>{in_json.get<T>()}; }
};

template <typename Self>
class mcp_tool_template : public mcp_tool {
  template <typename T>
  using parser_t = mcp_tool_args_parser<T, typename mcp_tool_signature_traits<decltype(&T::call_impl)>::args_tuple>;

 protected:
  mcp_tool_template(
      std::string in_name, std::string in_title, std::string in_description, mcp_tool_annotations_t in_annotations = {}
  )
      : mcp_tool(mcp_tool_meta_t{
            .name_         = std::move(in_name),
            .title_        = std::move(in_title),
            .description_  = std::move(in_description),
            .input_schema_ = parser_t<Self>::input_schema(),
            .annotations_  = in_annotations,
        }) {}

 public:
  boost::asio::awaitable<nlohmann::json> call(const mcp_user_t& in_user, const nlohmann::json& in_json) const final {
    using l_return_type = typename mcp_tool_signature_traits<decltype(&Self::call_impl)>::return_type;
    static_assert(
        std::is_same_v<l_return_type, nlohmann::json> ||
            std::is_same_v<l_return_type, boost::asio::awaitable<nlohmann::json>>,
        "call_impl must return nlohmann::json or boost::asio::awaitable<nlohmann::json>"
    );
    validate_argument_keys(in_json, meta().input_schema_);
    const auto l_args = parser_t<Self>::parse(in_json);
    const auto l_call = [this, &in_user](const auto&... in_args) {
      return static_cast<const Self*>(this)->call_impl(in_user, in_args...);
    };
    if constexpr (std::is_same_v<l_return_type, nlohmann::json>) {
      co_return std::apply(l_call, l_args);
    } else {
      co_return co_await std::apply(l_call, l_args);
    }
  }
};

}  // namespace doodle::mcp
