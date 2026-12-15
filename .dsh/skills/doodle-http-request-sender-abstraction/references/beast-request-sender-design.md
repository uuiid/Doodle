# beast_request_sender — interface and members

Files: `src/doodle_lib/core/http_request_sender.h` / `.cpp`. Includes: `<boost/asio/awaitable.hpp>`, `<boost/asio/ssl/context.hpp>`, `<memory>`, `<string>`, `<variant>`.

```cpp
namespace doodle::http {

class DOODLELIB_API http_request_sender {
 public:
  virtual ~http_request_sender() = default;
  virtual boost::asio::awaitable<http_response_t> send(const http_request_t& in_request) = 0;
};

class DOODLELIB_API beast_request_sender : public http_request_sender {
 public:
  explicit beast_request_sender(std::string server_url);   // no ssl::context parameter
  boost::asio::awaitable<http_response_t> send(const http_request_t& in_request) override;

 private:
  using ssl_client_t   = std::shared_ptr<http_client_ssl>;
  using plain_client_t = std::shared_ptr<http_client>;
  std::string server_url_{};
  std::variant<ssl_client_t, plain_client_t> client_{};    // created once, reused by every send()
  [[nodiscard]] bool is_ssl() const {
    return std::holds_alternative<ssl_client_t>(client_);
  }
};

}  // namespace doodle::http
```

Constructor rules (evidence):

- Signature takes `std::string server_url` only. Do **not** pass `boost::asio::ssl::context&` in.
- For https, obtain the context from `core_set::get_set().ctx_ptr` and assert/report when it is null (`DOODLE_CHICK(l_ctx != nullptr, ...)`); never re-read it inside `send()`.
- `http_client_ssl` / `http_client` are created in the constructor and stored in the `std::variant` member so a sender can be reused for many requests.
- Forward-declare `http_client` / `http_client_ssl` in the header; `is_ssl()` uses `std::holds_alternative`.

`scripted_request_sender` (`src/doodle_lib/http_client/scripted_request_sender.h` / `.cpp`) derives from the same pure-virtual interface, replays a pre-programmed list of `http_response_t` and records the received requests so client tests can assert them.
