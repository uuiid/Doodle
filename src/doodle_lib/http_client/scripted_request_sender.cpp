#include "scripted_request_sender.h"

namespace doodle::http {

bool scripted_request_sender::rule_t::match(const http_request_t& in_request) const {
  return in_request.method_ == method_ && in_request.target_.starts_with(target_prefix_);
}

http_response_t scripted_request_sender::rule_t::next() {
  if (responses_.empty()) return fallback_;
  auto l_result = std::move(responses_.front());
  responses_.pop_front();
  return l_result;
}

void scripted_request_sender::add_rule(
    boost::beast::http::verb in_method, std::string in_target_prefix, std::deque<http_response_t> in_responses,
    http_response_t in_fallback
) {
  rules_.push_back(
      rule_t{
          .method_        = in_method,
          .target_prefix_ = std::move(in_target_prefix),
          .responses_     = std::move(in_responses),
          .fallback_      = std::move(in_fallback),
      }
  );
}

boost::asio::awaitable<http_response_t> scripted_request_sender::send(const http_request_t& in_request) {
  received_.push_back(in_request);

  for (auto& l_rule : rules_) {
    if (l_rule.match(in_request)) co_return l_rule.next();
  }

  http_response_t l_result{};
  l_result.result_ = boost::beast::http::status::not_found;
  l_result.body_   = nlohmann::json{{"error", "没有匹配的模拟响应"}};
  co_return l_result;
}

}  // namespace doodle::http
