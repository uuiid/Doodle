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

template <typename RequestT>
void copy_headers(const http_request_t& in_request, RequestT& in_req, std::string_view in_host) {
  for (const auto& l_field : in_request.header_) in_req.insert(l_field.name_string(), l_field.value());
  if (in_req.base().find(boost::beast::http::field::host) != in_req.base().end()) return;
  in_req.set(boost::beast::http::field::host, in_host);
}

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
boost::asio::awaitable<http_response_t> do_send(
    ClientT& in_client, const http_request_t& in_request, std::string_view in_host
) {
  if (const auto l_fp = std::get_if<http_file_body_t>(&in_request.body_); l_fp != nullptr) {
    DOODLE_CHICK(!l_fp->path_.empty(), "发送文件请求时未给出文件路径");
    boost::beast::http::request<boost::beast::http::file_body> l_req{in_request.method_, in_request.target_, 11};
    copy_headers(in_request, l_req, in_host);
    boost::beast::error_code l_ec{};
    l_req.body().open(l_fp->path_.generic_string().c_str(), boost::beast::file_mode::scan, l_ec);
    DOODLE_CHICK(!l_ec, "打开发送文件失败: {} ({})", l_fp->path_.generic_string(), l_ec.message());
    return do_send(
        in_client, std::move(l_req), in_request.response_body_type_, in_request.response_file_extension_
    );
  }

  boost::beast::http::request<boost::beast::http::string_body> l_req{in_request.method_, in_request.target_, 11};
  copy_headers(in_request, l_req, in_host);
  l_req.body() = in_request.body_as_string();
  l_req.prepare_payload();
  return do_send(in_client, std::move(l_req), in_request.response_body_type_, in_request.response_file_extension_);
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
  if (auto* l_ssl = std::get_if<std::shared_ptr<http_client_ssl>>(&client_); l_ssl != nullptr) {
    (*l_ssl)->set_timeout(in_request.timeout_);
    (*l_ssl)->body_limit_ = in_request.body_limit_;
    return do_send(**l_ssl, in_request, (*l_ssl)->server_ip_and_port_);
  }

  auto& l_plain         = std::get<std::shared_ptr<http_client>>(client_);
  l_plain->set_timeout(in_request.timeout_);
  l_plain->body_limit_ = in_request.body_limit_;
  return do_send(*l_plain, in_request, l_plain->server_ip_and_port_);
}

boost::asio::experimental::generator<sse_event_t> http_request_sender::send_stream(
    const http_request_t& in_request
) {
  throw_exception(doodle_error{"当前 http_request_sender 不支持流式请求: {}", in_request.target_});
}

boost::asio::experimental::generator<sse_event_t> beast_request_sender::send_stream(
    const http_request_t& in_request
) {
  if (auto* l_ssl = std::get_if<std::shared_ptr<http_client_ssl>>(&client_); l_ssl != nullptr) {
    (*l_ssl)->set_timeout(in_request.timeout_);
    (*l_ssl)->body_limit_ = in_request.body_limit_;
    boost::beast::http::request<boost::beast::http::string_body> l_req{
        in_request.method_, in_request.target_, 11
    };
    copy_headers(in_request, l_req, (*l_ssl)->server_ip_and_port_);
    l_req.body() = in_request.body_as_string();
    return (*l_ssl)->read_and_write_sse(std::move(l_req));
  }

  auto& l_plain = std::get<std::shared_ptr<http_client>>(client_);
  l_plain->set_timeout(in_request.timeout_);
  l_plain->body_limit_ = in_request.body_limit_;
  boost::beast::http::request<boost::beast::http::string_body> l_req{
      in_request.method_, in_request.target_, 11
  };
  copy_headers(in_request, l_req, l_plain->server_ip_and_port_);
  l_req.body() = in_request.body_as_string();
  return l_plain->read_and_write_sse(std::move(l_req));
}

}  // namespace doodle::http
