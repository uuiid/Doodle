#pragma once

#include <doodle_lib/http_method/http_jwt_fun.h>

namespace doodle::http {

DOODLE_HTTP_FUN_C(mcp_endpoint, http_jwt_fun)
protected:
void parse_header(const session_data_ptr& in_handle) override;
public:
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_FUN_OVERRIDE(options)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(delete_)
DOODLE_HTTP_ROUTE("/api/ai/mcp")
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http
