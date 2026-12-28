#pragma once

#include <doodle_lib/doodle_lib_fwd.h>
#include <doodle_lib/http_method/seed_email.h>

#include <boost/asio/ssl/context.hpp>
#include <boost/process.hpp>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace doodle {

/**
 * @brief 全局静态设置类
 *
 * @warning 这个类本身的初始化极为基本和简单
 */

class DOODLELIB_API core_set : public boost::noncopyable {
  friend class user;

 public:
  static core_set& get_set();

  void set_root(const FSys::path& in_root);
  [[nodiscard]] FSys::path get_cache_root() const;
  [[nodiscard]] FSys::path get_cache_root(const FSys::path& in_path) const;

  // doc路径
  [[nodiscard]] FSys::path get_doc() const;

  boost::uuids::uuid get_uuid();
  std::string get_uuid_str();

  std::uint32_t timeout;
  std::uint16_t p_max_thread;

  std::locale utf8_locale;

  FSys::path p_root;
  FSys::path p_doc;

  FSys::path ue4_path;
  std::string ue4_version;
  std::int32_t maya_version;

  std::string server_ip{};

  // 对外公开素材 URL 时使用的端口(站点内相对路径补成 http://{ip}:{port}{path})。
  // 注意: 这是「公开前缀」而非监听端口; 监听端口为 0(随机)时只有 run_http_listener 里
  // publish_listener_port 知道真实端口, 本值仅作兜底。
  std::uint16_t public_url_port_{38192};

  // 代理地址(写入 http_client_proxy 的 SOCKS5 客户端)。只支持 socks5:// 且不带用户名密码, 空串表示直连。
  std::string http_proxy_url_{"socks5://127.0.0.1:20122"};

  void save();
  // 只读模式
  std::atomic_bool read_only_mode_{false};
  // 用户工作根目录
  FSys::path user_work_root_{};

  std::shared_ptr<sqlite_storage> database_;
  // 内部分布式渲染客户端弱指针
  std::weak_ptr<void> internal_distributed_render_client_;
  // 原子计数(http连接条数)
  std::atomic_uint64_t http_connection_count_{0};

  std::shared_ptr<boost::asio::ssl::context> ctx_ptr;
  std::shared_ptr<socket_io::sid_ctx> sid_ctx_{};
  std::shared_ptr<http::kitsu_ctx_t> kitsu_ctx_{};
  std::shared_ptr<mcp::tool_registry> mcp_tool_registry_{};
  std::shared_ptr<exe_runner> exe_runner_{};
  std::shared_ptr<maya_ctx> maya_ctx_{};
  std::shared_ptr<ue_ctx> ue_ctx_{};
  std::shared_ptr<http::ai_client_factory> ai_client_factory_{};
  email::seed_email seed_email_{"", 0, "", ""};
  // onnxruntime env
  std::shared_ptr<void> ort_env_ptr_;

 private:
  // 用户名称
  std::string user_name;
  /**
   * @brief 在初始化的时候，我们会进行一些设置，这些设置是及其基本的
   *
   */
  core_set();

 private:
  // 这里是序列化的代码
  friend void to_json(nlohmann::json& j, const core_set& p);
  friend void from_json(const nlohmann::json& j, core_set& p);
};

struct http_connection_guard {
  http_connection_guard() : owns_{true} {
    core_set::get_set().http_connection_count_.fetch_add(1, std::memory_order_relaxed);
  }
  ~http_connection_guard() {
    if (owns_) core_set::get_set().http_connection_count_.fetch_sub(1, std::memory_order_relaxed);
  }

  // 拷贝：新对象持有新的计数
  http_connection_guard(const http_connection_guard&) : owns_{true} {
    core_set::get_set().http_connection_count_.fetch_add(1, std::memory_order_relaxed);
  }
  http_connection_guard& operator=(const http_connection_guard& other) {
    if (this != &other) {
      if (!owns_) {
        owns_ = true;
        core_set::get_set().http_connection_count_.fetch_add(1, std::memory_order_relaxed);
      }
    }
    return *this;
  }

  // 移动：转移所有权，源对象不再拥有计数
  http_connection_guard(http_connection_guard&& other) noexcept : owns_{std::exchange(other.owns_, false)} {}
  http_connection_guard& operator=(http_connection_guard&& other) noexcept {
    if (this != &other) {
      if (owns_) core_set::get_set().http_connection_count_.fetch_sub(1, std::memory_order_relaxed);
      owns_ = std::exchange(other.owns_, false);
    }
    return *this;
  }

 private:
  bool owns_{false};
};

void to_json(nlohmann::json& j, const core_set& p);
void from_json(const nlohmann::json& j, core_set& p);

}  // namespace doodle
