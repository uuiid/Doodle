#pragma once

#include <doodle_core/metadata/seedance2/task.h>

#include <doodle_lib/doodle_lib_fwd.h>

#include <memory>
#include <string>

namespace doodle {
struct ai_studio;
}

namespace doodle::http {

class ai_client_base;

class DOODLELIB_API ai_client_factory : public boost::noncopyable {
 public:
  virtual ~ai_client_factory() = default;

  virtual std::shared_ptr<ai_client_base> get_client(
      const doodle::seedance2::task& in_task, const ai_studio& in_studio
  )                                                                  = 0;
  virtual std::string get_url_sign_secret() const                      = 0;
};

class DOODLELIB_API default_ai_client_factory final : public ai_client_factory {
 public:
  std::shared_ptr<ai_client_base> get_client(
      const doodle::seedance2::task& in_task, const ai_studio& in_studio
  ) override;
  std::string get_url_sign_secret() const override;
};

}  // namespace doodle::http
