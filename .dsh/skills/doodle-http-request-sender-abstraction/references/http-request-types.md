# http_request.h — value types skeleton

Path: `src/doodle_lib/core/http_request.h`. Namespace `doodle::http`.

Includes seen in evidence: `doodle_core/configure/static_value.h`, `doodle_core/doodle_core_fwd.h`, `doodle_lib/doodle_lib_fwd.h`, `<boost/beast/http.hpp>`, `<chrono>`, `<cstdint>`, `<nlohmann/json.hpp>`, `<string>`, `<variant>`, `<vector>`.

```cpp
namespace doodle::http {

enum class http_response_body_type {
  string,
  json,
  file,
  empty,   // appended later for empty_body responses; keep the mapping in sync
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    http_response_body_type, {
                                 {http_response_body_type::string, "string"},
                                 {http_response_body_type::json, "json"},
                                 {http_response_body_type::file, "file"},
                                 {http_response_body_type::empty, "empty"},
                             }
)

struct http_file_body_t { FSys::path path_; };
using http_body_variant_t = std::variant<std::string, nlohmann::json, http_file_body_t>;

struct DOODLELIB_API http_request_t {
  boost::beast::http::verb method_{boost::beast::http::verb::get};
  std::string target_{};                                  // relative; host/SSL belong to the sender
  http_body_variant_t body_{std::string{}};
  boost::beast::http::request_header<boost::beast::http::fields> header_{};
  http_response_body_type response_body_type_{http_response_body_type::json};
  std::string response_file_extension_{};                 // caller decides (.html, .png, ...)
  std::chrono::seconds timeout_{doodle_config::g_timeout};
};

struct DOODLELIB_API http_response_t {
  http_body_variant_t body_{std::string{}};
  boost::beast::http::status result_{};
  boost::beast::http::response_header<boost::beast::http::fields> header_{};
  std::string error_{};

  [[nodiscard]] bool ok() const {
    return error_.empty() && result_ >= boost::beast::http::status::ok &&
           result_ < boost::beast::http::status::multiple_choices;
  }
  [[nodiscard]] std::string body_as_string() const;
};

}  // namespace doodle::http
```

`body_as_string()` (`http_request.cpp`): json → `dump()`, string → the string, `http_file_body_t` → empty string.

Reading a variant body at a call site: `std::get<nlohmann::json>(l_res.body_)`. Response headers (e.g. `x_request_id`) must be read from `header_`, not from the body.

`http_response_body_type::file` keeps the cached file path in the response body so callers can read it.
