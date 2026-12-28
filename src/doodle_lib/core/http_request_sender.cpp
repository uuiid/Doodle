#include "http_request_sender.h"

#include <doodle_core/exception/exception.h>

#include <doodle_lib/lib_warp/boost_fmt_beast.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/core/http_client_core.h>
#include <doodle_lib/doodle_lib_fwd.h>
#include <doodle_lib/logger/logger.h>

#include <boost/beast/core/file_base.hpp>
#include <boost/beast/http/file_body.hpp>

#include <memory>

namespace doodle::http {

namespace {

template <typename ClientT, typename RequestT>
boost::asio::awaitable<http_response_t> do_send(
    ClientT& in_client, RequestT in_req, http_response_body_type in_response_body_type,
    std::string_view in_response_file_extension
) {
  http_response_t l_result{};
  switch (in_response_body_type) {
    case http_response_body_type::json: {
      boost::beast::http::response<http::basic_json_body> l_res{};
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.header_ = l_res.base();
      l_result.body_   = l_res.body();
      break;
    }
    case http_response_body_type::string: {
      boost::beast::http::response<boost::beast::http::string_body> l_res{};
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.header_ = l_res.base();
      l_result.body_   = std::move(l_res.body());
      break;
    }
    case http_response_body_type::empty: {
      boost::beast::http::response<boost::beast::http::empty_body> l_res{};
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.header_ = l_res.base();
      l_result.body_   = std::string{};
      break;
    }
    case http_response_body_type::file: {
      auto l_dir = core_set::get_set().get_cache_root("http");
      auto l_path = l_dir / (core_set::get_set().get_uuid_str() + std::string{in_response_file_extension});
      boost::beast::http::response<boost::beast::http::file_body> l_res{};
      boost::system::error_code l_ec{};
      l_res.body().open(l_path.generic_string().c_str(), boost::beast::file_mode::write, l_ec);
      DOODLE_CHICK(!l_ec, "打开响应缓存文件失败: {} ({})", l_path.generic_string(), l_ec.message());
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.header_ = l_res.base();
      l_result.body_   = http_file_body_t{.path_ = l_path};
      break;
    }
    case http_response_body_type::sse: {
      boost::beast::http::response<sse_body> l_res{};
      co_await in_client.read_and_write(in_req, l_res, boost::asio::use_awaitable);
      l_result.result_ = l_res.result();
      l_result.header_ = l_res.base();
      l_result.body_   = std::move(l_res.body());
      break;
    }
  }
  co_return l_result;
}

template <typename ClientT>
boost::asio::awaitable<http_response_t> do_send(ClientT& in_client, const http_request_t& in_request) {
  if (std::holds_alternative<http_file_body_t>(in_request.body_))
    return do_send(
        in_client, in_request.make_file_request(in_client.server_ip_and_port_), in_request.response_body_type_,
        in_request.response_file_extension_
    );

  return do_send(
      in_client, in_request.make_string_request(in_client.server_ip_and_port_), in_request.response_body_type_,
      in_request.response_file_extension_
  );
}

}  // namespace

beast_request_sender::beast_request_sender(std::string in_server_url) : server_url_(std::move(in_server_url)) {
  if (server_url_.starts_with("https://")) {
    auto l_ctx = core_set::get_set().ctx_ptr;
    DOODLE_CHICK(l_ctx != nullptr, "ssl context 未初始化(见 core_set::ctx_ptr), 无法创建 https 请求发送器: {}", server_url_);
    client_ = std::make_shared<http_client_ssl>(server_url_, *l_ctx);
    return;
  }
  client_ = std::make_shared<http_client>(server_url_);
}

boost::asio::awaitable<http_response_t> beast_request_sender::send(const http_request_t& in_request) {
  return std::visit(
      [&in_request](const auto& in_client) {
        in_client->set_timeout(in_request.timeout_);
        in_client->body_limit_ = in_request.body_limit_;
        return do_send(*in_client, in_request);
      },
      client_
  );
}

boost::asio::experimental::generator<sse_event_t> http_request_sender::send_stream(
    const http_request_t& in_request
) {
  throw_exception(doodle_error{"当前 http_request_sender 不支持流式请求: {}", in_request.target_});
}

boost::asio::experimental::generator<sse_event_t> beast_request_sender::send_stream(
    const http_request_t& in_request
) {
  return std::visit(
      [&in_request](const auto& in_client) {
        in_client->set_timeout(in_request.timeout_);
        in_client->body_limit_ = in_request.body_limit_;
        return in_client->read_and_write_sse(in_request.make_string_request(in_client->server_ip_and_port_));
      },
      client_
  );
}

}  // namespace doodle::http
