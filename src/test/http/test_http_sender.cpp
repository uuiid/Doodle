#include "test_http_sender.h"
#include "test_sse_util.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/core/http_request_sender.h>
#include <doodle_lib/doodle_lib_fwd.h>
#include <doodle_lib/http_client/scripted_request_sender.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/experimental/awaitable_operators.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/core/tcp_stream.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>
#include <boost/scope/scope_exit.hpp>

#include <functional>
#include <fstream>
#include <iterator>
#include <variant>

namespace doodle::http {

namespace {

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

namespace beast_http = boost::beast::http;
using tcp = boost::asio::ip::tcp;

boost::asio::awaitable<beast_http::request<beast_http::string_body>> receive_request(tcp::acceptor& in_acceptor) {
  boost::beast::tcp_stream l_stream{co_await in_acceptor.async_accept(boost::asio::use_awaitable)};
  l_stream.expires_after(std::chrono::seconds{5});
  boost::beast::flat_buffer l_buffer{};
  beast_http::request<beast_http::string_body> l_request{};
  co_await beast_http::async_read(l_stream, l_buffer, l_request, boost::asio::use_awaitable);
  beast_http::response<beast_http::string_body> l_response{beast_http::status::ok, 11};
  l_response.keep_alive(false);
  l_response.prepare_payload();
  co_await beast_http::async_write(l_stream, l_response, boost::asio::use_awaitable);
  co_return l_request;
}

enum class request_case { json, custom, file };

boost::asio::awaitable<case_result_t> check_request_headers(request_case in_case) {
  using namespace boost::asio::experimental::awaitable_operators;
  using beast_http::field;

  case_result_t l_result{.pass_ = true};
  try {
    tcp::acceptor l_acceptor{g_io_context(), tcp::endpoint{boost::asio::ip::address_v4::loopback(), 0}};
    const auto l_host = "127.0.0.1:" + std::to_string(l_acceptor.local_endpoint().port());
    beast_request_sender l_sender{"http://" + l_host};
    http_request_t l_request{};
    l_request.method_             = beast_http::verb::post;
    l_request.target_             = "/headers/check?q=a%20b";
    l_request.response_body_type_ = http_response_body_type::string;
    l_request.timeout_            = std::chrono::seconds{5};
    l_request.header_.insert("X-Doodle-Check", "first");
    l_request.header_.insert("X-Doodle-Check", "second");

    FSys::path l_path{};
    boost::scope::scope_exit l_cleanup{[&l_path] {
      std::error_code l_ec{};
      if (!l_path.empty()) FSys::remove(l_path, l_ec);
    }};
    std::string l_body{};
    if (in_case == request_case::file) {
      auto& l_set = core_set::get_set();
      l_path = l_set.get_cache_root("http") / (l_set.get_uuid_str() + ".bin");
      l_body = std::string{"abc\0def", 7};
      std::ofstream l_out{l_path, std::ios::binary};
      l_out << l_body;
      l_out.close();
      DOODLE_CHICK(l_out.good(), "无法写入上传样本");
      l_request.body_ = http_file_body_t{.path_ = l_path};
    } else if (in_case == request_case::custom) {
      l_request.header_.set(field::host, "override.example");
      l_request.header_.set(field::user_agent, "DoodleTest/1.0");
      l_body          = "plain text";
      l_request.body_ = l_body;
    } else {
      l_body          = R"({"check":true})";
      l_request.body_ = nlohmann::json{{"check", true}};
    }

    const auto [l_received, l_response] = co_await (receive_request(l_acceptor) && l_sender.send(l_request));
    DOODLE_CHICK(l_response.ok(), "回环请求未成功");
    DOODLE_CHICK(l_received.method() == l_request.method_ && l_received.target() == l_request.target_ &&
                     l_received.version() == 11,
                 "请求方法、路径或协议版本不符");
    const bool l_custom = in_case == request_case::custom;
    const auto l_expected_host = l_custom ? "override.example" : l_host;
    DOODLE_CHICK(l_received.count(field::host) == 1 && l_received[field::host] == l_expected_host,
                 "Host 不符: {}", l_received[field::host]);
    DOODLE_CHICK(l_received.count(field::user_agent) == 1 &&
                     l_received[field::user_agent] == (l_custom ? "DoodleTest/1.0" : BOOST_BEAST_VERSION_STRING),
                 "User-Agent 不符: {}", l_received[field::user_agent]);
    const auto [l_first, l_end] = l_received.equal_range("X-Doodle-Check");
    DOODLE_CHICK(std::distance(l_first, l_end) == 2 && l_first->value() == "first" &&
                     std::next(l_first)->value() == "second",
                 "重复自定义头未按顺序保留");
    DOODLE_CHICK(l_received.body() == l_body && l_received[field::content_length] == std::to_string(l_body.size()),
                 "请求体内容或 Content-Length 不符");
    if (!l_custom)
      DOODLE_CHICK(l_request.header_.count(field::host) == 0 && l_request.header_.count(field::user_agent) == 0,
                   "默认请求头写回了原请求");
  } catch (const std::exception& e) {
    l_result.pass_   = false;
    l_result.detail_ = e.what();
  }
  co_return l_result;
}

constexpr std::string_view k_sand_host{"api.deepseek.com"};
constexpr std::string_view k_sand_ssl_url{"https://api.deepseek.com"};
constexpr std::string_view k_sand_http_url{"http://api.deepseek.com"};
constexpr std::string_view k_sand_docs_target{"/docs/model-pricing/"};
constexpr std::string_view k_auth_error_marker{"Authentication Fails"};

constexpr std::string_view k_ark_host{"ark.cn-beijing.volces.com"};
constexpr std::string_view k_ark_ssl_url{"https://ark.cn-beijing.volces.com"};
constexpr std::string_view k_ark_invalid_task_target{"/api/v3/contents/generations/tasks/invalid-test-id"};

constexpr std::string_view k_html_host{"www.baidu.com"};
constexpr std::string_view k_html_ssl_url{"https://www.baidu.com"};
constexpr std::string_view k_html_target{"/"};

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_http_sender, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["local_json_default_headers"]  = co_await check_request_headers(request_case::json);
  l_result["local_string_custom_headers"] = co_await check_request_headers(request_case::custom);
  l_result["local_file_upload_headers"]   = co_await check_request_headers(request_case::file);

