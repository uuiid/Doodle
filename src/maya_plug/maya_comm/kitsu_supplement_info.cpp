//
// Created by TD on 2026/12/7.
//

#include "kitsu_supplement_info.h"

#include <maya_plug/data/maya_conv_str.h>
#include <maya_plug/data/maya_display.h>

#include <Windows.h>
#include <TlHelp32.h>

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
  std::string exe_path_{};
};

std::string to_utf8(const std::wstring& in_string) {
  if (in_string.empty()) return {};
  const int l_size = WideCharToMultiByte(CP_UTF8, 0, in_string.data(), static_cast<int>(in_string.size()), nullptr, 0, nullptr, nullptr);
  if (l_size <= 0) return {};
  std::string l_r(static_cast<std::size_t>(l_size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, in_string.data(), static_cast<int>(in_string.size()), l_r.data(), l_size, nullptr, nullptr);
  return l_r;
}

bool is_kitsu_supplement_exe_path(const std::wstring& in_path) {
  const auto l_bar = in_path.rfind(L'\\');
  const std::wstring_view l_name = l_bar == std::wstring::npos ? std::wstring_view{in_path}
                                                               : std::wstring_view{in_path}.substr(l_bar + 1);
  if (l_name.size() != k_exe_file_name.size()) return false;
  return std::equal(l_name.begin(), l_name.end(), k_exe_file_name.begin(), [](wchar_t in_left, wchar_t in_right) {
    return std::towlower(in_left) == std::towlower(in_right);
  });
}

std::wstring process_image_path(std::uint32_t in_pid) {
  HANDLE l_handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, in_pid);
  if (l_handle == nullptr) return {};
  std::wstring l_path(32768, L'\0');
  DWORD l_size = static_cast<DWORD>(l_path.size());
  const BOOL l_ok = QueryFullProcessImageNameW(l_handle, 0, l_path.data(), &l_size);
  CloseHandle(l_handle);
  if (l_ok == FALSE) return {};
  l_path.resize(l_size);
  return l_path;
}

std::vector<std::uint32_t> list_process_ids() {
  std::vector<std::uint32_t> l_r{};
  HANDLE l_snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (l_snap == INVALID_HANDLE_VALUE) return l_r;
  PROCESSENTRY32W l_entry{};
  l_entry.dwSize = sizeof(PROCESSENTRY32W);
  for (BOOL l_more = Process32FirstW(l_snap, &l_entry); l_more != FALSE; l_more = Process32NextW(l_snap, &l_entry))
    l_r.emplace_back(static_cast<std::uint32_t>(l_entry.th32ProcessID));
  CloseHandle(l_snap);
  std::ranges::sort(l_r);
  return l_r;
}

bool read_listener_port(std::uint32_t in_pid, std::uint16_t& out_port) {
  const std::wstring l_name = std::wstring{k_shm_name_prefix} + std::to_wstring(in_pid);
  HANDLE l_mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, l_name.c_str());
  if (l_mapping == nullptr) return false;
  const auto* l_view = static_cast<const listener_port_shm_t*>(MapViewOfFile(l_mapping, FILE_MAP_READ, 0, 0, sizeof(listener_port_shm_t)));
  if (l_view == nullptr) {
    CloseHandle(l_mapping);
    return false;
  }
  listener_port_shm_t l_data{};
  std::memcpy(&l_data, l_view, sizeof(l_data));
  UnmapViewOfFile(l_view);
  CloseHandle(l_mapping);

  if (l_data.magic_ != k_shm_magic || l_data.version_ != k_shm_version || l_data.port_ == 0) return false;
  out_port = l_data.port_;
  return true;
}

std::vector<kitsu_supplement_instance_t> list_kitsu_supplement_instance() {
  std::vector<kitsu_supplement_instance_t> l_r{};
  for (const auto l_pid : list_process_ids()) {
    const auto l_path = process_image_path(l_pid);
    if (!is_kitsu_supplement_exe_path(l_path)) continue;

    std::uint16_t l_port{};
    if (!read_listener_port(l_pid, l_port)) {
      display_warning("kitsu_supplement 进程 {} 尚未发布监听端口, 已跳过", l_pid);
      continue;
    }
    l_r.emplace_back(kitsu_supplement_instance_t{
        .pid_ = l_pid, .port_ = l_port, .exe_path_ = to_utf8(l_path)
    });
  }
  return l_r;
}

}  // namespace

kitsu_supplement_info::kitsu_supplement_info()  = default;
kitsu_supplement_info::~kitsu_supplement_info() = default;

MStatus kitsu_supplement_info::doIt(const MArgList& in_list) {
  const auto l_instances = list_kitsu_supplement_instance();
  if (l_instances.size() > 0) {
    MStringArray l_array{};
    for (const auto& l_instance : l_instances) {
      l_array.append(conv::to_ms(std::to_string(l_instance.pid_)));
      l_array.append(conv::to_ms(std::to_string(l_instance.port_)));
      l_array.append(conv::to_ms(l_instance.exe_path_));
    }
    setResult(l_array);
    return MS::kSuccess;
  }

  display_error("没有找到运行中的 kitsu_supplement 进程或其监听端口");
  return MS::kFailure;
}

}  // namespace doodle::maya_plug
