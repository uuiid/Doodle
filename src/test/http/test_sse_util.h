#pragma once

#include <doodle_lib/core/http_request.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/experimental/coro.hpp>
#include <boost/asio/ip/tcp.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace doodle::http {

inline constexpr std::string_view k_local_sse_payload{
    "event: response.output_text.delta\n"
    "data: {\"type\":\"response.output_text.delta\",\"delta\":\"hello\"}\n"
    "\n"
    "event: response.completed\n"
    "data: {\"type\":\"response.completed\",\"response\":{\"status\":\"completed\",\"usage\":{\"total_tokens\":42}}}\n"
    "\n"
    "data: [DONE]\n"
    "\n"
};

std::vector<std::string> split_chunks(std::string_view in_data, const std::vector<std::size_t>& in_sizes);

boost::asio::awaitable<void> serve_chunked_sse(
    boost::asio::ip::tcp::acceptor& in_acceptor, std::vector<std::string> in_chunks
);

boost::asio::awaitable<http_response_t> request_local_sse(
    std::vector<std::string> in_chunks, http_response_body_type in_response_body_type
);

boost::asio::awaitable<std::vector<sse_event_t>> consume_sse_stream(
    boost::asio::experimental::generator<sse_event_t> in_stream
);

boost::asio::awaitable<std::vector<sse_event_t>> request_local_sse_stream(
    std::vector<std::string> in_chunks
);

}  // namespace doodle::http
