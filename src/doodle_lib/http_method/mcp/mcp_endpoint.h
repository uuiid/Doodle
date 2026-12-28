#pragma once

#include <doodle_lib/core/http/http_function.h>

namespace doodle::http {

DOODLE_HTTP_FUN(mcp_endpoint)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(options)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/ai/mcp")
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http
