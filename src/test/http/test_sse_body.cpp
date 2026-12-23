#include "test_sse_body.h"
#include "test_sse_util.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/core/http/sse_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include <boost/asio/as_tuple.hpp>
#include <boost/asio/experimental/awaitable_operators.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/http.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <fmt/format.h>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace doodle::http {

namespace {

namespace beast_http = boost::beast::http;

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

const std::string k_responses_deep_thinking_stream = R"JSON(event: response.created
data: {"type":"response.created","response":{"created_at":1764229579,"id":"resp_021764229578658fe9a0f6cb2cc6c828e7a59adbdb971872aee70","max_output_tokens":32768,"model":"doubao-seed-2-2-turbo-261215","object":"response","thinking":{"type":"enabled"},"service_tier":"default","caching":{"type":"disabled"},"store":true,"expire_at":1764488778},"sequence_number":0}

event: response.in_progress
data: {"type":"response.in_progress","response":{"created_at":1764229579,"id":"resp_021764229578658fe9a0f6cb2cc6c828e7a59adbdb971872aee70","max_output_tokens":32768,"model":"doubao-seed-2-2-turbo-261215","object":"response","thinking":{"type":"enabled"},"service_tier":"default","caching":{"type":"disabled"},"store":true,"expire_at":1764488778},"sequence_number":1}

event: response.output_item.added
data: {"type":"response.output_item.added","output_index":0,"item":{"id":"rs_02176422957963700000000000000000000ffffac15dd335c9c43","type":"reasoning","status":"in_progress"},"sequence_number":2}

event: response.reasoning_summary_part.added
data: {"type":"response.reasoning_summary_part.added","item_id":"rs_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":0,"summary_index":0,"part":{"type":"summary_text"},"sequence_number":3}

event: response.reasoning_summary_text.delta
data: {"type":"response.reasoning_summary_text.delta","summary_index":0,"delta":"\n","item_id":"rs_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":0,"sequence_number":4}

event: response.reasoning_summary_text.delta
data: {"type":"response.reasoning_summary_text.delta","summary_index":0,"delta":"用户","item_id":"rs_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":0,"sequence_number":5}

event: response.reasoning_summary_text.delta
data: {"type":"response.reasoning_summary_text.delta","summary_index":0,"delta":"问","item_id":"rs_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":0,"sequence_number":6}

event: response.output_item.added
data: {"type":"response.output_item.added","output_index":1,"item":{"id":"msg_02176422957963700000000000000000000ffffac15dd335c9c43","type":"message","status":"in_progress","role":"assistant","content":[]},"sequence_number":7}

event: response.output_text.delta
data: {"type":"response.output_text.delta","item_id":"msg_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":1,"content_index":0,"delta":"十字花科","sequence_number":8}

event: response.output_text.delta
data: {"type":"response.output_text.delta","item_id":"msg_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":1,"content_index":0,"delta":"植物包括白菜、甘蓝和油菜。","sequence_number":9}

event: response.output_text.done
data: {"type":"response.output_text.done","item_id":"msg_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":1,"content_index":0,"text":"十字花科植物包括白菜、甘蓝和油菜。","sequence_number":10}

event: response.completed
data: {"type":"response.completed","response":{"id":"resp_021764229578658fe9a0f6cb2cc6c828e7a59adbdb971872aee70","status":"completed","usage":{"input_tokens":18,"output_tokens":24,"total_tokens":42,"input_tokens_details":{"cached_tokens":0},"output_tokens_details":{"reasoning_tokens":12}}},"sequence_number":11}

data: [DONE]
)JSON";

const std::string k_responses_streaming_output_stream = R"JSON(event: response.reasoning_summary_text.delta
data: {"type":"response.reasoning_summary_text.delta","item_id":"rs_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":0,"summary_index":0,"delta":"正在整理常见植物。","sequence_number":4}

event: response.output_text.delta
data: {"type":"response.output_text.delta","item_id":"msg_02176422957963700000000000000000000ffffac15dd335c9c43","output_index":1,"content_index":0,"delta":"常见的十字花科植物包括白菜、甘蓝和油菜。","sequence_number":5}

event: response.completed
data: {"type":"response.completed","response":{"id":"resp_021764229578658fe9a0f6cb2cc6c828e7a59adbdb971872aee70","status":"completed","usage":{"input_tokens":18,"output_tokens":24,"total_tokens":42}},"sequence_number":6}

data: [DONE]
)JSON";

