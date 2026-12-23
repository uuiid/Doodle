#pragma once
#include <doodle_lib/core/core_set.h>

#include <boost/asio/buffer.hpp>
#include <boost/beast/core/buffer_traits.hpp>
#include <boost/beast/http.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace doodle::http {

struct sse_event_t {
  struct res_header {
    std::optional<boost::beast::http::status> status_{};
    std::optional<boost::beast::http::response_header<>> header_{};
  };
  std::variant<res_header, std::string> data_{};
};

struct sse_body {
  using value_type = std::deque<sse_event_t>;

  class reader {
    value_type& body_;
    bool raw_mode_{false};
    std::function<bool()> resolve_raw_mode_{};
    std::string pending_{};

    void push_message(std::string in_message) {
      sse_event_t l_event{};
      l_event.data_ = std::move(in_message);
      body_.push_back(std::move(l_event));
    }

    void extract_messages() {
      for (;;) {
        const auto l_lf   = pending_.find("\n\n");
        const auto l_crlf = pending_.find("\r\n\r\n");
        std::size_t l_pos   = std::string::npos;
        std::size_t l_delim = 0;
        if (l_lf != std::string::npos) {
          l_pos   = l_lf;
          l_delim = 2;
        }
        if (l_crlf != std::string::npos && (l_pos == std::string::npos || l_crlf < l_pos)) {
          l_pos   = l_crlf;
          l_delim = 4;
        }
        if (l_pos == std::string::npos) break;
        const auto l_end = l_pos + l_delim;
        push_message(pending_.substr(0, l_end));
        pending_.erase(0, l_end);
      }
    }

   public:
    template <bool isRequest, class Fields>
    explicit reader(boost::beast::http::header<isRequest, Fields>& in_header, value_type& in_body)
        : body_(in_body) {
      if constexpr (!isRequest) {
        resolve_raw_mode_ = [&in_header]() {
          const auto l_status       = in_header.result();
          const auto l_content_type = in_header[boost::beast::http::field::content_type];
          const bool l_success      = static_cast<std::uint16_t>(l_status) >= 200 &&
                                      static_cast<std::uint16_t>(l_status) < 300;
          return !l_success || l_content_type.find("text/event-stream") == std::string_view::npos;
        };
      }
    }

    void init(boost::optional<std::uint64_t> const&, boost::system::error_code& ec) { ec = {}; }

    template <class ConstBufferSequence>
    std::size_t put(ConstBufferSequence const& in_buffers, boost::system::error_code& ec) {
      if (resolve_raw_mode_) {
        raw_mode_         = resolve_raw_mode_();
        resolve_raw_mode_ = {};
      }
      const auto l_extra    = boost::beast::buffer_bytes(in_buffers);
      const auto l_old_size = pending_.size();
      pending_.resize(l_old_size + l_extra);
      boost::asio::buffer_copy(
          boost::asio::mutable_buffer{pending_.data() + l_old_size, l_extra}, in_buffers
      );
      if (!raw_mode_) extract_messages();
      ec = {};
      return l_extra;
    }

    void finish(boost::system::error_code& ec) {
      if (!pending_.empty()) {
        push_message(std::move(pending_));
        pending_.clear();
      }
      ec = {};
    }
  };
};

}  // namespace doodle::http
