#include "test_reg.h"

#include "sql/test_debug_sql.h"
#include "sql/test_column_name.h"
#include "sql/test_cte.h"
#include "http/test_http_sender.h"
#include "http/test_sse_body.h"
#include "http/test_chunked_body.h"
#include "ai_client/test_seedance2_client_route.h"
#include "ai_client/test_apipy_image_client_route.h"
#include "ai_client/test_kmt_image_client_route.h"
#include "ai_client/test_sand_client_route.h"
#include "ai_client/test_kling_client_route.h"
#include "ai_client/test_pai_client_route.h"
#include "sql/test_sql_shape.h"
#include <doodle_lib/http_method/kitsu.h>

namespace doodle::http {

http_route_ptr create_test_route() {
  auto l_route = std::make_shared<http_route>();
  reg_kitsu_socket_io(*l_route);
  reg_kitsu_urls(*l_route);
  reg_kitsu_local_urls(*l_route);
  l_route->reg_c<debug_sql>();
  l_route->reg_c<test_cte>();
  l_route->reg_c<test_column_name>();
  l_route->reg_c<test_sql_shape>();
  l_route->reg_c<test_http_sender>();
  l_route->reg_c<test_sse_body>();
  l_route->reg_c<test_chunked_body>();
  l_route->reg_c<test_seedance2_client>();
  l_route->reg_c<test_apipy_image_client>();
  l_route->reg_c<test_kmt_image_client>();
  l_route->reg_c<test_sand_client>();
  l_route->reg_c<test_kling_client>();
  l_route->reg_c<test_pai_client>();
  return l_route;
}

}  // namespace doodle::http
