#include "core_set.h"

#include <doodle_core/configure/static_value.h>
#include <doodle_core/lib_warp/boost_uuid_warp.h>
#include <doodle_core/metadata/user.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/exe_warp/maya_exe.h>
#include <doodle_lib/exe_warp/ue_exe.h>
#include <doodle_lib/logger/logger.h>

#include <boost/algorithm/string.hpp>
#include <boost/locale.hpp>

#include <ShlObj.h>
#include <wil/result.h>

namespace doodle {
namespace {
FSys::path get_pwd() {
  /// 这里我们手动做一些工作
  /// 获取环境变量 FOLDERID_Documents
  wil::unique_cotaskmem_string pManager_ptr{};
  LOG_IF_FAILED(::SHGetKnownFolderPath(FOLDERID_Documents, NULL, nullptr, pManager_ptr.put()));
  if (!pManager_ptr) return {};
  auto k_path = FSys::path{pManager_ptr.get()};
  return k_path;
}
}  // namespace
core_set& core_set::get_set() {
  static core_set install{};
  return install;
}

core_set::core_set()
    : timeout(3600),
      p_max_thread(3),
      utf8_locale(boost::locale::generator().generate("zh_CN.UTF-8")),
      p_root(FSys::temp_directory_path() / "Doodle"),
      p_doc(get_pwd() / "doodle"),
      maya_version(2024),
#ifdef NDEBUG
      server_ip("http://192.168.40.188:50025"),
      public_url_port_(38192)
#else
      server_ip("http://192.168.20.89:50025"),
      public_url_port_(38193)
#endif
{
  if (!FSys::exists(p_doc)) FSys::create_directories(p_doc);
  if (!FSys::exists(get_cache_root())) {
    FSys::create_directories(get_cache_root());
  }

  if (FSys::path l_k_setting_file_name = get_doc() / doodle_config::config_name; FSys::exists(l_k_setting_file_name)) {
    default_logger_raw()->log(log_loc(), level::warn, "读取配置文件 {}", l_k_setting_file_name);
    try {
      FSys::ifstream l_in_josn{l_k_setting_file_name, std::ifstream::binary};
      auto l_data = nlohmann::json::parse(l_in_josn);
      l_data.at("setting").get_to(*this);
    } catch (const nlohmann::json::parse_error& err) {
      SPDLOG_DEBUG(boost::diagnostic_information(err));
    }
  }
}

boost::uuids::uuid core_set::get_uuid() {
  static thread_local boost::uuids::time_generator_v7 g_uuid_gen{};
  return g_uuid_gen();
}

FSys::path core_set::get_doc() const { return p_doc; }

void core_set::set_root(const FSys::path& in_root) { p_root = in_root; }

FSys::path core_set::get_cache_root() const { return p_root; }

FSys::path core_set::get_cache_root(const FSys::path& in_path) const {
  auto path = p_root / in_path;
  if (!FSys::exists(path)) FSys::create_directories(path);
  return path;
}

std::string core_set::get_uuid_str() { return boost::uuids::to_string(get_uuid()); }

void core_set::save() {
  try {
    auto l_k_setting_file_name = get_doc() / doodle_config::config_name;
    FSys::ofstream l_out_josn{l_k_setting_file_name, std::ifstream::binary};
    l_out_josn << nlohmann::json{{"setting", *this}}.dump();
  } catch (...) {
    default_logger_raw()->error("保存配置文件错误 {}", boost::current_exception_diagnostic_information());
  }
}

void to_json(nlohmann::json& j, const core_set& p) {
  j["max_thread"]     = p.p_max_thread;
  j["timeout"]        = p.timeout;
  j["ue4_path"]       = p.ue4_path;
  j["ue4_version"]    = p.ue4_version;
  j["user_name"]      = p.user_name;
  j["maya_version"]   = p.maya_version;
  j["server_ip"]      = p.server_ip;

  j["user_work_root"] = p.user_work_root_;

  j["public_url_port"] = p.public_url_port_;
  j["http_proxy_url"]  = p.http_proxy_url_;
}

void from_json(const nlohmann::json& j, core_set& p) {
  if (j.count("ue4_setting")) {
    j["ue4_setting"].at("ue4_path").get_to(p.ue4_path);
    j["ue4_setting"].at("ue4_version").get_to(p.ue4_version);
  }
  if (j.count("ue4_path")) j["ue4_path"].get_to(p.ue4_path);
  if (j.count("ue4_version")) j["ue4_version"].get_to(p.ue4_version);
  j.at("max_thread").get_to(p.p_max_thread);
  j.at("timeout").get_to(p.timeout);
  /// \brief 兼容旧版本段配置文件
  if (j.contains("user_name")) j.at("user_name").get_to(p.user_name);

  if (j.contains("maya_version")) j.at("maya_version").get_to(p.maya_version);
  if (j.contains("server_ip")) j.at("server_ip").get_to(p.server_ip);

  if (j.contains("user_work_root")) j.at("user_work_root").get_to(p.user_work_root_);
  if (j.contains("public_url_port")) j.at("public_url_port").get_to(p.public_url_port_);
  if (j.contains("http_proxy_url")) j.at("http_proxy_url").get_to(p.http_proxy_url_);
}

}  // namespace doodle
