#include "test_chunked_body.h"

#include <doodle_lib/core/http/http_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace doodle::http {

namespace {

constexpr std::array<std::string_view, 4> k_chunks{"chunk-0\n", "chunk-1\n", "chunk-2\n", "chunk-3\n"};
constexpr auto k_chunk_delay = std::chrono::milliseconds{100};

class test_chunked_stream_t : public http_body_stream_t {
 public:
  test_chunked_stream_t() : http_body_stream_t("text/plain; charset=utf-8") {}

  boost::asio::experimental::generator<std::string> next_chunk() override {
    return next_chunk_impl(boost::asio::any_io_executor{g_io_context().get_executor()});
  }

 private:
  static boost::asio::experimental::generator<std::string> next_chunk_impl(
      boost::asio::any_io_executor in_executor
  ) {
    for (auto l_chunk : k_chunks) {
      boost::asio::steady_timer l_timer{in_executor};
      l_timer.expires_after(k_chunk_delay);
      co_await l_timer.async_wait(boost::asio::deferred);
      co_yield std::string{l_chunk};
    }
  }
};

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_chunked_body, get) {
  co_return std::make_unique<test_chunked_stream_t>();
}

}  // namespace doodle::http