std::deque<sse_event_t> feed_reader(const std::string& in_data, const std::vector<std::size_t>& in_step_sizes) {
  beast_http::response<sse_body> l_response{};
  sse_body::reader l_reader{l_response.base(), l_response.body()};
  boost::system::error_code l_ec{};
  l_reader.init(boost::none, l_ec);
  DOODLE_CHICK(!l_ec, "sse_body reader init 失败: {}", l_ec.message());

  std::size_t l_pos        = 0;
  std::size_t l_step_index = 0;
  while (l_pos < in_data.size()) {
    const auto l_step  = in_step_sizes[l_step_index % in_step_sizes.size()];
    ++l_step_index;
    const auto l_size  = std::min(l_step, in_data.size() - l_pos);
    const auto l_piece = std::string_view{in_data.data() + l_pos, l_size};
    const auto l_used  = l_reader.put(boost::asio::buffer(l_piece.data(), l_piece.size()), l_ec);
    DOODLE_CHICK(!l_ec, "sse_body reader put 返回错误: {}", l_ec.message());
    DOODLE_CHICK(
        l_used == l_piece.size(), "sse_body reader put 未消费全部字节: {} != {}", l_used, l_piece.size()
    );
    l_pos += l_size;
  }
  l_reader.finish(l_ec);
  DOODLE_CHICK(!l_ec, "sse_body reader finish 失败: {}", l_ec.message());
  return std::move(l_response.body());
}

void split_block(const std::string& in_block, std::string& out_event, std::string& out_data) {
  out_event.clear();
  out_data.clear();
  std::size_t l_start = 0;
  while (l_start <= in_block.size()) {
    auto l_end = in_block.find('\n', l_start);
    if (l_end == std::string::npos) l_end = in_block.size();
    std::string_view l_line{in_block.data() + l_start, l_end - l_start};
    if (!l_line.empty() && l_line.back() == '\r') l_line.remove_suffix(1);
    if (l_line.starts_with("event:")) {
      l_line.remove_prefix(6);
      if (!l_line.empty() && l_line.front() == ' ') l_line.remove_prefix(1);
      out_event.assign(l_line);
    } else if (l_line.starts_with("data:")) {
      l_line.remove_prefix(5);
      if (!l_line.empty() && l_line.front() == ' ') l_line.remove_prefix(1);
      if (!out_data.empty()) out_data.push_back('\n');
      out_data.append(l_line);
    }
    if (l_end == in_block.size()) break;
    l_start = l_end + 1;
  }
}

void check_responses_stream(
    const std::deque<sse_event_t>& in_events, std::string_view in_expected_reasoning,
    std::string_view in_expected_output
) {
  DOODLE_CHICK(!in_events.empty(), "SSE 事件队列为空");

  std::string l_reasoning{};
  std::string l_output{};
  bool l_completed{false};
  bool l_done{false};
  for (const auto& l_item : in_events) {
    const auto* l_block = std::get_if<std::string>(&l_item.data_);
    DOODLE_CHICK(l_block != nullptr, "SSE 事件项不是消息块");
    std::string l_event{};
    std::string l_data{};
    split_block(*l_block, l_event, l_data);
    if (l_data == "[DONE]") {
      DOODLE_CHICK(!l_done, "[DONE] 重复出现");
      DOODLE_CHICK(l_event.empty(), "[DONE] 不应带 event 字段");
      l_done = true;
      continue;
    }
    DOODLE_CHICK(!l_done, "[DONE] 之后仍有事件");

    const auto l_json = nlohmann::json::parse(l_data);
    const auto l_type = l_json.at("type").get<std::string>();
    if (!l_event.empty())
      DOODLE_CHICK(l_event == l_type, "SSE event 字段与 JSON type 不一致: {} != {}", l_event, l_type);

    if (l_type == "response.reasoning_summary_text.delta")
      l_reasoning += l_json.at("delta").get<std::string>();
    if (l_type == "response.output_text.delta") l_output += l_json.at("delta").get<std::string>();
    if (l_type == "response.completed") {
      l_completed = true;
      DOODLE_CHICK(
          l_json.at("response").at("status") == "completed", "response.completed 的 status 不是 completed"
      );
      DOODLE_CHICK(
          l_json.at("response").at("usage").at("total_tokens").get<std::int32_t>() == 42,
          "response.completed 的 usage.total_tokens 不是 42"
      );
    }
  }

  DOODLE_CHICK(
      l_reasoning == in_expected_reasoning, "reasoning 聚合不匹配: {} != {}", l_reasoning, in_expected_reasoning
  );
  DOODLE_CHICK(l_output == in_expected_output, "output_text 聚合不匹配: {} != {}", l_output, in_expected_output);
  DOODLE_CHICK(l_completed, "缺少 response.completed 事件");
  DOODLE_CHICK(l_done, "缺少 [DONE] 结束块");
  const auto* l_last = std::get_if<std::string>(&in_events.back().data_);
  DOODLE_CHICK(l_last != nullptr, "最后一个事件项不是消息块");
  std::string l_last_event{};
  std::string l_last_data{};
  split_block(*l_last, l_last_event, l_last_data);
  DOODLE_CHICK(l_last_data == "[DONE]", "最后一个事件不是 [DONE]");
}

