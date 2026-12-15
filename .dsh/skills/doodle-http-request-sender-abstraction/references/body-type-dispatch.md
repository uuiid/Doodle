# Enum-driven response body dispatch in do_send

Callers pick the response body receiver explicitly through `http_request_t::response_body_type_` (see `http-request-types.md`); the sender never guesses and never falls back to JSON.

doSend shape (note the **by-value** request parameter — see `coroutine-parameter-lifetime.md`):

```cpp
template <typename ClientT, typename RequestT>
boost::asio::awaitable<http_response_t> do_send(
    ClientT& in_client, RequestT in_req, http_response_body_type in_response_body_type,
    std::string_view in_response_file_extension
) {
  http_response_t l_result{};
  switch (in_response_body_type) {
    case http_response_body_type::string: {
      boost::beast::http::response<boost::beast::http::string_body> l_res{};
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.body_   = std::move(l_res.body());
      break;
    }
    case http_response_body_type::json: {
      boost::beast::http::response<boost::beast::http::basic_json_body> l_res{};
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.body_   = std::move(l_res.body());
      break;
    }
    case http_response_body_type::file: {
      auto l_dir  = core_set::get_set().get_cache_root("http");   // creates the directory itself
      auto l_path = l_dir / (core_set::get_set().get_uuid_str() + std::string{in_response_file_extension});
      boost::beast::http::response<boost::beast::http::file_body> l_res{};
      boost::system::error_code l_ec{};
      l_res.body().open(l_path.generic_string().c_str(), boost::beast::file_mode::write, l_ec);
      DOODLE_CHICK(!l_ec, "打开响应缓存文件失败: {} ({})", l_path.generic_string(), l_ec.message());
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.body_   = http_file_body_t{l_path};   // caller can still inspect the path
      break;
    }
    case http_response_body_type::empty: {
      boost::beast::http::response<boost::beast::http::empty_body> l_res{};
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      break;
    }
  }
  co_return l_result;
}
```

Rules learned from the evidence:

- Include `#include <doodle_lib/lib_warp/boost_fmt_beast.h>` (the file is in `doodle_lib/lib_warp/`, **not** `doodle_core/lib_warp`) for formatting beast types.
- `core_set::get_set().get_cache_root(in_path)` already does `exists` + `create_directories`; adding the same pair in the `file` branch is redundant and will be rejected.
- The file extension is chosen by the caller (`response_file_extension_`); do not sniff the Content-Type inside the sender.
- Adding an enumerator (e.g. `empty`) requires the matching `DOODLE_JSON_SERIALIZE_ENUM_STRICT` entry **and** a `case` in this switch.
- No unused helper functions left behind after the switch replaces the old single-`basic_json_body` path.
- The enum is threaded as an extra parameter of the inner overload; when the signature grows, update **every** call site (`do_send(in_client, std::move(l_req), in_request.response_body_type_, in_request.response_file_extension_)`). Forgetting the call sites yields `in_request` / undefined-identifier errors — 4 diagnostics in the evidence.

## Forwarding headers

- Do not assign the incoming `request_header` onto the outgoing request: `base()` would be overwritten and the method/target lost.
- Set method and target explicitly from `http_request_t`, then add each header with `in_req.insert(name, value)` — `set()` collapses duplicate names, `insert()` keeps every `Accept` / `Set-Cookie`.