  l_result["https_flag"] = run_case([] {
    beast_request_sender l_sender{std::string{k_sand_ssl_url}};
    DOODLE_CHICK(l_sender.is_ssl(), "https 构造的 sender 未判定为 ssl");
  });

  l_result["http_flag"] = run_case([] {
    beast_request_sender l_sender{std::string{k_sand_http_url}};
    DOODLE_CHICK(!l_sender.is_ssl(), "http 构造的 sender 被判定为 ssl");
  });

  l_result["https_without_ctx"] = run_case([] {
    auto& l_set    = core_set::get_set();
    auto  l_backup = std::exchange(l_set.ctx_ptr, nullptr);
    case_result_t l_inner{.pass_ = false};
    try {
      beast_request_sender l_sender{std::string{k_sand_ssl_url}};
    } catch (const std::exception& e) {
      l_inner.pass_   = std::string{e.what()}.find("ssl context") != std::string::npos;
      l_inner.detail_ = e.what();
    }
    l_set.ctx_ptr = l_backup;
    DOODLE_CHICK(l_inner.pass_, "缺少 ssl context 时构造 https sender 未按预期失败: {}", l_inner.detail_);
  });

  const auto l_send_and_catch = [](
                                    std::string_view in_server_url, std::string_view in_host,
                                    std::string_view in_target, std::string_view in_auth,
                                    http_response_body_type in_response_body_type, bool in_set_host = true,
                                    std::string_view in_file_extension = {}
                                ) -> boost::asio::awaitable<std::variant<std::string, http_response_t>> {
    http_request_t l_request{};
    l_request.method_                  = boost::beast::http::verb::get;
    l_request.target_                  = std::string{in_target};
    l_request.response_body_type_      = in_response_body_type;
    l_request.response_file_extension_ = std::string{in_file_extension};
    if (in_set_host) l_request.header_.set(boost::beast::http::field::host, std::string{in_host});
    if (!in_auth.empty()) l_request.header_.set(boost::beast::http::field::authorization, std::string{in_auth});
    l_request.timeout_ = std::chrono::seconds{20};

    beast_request_sender l_sender{std::string{in_server_url}};
    try {
      co_return co_await l_sender.send(l_request);
    } catch (const std::exception& e) {
      co_return std::string{e.what()};
    }
  };

