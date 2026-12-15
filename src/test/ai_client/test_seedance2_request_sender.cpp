#include "test_seedance2_request_sender.h"

namespace doodle::http {

void test_seedance2_request_sender::add_rule(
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

boost::asio::awaitable<http_response_t> test_seedance2_request_sender::send(const http_request_t& in_request) {
  received_.push_back(in_request);

  for (auto& l_rule : rules_) {
    if (in_request.method_ != l_rule.method_ || !in_request.target_.starts_with(l_rule.target_prefix_)) continue;
    if (l_rule.responses_.empty()) co_return l_rule.fallback_;
    auto l_result = std::move(l_rule.responses_.front());
    l_rule.responses_.pop_front();
    co_return l_result;
  }

  http_response_t l_result{};
  l_result.result_ = boost::beast::http::status::not_found;
  l_result.body_   = nlohmann::json{{"error", "test sender 没有匹配的模拟响应"}};
  co_return l_result;
}

}  // namespace doodle::http