boost::asio::awaitable<std::vector<sse_event_t>> read_chunked_sse(std::uint16_t in_port) {
  boost::asio::ip::tcp::socket l_socket{g_io_context()};
  co_await l_socket.async_connect(
      boost::asio::ip::tcp::endpoint{boost::asio::ip::address_v4::loopback(), in_port},
      boost::asio::use_awaitable
  );
  beast_http::request<beast_http::string_body> l_req{beast_http::verb::post, "/api/v3/responses", 11};
  l_req.set(beast_http::field::host, "127.0.0.1");
  l_req.set(beast_http::field::content_type, "application/json");
  l_req.body() = R"({"model":"doubao-seed-2-2-turbo-261215","input":"test","stream":true})";
  l_req.prepare_payload();
  co_await beast_http::async_write(l_socket, l_req, boost::asio::use_awaitable);

  beast_http::response_parser<sse_body> l_parser{};
  boost::beast::flat_buffer l_buffer{};
  co_await beast_http::async_read_header(l_socket, l_buffer, l_parser, boost::asio::use_awaitable);
  DOODLE_CHICK(
      l_parser.get().result() == beast_http::status::ok, "流式响应状态码不是 200: {}", l_parser.get().result()
  );

  std::vector<sse_event_t> l_events{};
  while (!l_parser.is_done()) {
    auto [l_ec, l_bytes] = co_await beast_http::async_read_some(
        l_socket, l_buffer, l_parser, boost::asio::as_tuple(boost::asio::use_awaitable)
    );
    for (auto& l_event : l_parser.get().body()) l_events.push_back(std::move(l_event));
    l_parser.get().body().clear();
    if (l_ec == beast_http::error::end_of_stream) break;
    DOODLE_CHICK(!l_ec, "async_read_some 失败: {} (bytes={})", l_ec.message(), l_bytes);
  }
  co_return l_events;
}

boost::asio::awaitable<std::vector<sse_event_t>> run_loopback_stream(std::vector<std::string> in_chunks) {
  boost::asio::ip::tcp::acceptor l_acceptor{
      g_io_context(), boost::asio::ip::tcp::endpoint{boost::asio::ip::address_v4::loopback(), 0}
  };
  const auto l_port = l_acceptor.local_endpoint().port();
  using namespace boost::asio::experimental::awaitable_operators;
  co_return co_await (serve_chunked_sse(l_acceptor, std::move(in_chunks)) && read_chunked_sse(l_port));
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_sse_body, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["responses_deep_thinking_doc_feed"] = run_case([] {
    auto l_events = feed_reader(k_responses_deep_thinking_stream, {3, 7, 1, 13, 29, 2, 5});
    check_responses_stream(l_events, "\n用户问", "十字花科植物包括白菜、甘蓝和油菜。");
  });

  l_result["responses_streaming_output_doc_feed"] = run_case([] {
    auto l_events = feed_reader(k_responses_streaming_output_stream, {1});
    check_responses_stream(l_events, "正在整理常见植物。", "常见的十字花科植物包括白菜、甘蓝和油菜。");
  });

  case_result_t l_stream_result{.pass_ = true};
  try {
    const auto l_expected = feed_reader(k_responses_deep_thinking_stream, {1});
    auto l_chunks = split_chunks(k_responses_deep_thinking_stream, {11, 3, 47, 2, 19, 7, 29, 5});
    const auto l_events = co_await run_loopback_stream(std::move(l_chunks));
    DOODLE_CHICK(
        l_events.size() == l_expected.size(), "循环流事件数不一致: {} != {}", l_events.size(), l_expected.size()
    );
    for (std::size_t l_i = 0; l_i < l_events.size(); ++l_i) {
      const auto* l_actual = std::get_if<std::string>(&l_events[l_i].data_);
      const auto* l_expect = std::get_if<std::string>(&l_expected[l_i].data_);
      DOODLE_CHICK(l_actual != nullptr && l_expect != nullptr, "循环流事件 {} 不是消息块", l_i);
      DOODLE_CHICK(*l_actual == *l_expect, "循环流事件 {} 消息块不一致", l_i);
    }
  } catch (const std::exception& e) {
    l_stream_result.pass_   = false;
    l_stream_result.detail_ = e.what();
  }
  l_result["responses_async_read_some_loopback"] = l_stream_result;

  case_result_t l_sender_result{.pass_ = true};
  try {
    const auto l_res = co_await request_local_sse(
        split_chunks(k_local_sse_payload, {5, 13, 7, 29}), http_response_body_type::sse
    );
    DOODLE_CHICK(
        l_res.result_ == boost::beast::http::status::ok, "sender SSE 请求状态码异常: {}", l_res.result_
    );
    const auto* l_events = std::get_if<std::deque<sse_event_t>>(&l_res.body_);
    DOODLE_CHICK(l_events != nullptr, "sender 返回的响应体不是 SSE 事件队列");
    DOODLE_CHICK(l_events->size() == 3, "sender SSE 事件数不一致: {} != 3", l_events->size());
    std::string l_body{};
    for (const auto& l_event : *l_events) {
      const auto* l_block = std::get_if<std::string>(&l_event.data_);
      DOODLE_CHICK(l_block != nullptr, "sender SSE 项不是消息块");
      l_body += *l_block;
    }
    DOODLE_CHICK(l_body == k_local_sse_payload, "sender SSE 消息块拼接不一致");
  } catch (const std::exception& e) {
    l_sender_result.pass_   = false;
    l_sender_result.detail_ = e.what();
  }
  l_result["responses_sender_sse_loopback"] = l_sender_result;

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