  const auto l_sand_no_host_result = co_await l_send_and_catch(
      k_sand_ssl_url, k_sand_host, k_sand_docs_target, {}, http_response_body_type::string, false
  );
  l_result["https_sand_docs_auto_host"] = run_case([&] {
    const auto* l_res = std::get_if<http_response_t>(&l_sand_no_host_result);
    DOODLE_CHICK(
        l_res != nullptr, "未设置 host 时 sender 未自动补齐 host: {}", std::get<std::string>(l_sand_no_host_result)
    );
    DOODLE_CHICK(
        l_res->result_ == boost::beast::http::status::unauthorized, "自动 host 的请求状态码异常: {}", l_res->result_
    );
  });

  const auto l_sand_file_result = co_await l_send_and_catch(
      k_sand_ssl_url, k_sand_host, k_sand_docs_target, {}, http_response_body_type::file, true, ".html"
  );
  l_result["https_sand_docs_file"] = run_case([&] {
    const auto* l_res = std::get_if<http_response_t>(&l_sand_file_result);
    DOODLE_CHICK(
        l_res != nullptr, "sand 文档页用 file 接收时不应抛异常: {}", std::get<std::string>(l_sand_file_result)
    );
    DOODLE_CHICK(
        l_res->result_ == boost::beast::http::status::unauthorized, "sand 文档页用 file 接收时状态码异常: {}",
        l_res->result_
    );
    const auto* l_file = std::get_if<http_file_body_t>(&l_res->body_);
    DOODLE_CHICK(l_file != nullptr, "file 接收时响应体未给出落盘路径");
    DOODLE_CHICK(FSys::exists(l_file->path_), "落盘文件不存在: {}", l_file->path_.generic_string());
    DOODLE_CHICK(
        FSys::file_size(l_file->path_) > 0, "落盘文件为空: {}", l_file->path_.generic_string()
    );
    DOODLE_CHICK(
        l_file->path_.extension() == ".html", "落盘文件未使用指定扩展名: {}",
        l_file->path_.generic_string()
    );

    std::ifstream l_stream{l_file->path_, std::ios::binary};
    std::string l_content{std::istreambuf_iterator<char>{l_stream}, std::istreambuf_iterator<char>{}};
    DOODLE_CHICK(l_content.find(k_auth_error_marker) != std::string::npos, "落盘文件未包含鉴权错误内容");

    boost::system::error_code l_ec{};
    FSys::remove(l_file->path_, l_ec);
  });

  const auto l_sand_result = co_await l_send_and_catch(
      k_sand_ssl_url, k_sand_host, k_sand_docs_target, {}, http_response_body_type::string
  );
  l_result["https_sand_docs_string"] = run_case([&] {
    const auto* l_res = std::get_if<http_response_t>(&l_sand_result);
    DOODLE_CHICK(l_res != nullptr, "sand 文档页用 string 接收时不应抛异常: {}", std::get<std::string>(l_sand_result));
    DOODLE_CHICK(
        l_res->result_ == boost::beast::http::status::unauthorized, "sand 文档页状态码异常: {}", l_res->result_
    );
    const auto* l_text = std::get_if<std::string>(&l_res->body_);
    DOODLE_CHICK(l_text != nullptr, "sand 文档页响应体不是 string");
    DOODLE_CHICK(l_text->find(k_auth_error_marker) != std::string::npos, "sand 文档页未包含鉴权错误内容");
  });

