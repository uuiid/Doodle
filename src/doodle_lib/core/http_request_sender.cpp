#include "http_request_sender.h"

#include <doodle_core/exception/exception.h>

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

template <typename ClientT>
boost::asio::awaitable<http_response_t> do_send(ClientT& in_client, const http_request_t& in_request) {
  http_response_t l_result{};
  l_result.header_ = {};

  if (const auto l_fp = std::get_if<http_file_body_t>(&in_request.body_); l_fp != nullptr) {
    DOODLE_CHICK(!l_fp->path_.empty(), "发送文件请求时未给出文件路径");
    boost::beast::http::request<boost::beast::http::file_body> l_req{in_request.method_, in_request.target_, 11};
    l_req.base() = in_request.header_;
    boost::beast::error_code l_ec{};
    l_req.body().open(l_fp->path_.generic_string().c_str(), boost::beast::file_mode::scan, l_ec);
    DOODLE_CHICK(!l_ec, "打开发送文件失败: {} ({})", l_fp->path_.generic_string(), l_ec.message());
    boost::beast::http::response<http::basic_json_body> l_res{};
    co_await in_client.read_and_write(l_req, l_res, boost::asio::use_awaitable);
    l_result.result_ = l_res.result();
    l_result.header_ = l_res.base();
    l_result.body_   = l_res.body();
    co_return l_result;
  }

  boost::beast::http::request<boost::beast::http::string_body> l_req{in_request.method_, in_request.target_, 11};
  l_req.base() = in_request.header_;
  l_req.body() = in_request.body_as_string();
  l_req.prepare_payload();

  boost::beast::http::response<http::basic_json_body> l_res{};
  co_await in_client.read_and_write(l_req, l_res, boost::asio::use_awaitable);
  l_result.result_ = l_res.result();
  l_result.header_ = l_res.base();
  l_result.body_   = l_res.body();
  co_return l_result;
}

}  // namespace

beast_request_sender::beast_request_sender(std::string in_server_url)
    : server_url_(std::move(in_server_url)), is_ssl_(server_url_.starts_with("https://")) {
  if (is_ssl_) {
    auto l_ctx = core_set::get_set().ctx_ptr;
    DOODLE_CHICK(l_ctx != nullptr, "ssl context 未初始化(见 core_set::ctx_ptr), 无法创建 https 请求发送器: {}", server_url_);
    ssl_client_ = std::make_shared<http_client_ssl>(server_url_, *l_ctx);
    return;
  }
  plain_client_ = std::make_shared<http_client>(server_url_);
}

boost::asio::awaitable<http_response_t> beast_request_sender::send(const http_request_t& in_request) {
  if (is_ssl_) {
    ssl_client_->set_timeout(in_request.timeout_);
    co_return co_await do_send(*ssl_client_, in_request);
  }

  plain_client_->set_timeout(in_request.timeout_);
  co_return co_await do_send(*plain_client_, in_request);
}

}  // namespace doodle::http
