#include "ai_client_factory.h"

#include <doodle_core/exception/exception.h>
#include <doodle_core/metadata/ai_studio.h>
#include <doodle_core/metadata/kitsu_ctx_t.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/http_client/apipy_image_client.h>
#include <doodle_lib/http_client/kling_client.h>
#include <doodle_lib/http_client/kmt_image_client.h>
#include <doodle_lib/http_client/pai_client.h>
#include <doodle_lib/http_client/sand_client.h>
#include <doodle_lib/http_client/seedance2_client.h>
#include <doodle_lib/http_client/transfer_station_client.h>
#include <doodle_lib/logger/logger.h>

namespace doodle::http {

namespace sd2 = doodle::seedance2;

std::shared_ptr<ai_client_base> default_ai_client_factory::get_client(
    const sd2::task& in_task, const ai_studio& in_studio
) {
  std::shared_ptr<ai_client_base> l_client{};
  switch (in_task.backend_) {
    case sd2::task_backend::transfer_station:
      l_client = std::make_shared<transfer_station_client>();
      l_client->set_token(in_studio.transfer_station_key_);
      l_client->set_url_sign_secret(get_url_sign_secret());
      break;
    case sd2::task_backend::apipy_image:
      l_client = std::make_shared<apipy_image_client>();
      l_client->set_token(in_studio.apipy_key_);
      break;
    case sd2::task_backend::kmt_image:
      l_client = std::make_shared<kmt_image_client>();
      l_client->set_token(in_studio.kmt_key_);
      break;
    case sd2::task_backend::sand:
      l_client = std::make_shared<sand_client>();
      l_client->set_token(in_studio.sand_key_);
      l_client->set_url_sign_secret(get_url_sign_secret());
      break;
    case sd2::task_backend::kling:
      l_client = std::make_shared<kling_client>();
      l_client->set_token(in_studio.kling_key_);
      l_client->set_url_sign_secret(get_url_sign_secret());
      break;
    case sd2::task_backend::pai:
      l_client = std::make_shared<pai_client>();
      l_client->set_token(in_studio.pai_key_);
      l_client->set_url_sign_secret(get_url_sign_secret());
      break;
    default:
      l_client = std::make_shared<seedance2_client>();
      l_client->set_token(in_studio.seedance2_key_);
      l_client->set_url_sign_secret(get_url_sign_secret());
      break;
  }
  l_client->set_logger(g_logger_ctrl().get_http());
  return l_client;
}

std::string default_ai_client_factory::get_url_sign_secret() const {
  return core_set::get_set().kitsu_ctx_ ? g_kitsu_ctx().secret_ : std::string{};
}

}  // namespace doodle::http
