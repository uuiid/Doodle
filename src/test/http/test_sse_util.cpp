#include "test_sse_util.h"

#include <doodle_lib/core/http_request_sender.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include <boost/asio/buffer.hpp>
#include <boost/asio/experimental/awaitable_operators.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/http.hpp>

#include <algorithm>
#include <chrono>
#include <fmt/format.h>

namespace doodle::http {

namespace {

namespace beast_http = boost::beast::http;

}  // namespace

std::vector<std::string> split_chunks(std::string_view in_data, const std::vector<std::size_t>& in_sizes) {
  std::vector<std::string> l_chunks{};
  std::size_t l_pos = 0;
  std::size_t l_idx = 0;
  while (l_pos < in_data.size()) {
    const auto l_size = std::min(in_sizes[l_idx % in_sizes.size()], in_data.size() - l_pos);
    l_chunks.emplace_back(in_data.substr(l_pos, l_size));
    l_pos += l_size;
    ++l_idx;
  }
  return l_chunks;
}

boost::asio::awaitable<void> serve_chunked_sse(
    boost::asio::ip::tcp::acceptor& in_acceptor, std::vector<std::string> in_chunks
) {
  auto l_socket = co_await in_acceptor.async_accept(boost::asio::use_awaitable);
  boost::beast::flat_buffer l_buffer{};
  beast_http::request_parser<beast_http::string_body> l_parser{};
  co_await beast_http::async_read(l_socket, l_buffer, l_parser, boost::asio::use_awaitable);

  constexpr std::string_view l_head{
      "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
  };
  co_await boost::asio::async_write(
      l_socket, boost::asio::buffer(l_head.data(), l_head.size()), boost::asio::use_awaitable
  );
  for (const auto& l_chunk : in_chunks) {
    const auto l_frame =
        fmt::format("{:x}\r\n{}\r\n", l_chunk.size(), std::string_view{l_chunk.data(), l_chunk.size()});
    co_await boost::asio::async_write(l_socket, boost::asio::buffer(l_frame), boost::asio::use_awaitable);
    boost::asio::steady_timer l_timer{g_io_context()};
    l_timer.expires_after(std::chrono::milliseconds{1});
    co_await l_timer.async_wait(boost::asio::use_awaitable);
  }
  constexpr std::string_view l_end{"0\r\n\r\n"};
  co_await boost::asio::async_write(
      l_socket, boost::asio::buffer(l_end.data(), l_end.size()), boost::asio::use_awaitable
  );
  boost::system::error_code l_ec{};
  l_socket.shutdown(boost::asio::ip::tcp::socket::shutdown_both, l_ec);
}

boost::asio::awaitable<http_response_t> request_local_sse(
    std::vector<std::string> in_chunks, http_response_body_type in_response_body_type
) {
  boost::asio::ip::tcp::acceptor l_acceptor{
      g_io_context(), boost::asio::ip::tcp::endpoint{boost::asio::ip::address_v4::loopback(), 0}
  };
  const auto l_port = l_acceptor.local_endpoint().port();

  http_request_t l_request{};
  l_request.method_             = boost::beast::http::verb::post;
  l_request.target_             = "/api/v3/responses";
  l_request.body_               = std::string{R"({"model":"test","input":"hello","stream":true})"};
  l_request.response_body_type_ = in_response_body_type;
  l_request.header_.set(boost::beast::http::field::content_type, "application/json");
  l_request.timeout_ = std::chrono::seconds{20};

  beast_request_sender l_sender{std::string{"http://127.0.0.1:"} + std::to_string(l_port)};
  using namespace boost::asio::experimental::awaitable_operators;
  co_return co_await (serve_chunked_sse(l_acceptor, std::move(in_chunks)) && l_sender.send(l_request));
}

boost::asio::awaitable<std::vector<sse_event_t>> consume_sse_stream(
    boost::asio::experimental::generator<sse_event_t> in_stream
) {
  std::vector<sse_event_t> l_events{};
  while (auto l_event = co_await in_stream.async_resume(boost::asio::use_awaitable)) {
    l_events.push_back(std::move(*l_event));
  }
  co_return l_events;
}

boost::asio::awaitable<std::vector<sse_event_t>> request_local_sse_stream(
    std::vector<std::string> in_chunks
) {
  boost::asio::ip::tcp::acceptor l_acceptor{
      g_io_context(), boost::asio::ip::tcp::endpoint{boost::asio::ip::address_v4::loopback(), 0}
  };
  const auto l_port = l_acceptor.local_endpoint().port();

  http_request_t l_request{};
  l_request.method_ = boost::beast::http::verb::post;
  l_request.target_ = "/api/v3/responses";
  l_request.body_   = std::string{R"({"model":"test","input":"hello","stream":true})"};
  l_request.header_.set(boost::beast::http::field::content_type, "application/json");
  l_request.timeout_ = std::chrono::seconds{20};

  beast_request_sender l_sender{std::string{"http://127.0.0.1:"} + std::to_string(l_port)};
  http_request_sender& l_sender_ref = l_sender;
  auto l_stream                     = l_sender_ref.send_stream(l_request);
  using namespace boost::asio::experimental::awaitable_operators;
  co_return co_await (serve_chunked_sse(l_acceptor, std::move(in_chunks)) && consume_sse_stream(std::move(l_stream)));
}

}  // namespace doodle::http