  const auto l_sand_json_result = co_await l_send_and_catch(
      k_sand_ssl_url, k_sand_host, k_sand_docs_target, {}, http_response_body_type::json
  );
  l_result["https_sand_docs_json"] = run_case([&] {
    const auto* l_res = std::get_if<http_response_t>(&l_sand_json_result);
    DOODLE_CHICK(l_res != nullptr, "sand 文档页用 json 接收时不应抛异常: {}", std::get<std::string>(l_sand_json_result));
    DOODLE_CHICK(
        l_res->result_ == boost::beast::http::status::unauthorized, "sand 文档页状态码异常: {}", l_res->result_
    );
    const auto* l_json = std::get_if<nlohmann::json>(&l_res->body_);
    DOODLE_CHICK(l_json != nullptr, "sand 文档页响应体未解析为 json");
    DOODLE_CHICK(l_json->contains("error"), "sand 文档页 json 响应体缺少 error 字段");
  });

  const auto l_ark_result = co_await l_send_and_catch(
      k_ark_ssl_url, k_ark_host, k_ark_invalid_task_target, "Bearer test-invalid-key", http_response_body_type::json
  );
  l_result["https_ark_invalid_key_json"] = run_case([&] {
    const auto* l_res = std::get_if<http_response_t>(&l_ark_result);
    DOODLE_CHICK(l_res != nullptr, "ark 返回的是 JSON 错误体, 不应抛异常: {}", std::get<std::string>(l_ark_result));
    DOODLE_CHICK(
        l_res->result_ == boost::beast::http::status::unauthorized, "ark 无效 key 未返回 401: {}", l_res->result_
    );
    DOODLE_CHICK(std::holds_alternative<nlohmann::json>(l_res->body_), "ark 401 响应体未被解析为 json");
  });

  const auto l_html_string_result = co_await l_send_and_catch(
      k_html_ssl_url, k_html_host, k_html_target, {}, http_response_body_type::string
  );
  l_result["https_html_string"] = run_case([&] {
    const auto* l_res = std::get_if<http_response_t>(&l_html_string_result);
    DOODLE_CHICK(l_res != nullptr, "HTML 页用 string 接收时不应抛异常: {}", std::get<std::string>(l_html_string_result));
    DOODLE_CHICK(l_res->result_ == boost::beast::http::status::ok, "HTML 页状态码异常: {}", l_res->result_);
    const auto* l_text = std::get_if<std::string>(&l_res->body_);
    DOODLE_CHICK(l_text != nullptr, "HTML 页响应体不是 string");
    DOODLE_CHICK(l_text->find("<html") != std::string::npos, "HTML 页响应体未包含 html 标签");
  });

  const auto l_html_json_result = co_await l_send_and_catch(
      k_html_ssl_url, k_html_host, k_html_target, {}, http_response_body_type::json
  );
  l_result["https_html_json"] = run_case([&] {
    const auto* l_error = std::get_if<std::string>(&l_html_json_result);
    DOODLE_CHICK(l_error != nullptr, "HTML 页用 json 接收时应抛异常");
    DOODLE_CHICK(
        l_error->find("unexpected body") != std::string::npos, "HTML 页异常不是 JSON 解析失败: {}", *l_error
    );
  });

  const auto l_local_sse_result = co_await request_local_sse(
      split_chunks(k_local_sse_payload, {5, 13, 7, 29}), http_response_body_type::sse
  );
  l_result["local_sse_loopback"] = run_case([&] {
    DOODLE_CHICK(
        l_local_sse_result.result_ == boost::beast::http::status::ok, "本地 SSE 状态码异常: {}",
        l_local_sse_result.result_
    );
    DOODLE_CHICK(
        l_local_sse_result.header_value(boost::beast::http::field::content_type) == "text/event-stream",
        "本地 SSE Content-Type 异常: {}",
        l_local_sse_result.header_value(boost::beast::http::field::content_type)
    );
    const auto* l_events = std::get_if<std::deque<sse_event_t>>(&l_local_sse_result.body_);
    DOODLE_CHICK(l_events != nullptr, "本地 SSE 响应体不是 SSE 事件队列");
    DOODLE_CHICK(l_events->size() == 3, "本地 SSE 事件数不一致: {} != 3", l_events->size());
    std::string l_local_body{};
    for (const auto& l_event : *l_events) {
      const auto* l_block = std::get_if<std::string>(&l_event.data_);
      DOODLE_CHICK(l_block != nullptr, "本地 SSE 响应项不是消息块");
      l_local_body += *l_block;
    }
    DOODLE_CHICK(l_local_body == k_local_sse_payload, "本地 SSE 响应内容与预期不一致");
  });

