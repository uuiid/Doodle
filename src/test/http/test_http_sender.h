#pragma once

#include <doodle_lib/core/http/http_function.h>

namespace doodle::http {

DOODLE_HTTP_FUN(test_http_sender)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/doodle/test/http-sender")
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http
