//
// Created by TD on 25-5-15.
//

#pragma once

#include <doodle_lib/doodle_lib_fwd.h>

namespace doodle {
class sqlite_storage;
}

namespace doodle::details {

void upgrade_init(sqlite_storage& in_data);

// 非版本迁移: 不看 user_version、也不写 user_version, 每次升级都执行一次(启动清理)
void upgrade_clear_orphan_task(sqlite_storage& in_data);

}  // namespace doodle::details
