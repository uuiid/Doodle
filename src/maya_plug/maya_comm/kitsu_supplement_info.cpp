//
// Created by TD on 2026/12/7.
//

#include "kitsu_supplement_info.h"

#include <doodle_core/doodle_core.h>

#include <maya_plug/data/maya_conv_str.h>
#include <maya_plug/data/maya_display.h>

#include <boost/locale.hpp>

#include <Windows.h>
#include <TlHelp32.h>
#include <wil/resource.h>
#include <wil/result.h>
#include <wil/result_macros.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <string>
#include <string_view>
#include <vector>

namespace doodle::maya_plug {
namespace {

constexpr wchar_t k_shm_name_prefix[]{L"doodle_http_listener_port_"};
constexpr std::uint32_t k_shm_magic{0x444C'5054U};
constexpr std::uint32_t k_shm_version{1};
constexpr std::wstring_view k_exe_file_name{L"doodle_kitsu_supplement.exe"};

struct listener_port_shm_t {
  std::uint32_t magic_;
  std::uint32_t version_;
  std::uint16_t port_;
  std::uint16_t reserved_;
};

struct kitsu_supplement_instance_t {
  std::uint32_t pid_{};
  std::uint16_t port_{};
  FSys::path exe_path_{};
};

bool is_kitsu_supplement_exe_path(const FSys::path& in_path) {
  const std::wstring l_name = in_path.filename().wstring();
  if (l_name.size() != k_exe_file_name.size()) return false;
  return std::equal(l_name.begin(), l_name.end(), k_exe_file_name.begin(), [](wchar_t in_left, wchar_t in_right) {
    return std::towlower(in_left) == std::towlower(in_right);
  });
}

FSys::path process_image_path(std::uint32_t in_pid) {
  auto l_handle = wil::unique_handle{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, in_pid)};
  THROW_LAST_ERROR_IF_NULL(l_handle);
  std::wstring l_path(32768, L'\0');
  DWORD l_size = static_cast<DWORD>(l_path.size());
  THROW_IF_WIN32_BOOL_FALSE(QueryFullProcessImageNameW(l_handle.get(), 0, l_path.data(), &l_size));
  l_path.resize(l_size);
  return FSys::path{l_path};
}

std::vector<std::uint32_t> list_process_ids() {
  std::vector<std::uint32_t> l_r{};
  auto l_snap = wil::unique_handle{CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)};
  THROW_LAST_ERROR_IF(l_snap.get() == INVALID_HANDLE_VALUE);
  PROCESSENTRY32W l_entry{};
  l_entry.dwSize = sizeof(PROCESSENTRY32W);
  for (BOOL l_more = Process32FirstW(l_snap.get(), &l_entry); l_more != FALSE;
       l_more       = Process32NextW(l_snap.get(), &l_entry))
    l_r.emplace_back(static_cast<std::uint32_t>(l_entry.th32ProcessID));
  std::ranges::sort(l_r);
  return l_r;
}

std::uint16_t read_listener_port(std::uint32_t in_pid) {
  const std::wstring l_name = std::wstring{k_shm_name_prefix} + std::to_wstring(in_pid);
  auto l_mapping            = wil::unique_handle{OpenFileMappingW(FILE_MAP_READ, FALSE, l_name.c_str())};
  THROW_LAST_ERROR_IF_NULL(l_mapping);
  auto l_view = wil::unique_mapview_ptr<const listener_port_shm_t>{
      static_cast<const listener_port_shm_t*>(
          MapViewOfFile(l_mapping.get(), FILE_MAP_READ, 0, 0, sizeof(listener_port_shm_t))
      )
  };
  THROW_LAST_ERROR_IF_NULL(l_view);

  listener_port_shm_t l_data{};
  std::memcpy(&l_data, l_view.get(), sizeof(l_data));
  THROW_WIN32_IF(
      ERROR_INVALID_DATA, l_data.magic_ != k_shm_magic || l_data.version_ != k_shm_version || l_data.port_ == 0
  );
  return l_data.port_;
}

std::vector<kitsu_supplement_instance_t> list_kitsu_supplement_instance() {
  std::vector<kitsu_supplement_instance_t> l_r{};
  for (const auto l_pid : list_process_ids()) {
    FSys::path l_path{};
    try {
      l_path = process_image_path(l_pid);
    } catch (const wil::ResultException&) {
      continue;
    }
    if (!is_kitsu_supplement_exe_path(l_path)) continue;

    std::uint16_t l_port{};
    try {
      l_port = read_listener_port(l_pid);
    } catch (const wil::ResultException&) {
      display_warning("kitsu_supplement 进程 {} 尚未发布监听端口, 已跳过", l_pid);
      continue;
    }
    l_r.emplace_back(kitsu_supplement_instance_t{
        .pid_ = l_pid, .port_ = l_port, .exe_path_ = std::move(l_path)
    });
  }
  return l_r;
}

}  // namespace

kitsu_supplement_info::kitsu_supplement_info()  = default;
kitsu_supplement_info::~kitsu_supplement_info() = default;

MStatus kitsu_supplement_info::doIt(const MArgList& in_list) {
  std::vector<kitsu_supplement_instance_t> l_instances{};
  try {
    l_instances = list_kitsu_supplement_instance();
  } catch (const wil::ResultException& in_err) {
    display_error("枚举 kitsu_supplement 进程失败: {}", in_err.what());
    return MS::kFailure;
  }

  if (l_instances.size() > 0) {
    MStringArray l_array{};
    for (const auto& l_instance : l_instances) {
      l_array.append(conv::to_ms(std::to_string(l_instance.pid_)));
      l_array.append(conv::to_ms(std::to_string(l_instance.port_)));
      l_array.append(conv::to_ms(boost::locale::conv::utf_to_utf<char>(l_instance.exe_path_.wstring())));
    }
    setResult(l_array);
    return MS::kSuccess;
  }

  display_error("没有找到运行中的 kitsu_supplement 进程或其监听端口");
  return MS::kFailure;
}

}  // namespace doodle::maya_plug
