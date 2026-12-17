#pragma once
#include <doodle_lib/core/core_set.h>

#include <boost/asio/buffer.hpp>
#include <boost/beast/core/buffer_traits.hpp>
#include <boost/beast/http.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace doodle::http {

struct sse_event_t {
  std::string event_{};
  std::string data_{};
};

struct sse_body {
  using value_type = std::deque<sse_event_t>;

  class reader {
    value_type& body_;
    std::string pending_{};
    std::string event_{};
    std::string data_{};
    bool has_data_{false};

    void dispatch_event() {
      if (has_data_) {
        body_.push_back(sse_event_t{.event_ = std::move(event_), .data_ = std::move(data_)});
      }
      event_.clear();
      data_.clear();
      has_data_ = false;
    }

    void process_line(std::string_view in_line) {
      if (in_line.empty()) {
        dispatch_event();
        return;
      }
      if (in_line.front() == ':') return;

      const auto l_colon = in_line.find(':');
      const auto l_field = in_line.substr(0, l_colon);
      std::string_view l_value{};
      if (l_colon != std::string_view::npos) {
        l_value = in_line.substr(l_colon + 1);
        if (!l_value.empty() && l_value.front() == ' ') l_value.remove_prefix(1);
      }

      if (l_field == "event") {
        event_.assign(l_value);
      } else if (l_field == "data") {
        if (has_data_) data_.push_back('\n');
        data_.append(l_value);
        has_data_ = true;
      }
    }

    void parse_pending() {
      std::size_t l_start = 0;
      for (;;) {
        const auto l_pos = pending_.find('\n', l_start);
        if (l_pos == std::string::npos) break;
        std::string_view l_line{pending_.data() + l_start, l_pos - l_start};
        if (!l_line.empty() && l_line.back() == '\r') l_line.remove_suffix(1);
        l_start = l_pos + 1;
        process_line(l_line);
      }
      pending_.erase(0, l_start);
    }

   public:
    template <bool isRequest, class Fields>
    explicit reader(boost::beast::http::header<isRequest, Fields>&, value_type& in_body)
        : body_(in_body) {}

    void init(boost::optional<std::uint64_t> const&, boost::system::error_code& ec) { ec = {}; }

    template <class ConstBufferSequence>
    std::size_t put(ConstBufferSequence const& in_buffers, boost::system::error_code& ec) {
      const auto l_extra    = boost::beast::buffer_bytes(in_buffers);
      const auto l_old_size = pending_.size();
      pending_.resize(l_old_size + l_extra);
      boost::asio::buffer_copy(
          boost::asio::mutable_buffer{pending_.data() + l_old_size, l_extra}, in_buffers
      );
      parse_pending();
      ec = {};
      return l_extra;
    }

    void finish(boost::system::error_code& ec) {
      if (!pending_.empty()) {
        std::string_view l_line{pending_};
        if (!l_line.empty() && l_line.back() == '\r') l_line.remove_suffix(1);
        process_line(l_line);
        pending_.clear();
      }
      dispatch_event();
      ec = {};
    }
  };
};

}  // namespace doodle::http
