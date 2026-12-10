#include "test_http_sender.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/core/http_request_sender.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/http.hpp>

#include <functional>

namespace doodle::http {

namespace {

constexpr std::string_view k_loopback_body{R"({"hello":"world"})"};
constexpr std::string_view k_test_header_name{"X-Doodle-Test"};
constexpr std::string_view k_test_header_value{"loopback"};

class case_result_t {
 public:
  bool pass_{false};
  std::string detail_{};

  friend void to_json(nlohmann::json& j, const case_result_t& p) {
    j = nlohmann::json{{"pass", p.pass_}, {"detail", p.detail_}};
  }
};

case_result_t run_case(const std::function<void()>& in_case) {
  case_result_t l_result{.pass_ = true};
  try {
    in_case();
  } catch (const std::exception& e) {
    l_result.pass_   = false;
    l_result.detail_ = e.what();
  }
  return l_result;
}

boost::asio::awaitable<std::uint16_t> start_loopback_server() {
  using boost::asio::ip::tcp;
  tcp::acceptor l_acceptor{
      co_await boost::asio::this_coro::executor, tcp::endpoint{boost::asio::ip::make_address("127.0.0.1"), 0}
  };
  const auto l_port = l_acceptor.local_endpoint().port();

  boost::asio::co_spawn(
      co_await boost::asio::this_coro::executor,
      [l_acceptor = std::move(l_acceptor), l_port]() mutable -> boost::asio::awaitable<void> {
        tcp::socket l_socket{co_await boost::asio::this_coro::executor};
        boost::beast::flat_buffer l_buffer{};
        boost::beast::http::request<boost::beast::http::string_body> l_req{};
        boost::system::error_code l_ec{};
        co_await l_acceptor.async_accept(l_socket, boost::asio::redirect_error(boost::asio::use_awaitable, l_ec));
        if (l_ec) co_return;
        co_await boost::beast::http::async_read(
            l_socket, l_buffer, l_req, boost::asio::redirect_error(boost::asio::use_awaitable, l_ec)
        );
        if (l_ec) co_return;

        boost::beast::http::response<boost::beast::http::string_body> l_res{
            boost::beast::http::status::ok, l_req.version()
        };
        l_res.set(boost::beast::http::field::content_type, "application/json");
        l_res.set(k_test_header_name, k_test_header_value);
        l_res.keep_alive(false);
        l_res.body() = std::string{k_loopback_body};
        l_res.prepare_payload();
        co_await boost::beast::http::async_write(
            l_socket, l_res, boost::asio::redirect_error(boost::asio::use_awaitable, l_ec)
        );
      },
      boost::asio::detached
  );
  co_return l_port;
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_http_sender, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["https_flag"] = run_case([] {
    beast_request_sender l_sender{"https://example.com"};
    DOODLE_CHICK(l_sender.is_ssl(), "https 构造的 sender 未判定为 ssl");
  });

  l_result["http_flag"] = run_case([] {
    beast_request_sender l_sender{"http://example.com"};
    DOODLE_CHICK(!l_sender.is_ssl(), "http 构造的 sender 被判定为 ssl");
  });

  l_result["https_without_ctx"] = run_case([] {
    auto& l_set    = core_set::get_set();
    auto  l_backup = std::exchange(l_set.ctx_ptr, nullptr);
    case_result_t l_inner{.pass_ = false};
    try {
      beast_request_sender l_sender{"https://example.com"};
    } catch (const std::exception& e) {
      l_inner.pass_   = std::string{e.what()}.find("ssl context") != std::string::npos;
      l_inner.detail_ = e.what();
    }
    l_set.ctx_ptr = l_backup;
    DOODLE_CHICK(l_inner.pass_, "缺少 ssl context 时构造 https sender 未按预期失败: {}", l_inner.detail_);
  });

  const auto l_port = co_await start_loopback_server();

  auto l_res = co_await [&]() -> boost::asio::awaitable<http_response_t> {
    beast_request_sender l_sender{fmt::format("http://127.0.0.1:{}", l_port)};
    DOODLE_CHICK(!l_sender.is_ssl(), "回环 http sender 被判定为 ssl");

    http_request_t l_request{};
    l_request.method_ = boost::beast::http::verb::get;
    l_request.target_ = "/ping";
    l_request.header_.set(boost::beast::http::field::accept, "application/json");
    l_request.header_.set(boost::beast::http::field::host, fmt::format("127.0.0.1:{}", l_port));
    l_request.timeout_ = std::chrono::seconds{10};
    co_return co_await l_sender.send(l_request);
  }();

  l_result["http_loopback"] = run_case([&] {
    DOODLE_CHICK(l_res.error_.empty(), "回环请求网络层失败: {}", l_res.error_);
    DOODLE_CHICK(l_res.result_ == boost::beast::http::status::ok, "回环请求状态码不是 200: {}", l_res.result_);
    DOODLE_CHICK(
        l_res.header_value(k_test_header_name) == k_test_header_value, "回环响应的自定义响应头未保留"
    );
    const auto* l_json = std::get_if<nlohmann::json>(&l_res.body_);
    DOODLE_CHICK(l_json != nullptr, "回环响应体未解析为 json");
    DOODLE_CHICK(l_json->value("hello", std::string{}) == "world", "回环响应体内容不符: {}", l_json->dump());
  });

  http_request_t l_https_request{};
  l_https_request.method_  = boost::beast::http::verb::get;
  l_https_request.target_  = "/";
  l_https_request.header_.set(boost::beast::http::field::host, "example.com");
  l_https_request.timeout_ = std::chrono::seconds{15};

  const auto l_https_res   = co_await [&]() -> boost::asio::awaitable<http_response_t> {
    beast_request_sender l_sender{"https://example.com"};
    co_return co_await l_sender.send(l_https_request);
  }();

  l_result["https_network"] = run_case([&] {
    DOODLE_CHICK(l_https_res.error_.empty(), "https 请求失败(可能无外网): {}", l_https_res.error_);
  });

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