  const auto l_local_string_result = co_await request_local_sse(
      split_chunks(k_local_sse_payload, {5, 13, 7, 29}), http_response_body_type::string
  );
  l_result["local_sse_as_string"] = run_case([&] {
    DOODLE_CHICK(
        l_local_string_result.result_ == boost::beast::http::status::ok, "本地 SSE 字符串状态码异常: {}",
        l_local_string_result.result_
    );
    const auto* l_text = std::get_if<std::string>(&l_local_string_result.body_);
    DOODLE_CHICK(l_text != nullptr, "本地 SSE 字符串响应体不是 string");
    DOODLE_CHICK(*l_text == k_local_sse_payload, "本地 SSE 字符串内容与预期不一致");
  });

  const auto l_check_stream_events = [](const std::vector<sse_event_t>& in_parts) {
    DOODLE_CHICK(!in_parts.empty(), "send_stream 未返回响应头");
    const auto* l_head = std::get_if<sse_event_t::res_header>(&in_parts[0].data_);
    DOODLE_CHICK(l_head != nullptr, "send_stream 首项不是响应头");
    DOODLE_CHICK(l_head->status_.has_value(), "send_stream 首项缺少状态码");
    DOODLE_CHICK(*l_head->status_ == boost::beast::http::status::ok, "send_stream 状态码异常");
    DOODLE_CHICK(l_head->header_.has_value(), "send_stream 首项缺少响应头");
    std::string l_body{};
    for (std::size_t l_idx = 1; l_idx < in_parts.size(); ++l_idx) {
      const auto* l_block = std::get_if<std::string>(&in_parts[l_idx].data_);
      DOODLE_CHICK(l_block != nullptr, "send_stream 后续项不是 SSE 消息块");
      l_body += *l_block;
    }
    DOODLE_CHICK(l_body == k_local_sse_payload, "send_stream 原始响应内容与预期不一致");
  };

  case_result_t l_local_stream_result{.pass_ = true};
  try {
    const auto l_events = co_await request_local_sse_stream(split_chunks(k_local_sse_payload, {5, 13, 7, 29}));
    l_check_stream_events(l_events);
  } catch (const std::exception& e) {
    l_local_stream_result.pass_   = false;
    l_local_stream_result.detail_ = e.what();
  }
  l_result["local_sse_send_stream"] = l_local_stream_result;

  case_result_t l_bytewise_stream_result{.pass_ = true};
  try {
    const auto l_events = co_await request_local_sse_stream(split_chunks(k_local_sse_payload, {1}));
    l_check_stream_events(l_events);
  } catch (const std::exception& e) {
    l_bytewise_stream_result.pass_   = false;
    l_bytewise_stream_result.detail_ = e.what();
  }
  l_result["local_sse_send_stream_bytewise"] = l_bytewise_stream_result;

  case_result_t l_default_stream_result{.pass_ = false};
  try {
    scripted_request_sender l_sender{};
    http_request_t l_request{};
    l_request.method_ = boost::beast::http::verb::post;
    l_request.target_ = "/api/v3/responses";
    auto l_stream     = l_sender.send_stream(l_request);
    (void)co_await l_stream.async_resume(boost::asio::use_awaitable);
    l_default_stream_result.detail_ = "默认 send_stream 未抛出异常";
  } catch (const std::exception& e) {
    l_default_stream_result.pass_ =
        std::string{e.what()}.find("不支持流式请求") != std::string::npos;
    l_default_stream_result.detail_ = e.what();
  }
  l_result["sender_send_stream_default_unsupported"] = l_default_stream_result;

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
