#include "test_sand_client_route.h"

#include <doodle_core/exception/exception.h>
#include <doodle_core/metadata/kitsu_ctx_t.h>

#include <doodle_lib/core/core_set.h>
#include <doodle_lib/core/http/json_body.h>
#include <doodle_lib/doodle_lib_fwd.h>

#include "test_sand_client.h"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/use_future.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <filesystem>
#include <fstream>
#include <functional>

namespace doodle::http {

namespace {

class case_result_t {
 public:
  bool pass_{false};
  std::string detail_{};

  friend void to_json(nlohmann::json& j, const case_result_t& p) {
    j = nlohmann::json{{"pass", p.pass_}, {"detail", p.detail_}};
  }
};

case_result_t run_case(const std::function<void()>& in_case) {
  case_result_t l_result{.pass_ = true};
  try {
    in_case();
  } catch (const std::exception& e) {
    l_result.pass_   = false;
    l_result.detail_ = e.what();
  }
  return l_result;
}

template <typename T>
T await_sync(boost::asio::awaitable<T>&& in_awaitable) {
  return boost::asio::co_spawn(g_io_context(), std::move(in_awaitable), boost::asio::use_future).get();
}

void await_sync(boost::asio::awaitable<void>&& in_awaitable) {
  boost::asio::co_spawn(g_io_context(), std::move(in_awaitable), boost::asio::use_future).get();
}

constexpr std::string_view k_generations_target{"/v2/generations"};
constexpr std::string_view k_assets_target{"/v1/assets"};
constexpr std::string_view k_mock_generation_id{"987654321"};
constexpr std::string_view k_mock_video_url{"https://files.example.com/video.mp4?signature=example"};

http_response_t make_response(boost::beast::http::status in_status, nlohmann::json in_body) {
  http_response_t l_res{};
  l_res.result_ = in_status;
  l_res.body_   = std::move(in_body);
  return l_res;
}

http_response_t make_create_accepted() {
  return make_response(
      boost::beast::http::status::accepted, nlohmann::json{{"id", std::string{k_mock_generation_id}}}
  );
}

http_response_t make_generation(std::string_view in_status, bool in_with_output) {
  nlohmann::json l_body{
      {"id", std::string{k_mock_generation_id}},
      {"status", std::string{in_status}},
      {"output", nullptr},
      {"error", nullptr},
      {"createdAt", "2026-11-02T01:55:00.000Z"},
      {"safetyIdentifier", nullptr},
  };
  if (in_with_output)
    l_body["output"] = nlohmann::json{
        {"videoUrl", std::string{k_mock_video_url}},
        {"urlExpiresAt", "2026-11-02T03:00:00.000Z"},
        {"duration", 5},
        {"aspectRatio", "16:9"},
        {"resolution", "1080p"},
        {"seed", 123456789},
        {"width", 1920},
        {"height", 1080},
        {"mediaDuration", 5.04},
    };
  return make_response(boost::beast::http::status::ok, std::move(l_body));
}

http_response_t make_sand_error(boost::beast::http::status in_status, std::string in_code, std::string in_message) {
  return make_response(
      in_status,
      nlohmann::json{{"error", {{"code", std::move(in_code)}, {"message", std::move(in_message)}}}}
  );
}

http_response_t make_file_ok() {
  http_response_t l_res{};
  l_res.result_ = boost::beast::http::status::ok;
  l_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-video.mp4"}};
  return l_res;
}

nlohmann::json make_video_request() {
  return nlohmann::json{
      {"model", "magi-2"},
      {"content", nlohmann::json::array({{{"type", "text"}, {"text", "A slow camera push toward waves."}}})},
      {"duration", 5},
      {"ratio", "16:9"},
      {"resolution", "1080p"},
  };
}

doodle::seedance2::task make_task(
    doodle::seedance2::task_status in_status, doodle::seedance2::task_type in_type, std::string in_task_id = {}
) {
  doodle::seedance2::task l_task{};
  l_task.type_         = in_type;
  l_task.backend_      = doodle::seedance2::task_backend::sand;
  l_task.status_       = in_status;
  l_task.task_id_      = std::move(in_task_id);
  l_task.model_name_   = "magi-2";
  l_task.data_request_ = make_video_request();
  return l_task;
}

test_sand_client_t make_client() {
  test_sand_client_t l_client{};
  l_client.set_token("mock-token");
  return l_client;
}

}  // namespace

DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(test_sand_client, get) {
  nlohmann::json l_result = nlohmann::json::object();

  l_result["submit_accepted"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_create_accepted()}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "202 提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.task_id_ == k_mock_generation_id, "generation id 不匹配: {}", l_res.task_id_);
  });

  l_result["submit_request_body"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_create_accepted()}
    );
    await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(!l_client.main_sender()->received().empty(), "提交未发出请求");
    const auto& l_body = std::get<nlohmann::json>(l_client.main_sender()->received().front().body_);
    DOODLE_CHICK(l_body.value("model", std::string{}) == "magi-2", "model 不匹配");
    DOODLE_CHICK(l_body.contains("parts") && l_body.at("parts").is_array(), "请求体缺少 parts 数组");
    DOODLE_CHICK(l_body.value("duration", 0) == 5, "duration 不匹配: {}", l_body.value("duration", 0));
    DOODLE_CHICK(l_body.value("aspectRatio", std::string{}) == "16:9", "aspectRatio 不匹配");
  });

  l_result["submit_target"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_create_accepted()}
    );
    await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(
        l_client.main_sender()->received().front().target_ == k_generations_target, "提交路径不是 /v2/generations"
    );
  });

  l_result["submit_400_invalid_parameter"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::bad_request, "invalid_parameter", "parts[1].role")}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "400 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(!l_res.need_retry_, "400 时不应标记 need_retry");
  });

  l_result["submit_429_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::too_many_requests, "rate_limited", "too many")}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(l_res.need_retry_, "429 时应标记 need_retry");
  });

  l_result["submit_503_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::service_unavailable, "unavailable", "busy")}
    );
    auto l_res = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(l_res.need_retry_, "503 时应标记 need_retry");
  });

  l_result["submit_picture_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::picture)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "图片任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "图片任务不应发出网络请求");
  });

  l_result["submit_inference_rejected"] = run_case([&] {
    auto l_client = make_client();
    auto l_res    = await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::inference)
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "推理任务应被拒绝: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_client.main_sender()->received().empty(), "推理任务不应发出网络请求");
  });

  l_result["query_queued"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target}, {make_generation("queued", false)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::running, "queued 应映射为 running: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_processing"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target}, {make_generation("processing", false)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::running, "processing 应映射为 running: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_succeeded"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target}, {make_generation("succeeded", true)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::succeeded, "succeeded 应映射为 succeeded: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.result_files_.size() == 1, "succeeded 未取到视频 url");
    DOODLE_CHICK(l_res.result_files_.front() == k_mock_video_url, "视频 url 不匹配: {}", l_res.result_files_.front());
  });

  l_result["query_failed"] = run_case([&] {
    auto l_client = make_client();
    auto l_body    = make_response(
        boost::beast::http::status::ok,
        nlohmann::json{
               {"id", std::string{k_mock_generation_id}},
               {"status", "failed"},
               {"output", nullptr},
               {"error", {{"code", "moderation_blocked"}, {"message", "blocked"}}},
               {"createdAt", "2026-11-02T01:55:00.000Z"},
               {"safetyIdentifier", nullptr},
        }
    );
    l_client.main_sender()->add_rule(boost::beast::http::verb::get, std::string{k_generations_target}, {l_body});
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "failed 应映射为 failed: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_canceled"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target}, {make_generation("canceled", false)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::cancelled, "canceled 应映射为 cancelled: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_null_error"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target}, {make_generation("succeeded", true)}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::succeeded, "error 为 null 时不应影响状态: {}",
        static_cast<int>(l_res.status_)
    );
  });

  l_result["query_target_contains_id"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target}, {make_generation("queued", false)}
    );
    await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    const auto& l_target = l_client.main_sender()->received().front().target_;
    DOODLE_CHICK(
        l_target == std::string{k_generations_target} + "/" + std::string{k_mock_generation_id},
        "查询路径不匹配: {}", l_target
    );
  });

  l_result["query_429_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::too_many_requests, "rate_limited", "too many")}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::failed, "429 时状态不是 failed: {}",
        static_cast<int>(l_res.status_)
    );
    DOODLE_CHICK(l_res.need_retry_, "429 时应标记 need_retry");
  });

  l_result["query_500_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::internal_server_error, "internal_error", "偶发 500")}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(l_res.need_retry_, "500 时应标记 need_retry");
  });

  l_result["query_502_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::bad_gateway, "bad_gateway", "持续 502")}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(l_res.need_retry_, "502 时应标记 need_retry");
  });

  l_result["query_504_retryable"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::gateway_timeout, "gateway_timeout", "504 超时")}
    );
    auto l_res = await_sync(l_client.query_task(
        make_task(
            doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
            std::string{k_mock_generation_id}
        )
    ));
    DOODLE_CHICK(l_res.need_retry_, "504 时应标记 need_retry");
  });

  l_result["query_404_throws"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::get, std::string{k_generations_target},
        {make_sand_error(boost::beast::http::status::not_found, "generation_not_found", "missing")}
    );
    bool l_threw = false;
    try {
      await_sync(l_client.query_task(
          make_task(
              doodle::seedance2::task_status::queued, doodle::seedance2::task_type::video,
              std::string{k_mock_generation_id}
          )
      ));
    } catch (const std::exception&) {
      l_threw = true;
    }
    DOODLE_CHICK(l_threw, "404 时应抛异常");
  });

  l_result["cancel_throws"] = run_case([&] {
    auto l_client = make_client();
    bool l_threw   = false;
    try {
      await_sync(l_client.cancel_task(std::string{k_mock_generation_id}));
    } catch (const std::exception&) {
      l_threw = true;
    }
    DOODLE_CHICK(l_threw, "cancel_task 未实现, 应抛异常");
  });

  l_result["download_result"] = run_case([&] {
    auto l_client = make_client();
    l_client.download_sender()->add_rule(boost::beast::http::verb::get, "/", {make_file_ok()});
    ai_client_base::run_task_result_t l_data{};
    l_data.result_files_.push_back(std::string{k_mock_video_url});
    await_sync(l_client.download_result(l_data));
    DOODLE_CHICK(l_data.result_file_paths_.size() == 1, "下载未记录文件路径");
    DOODLE_CHICK(!l_client.download_sender()->received().empty(), "下载未经过 download sender");
  });

  l_result["submit_reference_image_uploads_asset"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_assets_target},
        {make_response(boost::beast::http::status::ok, nlohmann::json{{"id", 123456789}})}
    );
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_create_accepted()}
    );

    const auto l_picture_id = core_set::get_set().get_uuid();
    auto l_picture_path     = g_kitsu_ctx().get_sd2_pictures_file(l_picture_id, ".png");
    std::error_code l_ec;
    FSys::create_directories(l_picture_path.parent_path(), l_ec);
    DOODLE_CHICK(!l_ec, "创建测试素材目录失败: {}", l_ec.message());
    {
      std::ofstream l_out{l_picture_path, std::ios::binary | std::ios::trunc};
      const std::string l_bytes{"mock-png-bytes"};
      l_out.write(l_bytes.data(), static_cast<std::streamsize>(l_bytes.size()));
      DOODLE_CHICK(l_out.good(), "写入测试素材失败: {}", l_picture_path.generic_string());
    }
    const auto l_picture_url =
        fmt::format("/api/seedance2/pictures/{}.png", boost::uuids::to_string(l_picture_id));

    auto l_request = make_video_request();
    l_request["content"] = nlohmann::json::array(
        {{{"type", "text"}, {"text", "mock"}},
         {{"type", "image_url"}, {"image_url", {{"url", l_picture_url}}}}}
    );
    auto l_task          = make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video);
    l_task.data_request_ = std::move(l_request);

    auto l_res = await_sync(l_client.submit_task(l_task));
    DOODLE_CHICK(
        l_res.status_ == doodle::seedance2::task_status::queued, "带参考图提交后状态不是 queued: {}",
        static_cast<int>(l_res.status_)
    );

    DOODLE_CHICK(l_client.ip_sender()->received().empty(), "上传素材时不应请求公网 IP");
    const auto& l_received = l_client.main_sender()->received();
    DOODLE_CHICK(l_received.size() == 2, "上传加创建应发出 2 个请求, 实际 {}", l_received.size());
    DOODLE_CHICK(l_received.front().target_ == k_assets_target, "第一个请求应上传素材: {}", l_received.front().target_);
    DOODLE_CHICK(
        std::holds_alternative<http_file_body_t>(l_received.front().body_), "上传请求体应为 multipart 临时文件"
    );
    const auto& l_body = std::get<nlohmann::json>(l_received.back().body_);
    bool l_found_asset = false;
    for (const auto& l_part : l_body.at("parts")) {
      if (!l_part.contains("image")) continue;
      const auto& l_image = l_part.at("image");
      DOODLE_CHICK(!l_image.contains("url"), "生成请求不应再包含素材 url");
      DOODLE_CHICK(l_image.value("assetId", std::string{}) == "123456789", "参考图 assetId 不匹配");
      l_found_asset = true;
    }
    DOODLE_CHICK(l_found_asset, "请求体里没有 reference_image part");
    FSys::remove(l_picture_path, l_ec);
  });

  l_result["submit_without_image_skips_ip"] = run_case([&] {
    auto l_client = make_client();
    l_client.main_sender()->add_rule(
        boost::beast::http::verb::post, std::string{k_generations_target}, {make_create_accepted()}
    );
    await_sync(l_client.submit_task(
        make_task(doodle::seedance2::task_status::preparing, doodle::seedance2::task_type::video)
    ));
    DOODLE_CHICK(l_client.ip_sender()->received().empty(), "无参考图时不应请求 IP");
  });

  co_return std::make_unique<http_body_json_t>(std::move(l_result));
}

}  // namespace doodle::http
