#pragma once

#include <doodle_lib/http_method/http_jwt_fun.h>

namespace doodle::http {

DOODLE_HTTP_JWT_FUN(ai_gateway_responses)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/ai-gateway/v1/responses")
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http
