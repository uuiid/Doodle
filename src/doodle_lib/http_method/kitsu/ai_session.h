#pragma once

#include <doodle_lib/core/http/http_route.h>
#include <doodle_lib/doodle_lib_fwd.h>
#include <doodle_lib/http_method/http_jwt_fun.h>

#include <core/http/http_function.h>

namespace doodle::http {

DOODLE_HTTP_JWT_FUN(ai_entity_session_route)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/ai/entity/{id_}/session", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()

DOODLE_HTTP_JWT_FUN(ai_session_inference_route)
DOODLE_HTTP_FUN_OVERRIDE(post)
DOODLE_HTTP_ROUTE("/api/ai/session/{id_}", id_)
uuid id_{};
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http
