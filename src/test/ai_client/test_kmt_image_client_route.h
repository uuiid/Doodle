#pragma once

#include <doodle_lib/core/http/http_function.h>

namespace doodle::http {

DOODLE_HTTP_FUN(test_kmt_image_client)
DOODLE_HTTP_FUN_OVERRIDE(get)
DOODLE_HTTP_ROUTE("/api/doodle/test/kmt-image-client")
DOODLE_HTTP_FUN_END()

}  // namespace doodle::http
