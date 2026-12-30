//
// Created by TD on 24-12-26.
//
#pragma once
#include <doodle_core/doodle_core_fwd.h>
#include <doodle_core/lib_warp/json_warp.h>
#include <doodle_core/metadata/base.h>

#include <magic_enum/magic_enum_all.hpp>

namespace doodle {
enum class person_role_type {
  user,        // 组员
  admin,       // 超级管理员
  supervisor,  // 项目人
  manager,     // 组长
  outsource,   // 外包
  producer,    // 制片
  client,
  vendor,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    person_role_type, {{person_role_type::user, "user"},
                       {person_role_type::admin, "admin"},
                       {person_role_type::supervisor, "supervisor"},
                       {person_role_type::manager, "manager"},
                       {person_role_type::client, "client"},
                       {person_role_type::outsource, "outsource"},
                       {person_role_type::producer, "producer"},
                       {person_role_type::vendor, "vendor"}}
)

enum class two_factor_authentication_types {
  totp,
  email_otp,
  fido,
};

struct person_department_link {
  std::int64_t id_;
  uuid person_id_;
  uuid department_id_;
};

struct DOODLE_CORE_API person {
  DOODLE_BASE_FIELDS();

  std::string first_name_;
  std::string last_name_;
  std::string email_;
  std::string phone_;
  std::string contract_type_;

  bool active_;
  bool archived_;
  std::optional<chrono::system_zoned_time> last_presence_;

  std::string password_;
  std::string desktop_login_;
  std::int32_t login_failed_attemps_;
  std::optional<chrono::system_zoned_time> last_login_failed_;
  bool totp_enabled_;
  std::string totp_secret_;
  bool email_otp_enabled_;
  std::string email_otp_secret_;
  bool fido_enabled_;
  std::string fido_credentials_;
  std::string otp_recovery_codes_;
  std::optional<two_factor_authentication_types> preferred_two_factor_authentication_;

  std::optional<std::int32_t> shotgun_id_;
  std::string timezone_;
  std::string locale_;
  std::string data_;
  person_role_type role_;
  bool has_avatar_;

  bool notifications_enabled_;
  bool notifications_slack_enabled_;
  std::string notifications_slack_userid_;
  bool notifications_mattermost_enabled_;
  std::string notifications_mattermost_userid_;
  bool notifications_discord_enabled_;
  std::string notifications_discord_userid_;

  bool is_bot_;
  std::optional<std::string> jti_;
  std::optional<chrono::system_zoned_time> expiration_date_;

  std::vector<uuid> departments_;
  uuid studio_id_;

  bool is_generated_from_ldap_;
  std::optional<std::string> ldap_uid_;

  // 自定义属性
  // 钉钉id
  std::string dingding_id_;
  std::int64_t remaining_completion_tokens_{doodle_config::g_max_completion_tokens};  // 当周任务消耗的最大token数量
  std::int64_t remaining_inference_tokens_{doodle_config::g_max_completion_tokens};
  uuid ai_studio_id_;                                                                 // 关联的AI Studio ID

  constexpr static auto put_property_list() {
    return std::tuple{
        std::pair{"first_name", &person::first_name_},                                                    //
        std::pair{"last_name", &person::last_name_},                                                      //
        std::pair{"email", &person::email_},                                                              //
        std::pair{"phone", &person::phone_},                                                              //
        std::pair{"contract_type", &person::contract_type_},                                              //
        std::pair{"active", &person::active_},                                                            //
        std::pair{"archived", &person::archived_},                                                        //
        std::pair{"last_presence", &person::last_presence_},                                              //
        std::pair{"desktop_login", &person::desktop_login_},                                              //
        std::pair{"login_failed_attemps", &person::login_failed_attemps_},                                //
        std::pair{"last_login_failed", &person::last_login_failed_},                                      //
        std::pair{"totp_enabled", &person::totp_enabled_},                                                //
        std::pair{"totp_secret", &person::totp_secret_},                                                  //
        std::pair{"email_otp_enabled", &person::email_otp_enabled_},                                      //
        std::pair{"email_otp_secret", &person::email_otp_secret_},                                        //
        std::pair{"fido_enabled", &person::fido_enabled_},                                                //
        std::pair{"fido_credentials", &person::fido_credentials_},                                        //
        std::pair{"otp_recovery_codes", &person::otp_recovery_codes_},                                    //
        std::pair{"preferred_two_factor_authentication", &person::preferred_two_factor_authentication_},  //
        std::pair{"shotgun_id", &person::shotgun_id_},                                                    //
        std::pair{"timezone", &person::timezone_},                                                        //
        std::pair{"locale", &person::locale_},                                                            //
        std::pair{"data", &person::data_},                                                                //
        std::pair{"role", &person::role_},                                                                //
        std::pair{"has_avatar", &person::has_avatar_},                                                    //
        std::pair{"notifications_enabled", &person::notifications_enabled_},                              //
        std::pair{"notifications_slack_enabled", &person::notifications_slack_enabled_},                  //
        std::pair{"notifications_slack_userid", &person::notifications_slack_userid_},                    //
        std::pair{"notifications_mattermost_enabled", &person::notifications_mattermost_enabled_},        //
        std::pair{"notifications_mattermost_userid", &person::notifications_mattermost_userid_},          //
        std::pair{"notifications_discord_enabled", &person::notifications_discord_enabled_},              //
        std::pair{"notifications_discord_userid", &person::notifications_discord_userid_},                //
        std::pair{"is_bot", &person::is_bot_},                                                            //
        std::pair{"expiration_date", &person::expiration_date_},                                          //
        std::pair{"studio_id", &person::studio_id_},                                                      //
        std::pair{"is_generated_from_ldap", &person::is_generated_from_ldap_},                            //
        std::pair{"ldap_uid", &person::ldap_uid_},                                                        //
        std::pair{"ai_studio_id", &person::ai_studio_id_}                                                 //
        // departments_ 经由 person_department_link 表单独维护, 不在此列
        // remaining_completion_tokens_ 不允许通过接口修改
    };
  }

  std::string get_full_name() const {
    return !first_name_.empty() && !last_name_.empty() ? first_name_ + ' ' + last_name_ : first_name_ + last_name_;
  };

  /// 控制 departments_ 是否写入json 中
  // bool write_departments_{true};

  // from json
  friend void from_json(const nlohmann::json& j, person& p) {
    if (j.contains("first_name")) j.at("first_name").get_to(p.first_name_);
    if (j.contains("last_name")) j.at("last_name").get_to(p.last_name_);
    if (j.contains("email")) j.at("email").get_to(p.email_);
    if (j.contains("phone")) j.at("phone").get_to(p.phone_);
    if (j.contains("contract_type")) j.at("contract_type").get_to(p.contract_type_);
    if (j.contains("active")) j.at("active").get_to(p.active_);
    if (j.contains("archived")) j.at("archived").get_to(p.archived_);
    if (j.contains("last_presence")) j.at("last_presence").get_to(p.last_presence_);
    if (j.contains("desktop_login")) j.at("desktop_login").get_to(p.desktop_login_);
    if (j.contains("login_failed_attemps")) j.at("login_failed_attemps").get_to(p.login_failed_attemps_);
    if (j.contains("last_login_failed")) j.at("last_login_failed").get_to(p.last_login_failed_);
    if (j.contains("totp_enabled")) j.at("totp_enabled").get_to(p.totp_enabled_);
    if (j.contains("totp_secret")) j.at("totp_secret").get_to(p.totp_secret_);
    if (j.contains("email_otp_enabled")) j.at("email_otp_enabled").get_to(p.email_otp_enabled_);
    if (j.contains("email_otp_secret")) j.at("email_otp_secret").get_to(p.email_otp_secret_);
    if (j.contains("fido_enabled")) j.at("fido_enabled").get_to(p.fido_enabled_);
    if (j.contains("fido_credentials")) j.at("fido_credentials").get_to(p.fido_credentials_);
    if (j.contains("otp_recovery_codes")) j.at("otp_recovery_codes").get_to(p.otp_recovery_codes_);
    if (j.contains("preferred_two_factor_authentication"))
      j.at("preferred_two_factor_authentication").get_to(p.preferred_two_factor_authentication_);
    if (j.contains("shotgun_id")) j.at("shotgun_id").get_to(p.shotgun_id_);
    if (j.contains("timezone")) j.at("timezone").get_to(p.timezone_);
    if (j.contains("locale")) j.at("locale").get_to(p.locale_);
    if (j.contains("data")) j.at("data").get_to(p.data_);
    if (j.contains("role")) j.at("role").get_to(p.role_);
    if (j.contains("has_avatar")) j.at("has_avatar").get_to(p.has_avatar_);
    if (j.contains("notifications_enabled")) j.at("notifications_enabled").get_to(p.notifications_enabled_);
    if (j.contains("notifications_slack_enabled"))
      j.at("notifications_slack_enabled").get_to(p.notifications_slack_enabled_);
    if (j.contains("notifications_slack_userid"))
      j.at("notifications_slack_userid").get_to(p.notifications_slack_userid_);
    if (j.contains("notifications_mattermost_enabled"))
      j.at("notifications_mattermost_enabled").get_to(p.notifications_mattermost_enabled_);
    if (j.contains("notifications_mattermost_userid"))
      j.at("notifications_mattermost_userid").get_to(p.notifications_mattermost_userid_);
    if (j.contains("notifications_discord_enabled"))
      j.at("notifications_discord_enabled").get_to(p.notifications_discord_enabled_);
    if (j.contains("notifications_discord_userid"))
      j.at("notifications_discord_userid").get_to(p.notifications_discord_userid_);
    if (j.contains("is_bot")) j.at("is_bot").get_to(p.is_bot_);
    if (j.contains("expiration_date")) j.at("expiration_date").get_to(p.expiration_date_);
    if (j.contains("is_generated_from_ldap")) j.at("is_generated_from_ldap").get_to(p.is_generated_from_ldap_);
    if (j.contains("ldap_uid")) j.at("ldap_uid").get_to(p.ldap_uid_);
    if (j.contains("departments")) j.at("departments").get_to(p.departments_);
    if (j.contains("studio_id")) j.at("studio_id").get_to(p.studio_id_);
    if (j.contains("remaining_completion_tokens"))
      j.at("remaining_completion_tokens").get_to(p.remaining_completion_tokens_);
    if (j.contains("remaining_inference_tokens"))
      j.at("remaining_inference_tokens").get_to(p.remaining_inference_tokens_);
    if (j.contains("ai_studio_id")) j.at("ai_studio_id").get_to(p.ai_studio_id_);
  }
  // from json
  friend void to_json(nlohmann::json& j, const person& p) {
    j["first_name"]                          = p.first_name_;
    j["last_name"]                           = p.last_name_;
    j["email"]                               = p.email_;
    j["phone"]                               = p.phone_;
    j["contract_type"]                       = p.contract_type_;
    j["active"]                              = p.active_;
    j["archived"]                            = p.archived_;
    j["last_presence"]                       = p.last_presence_;
    j["desktop_login"]                       = p.desktop_login_;
    j["login_failed_attemps"]                = p.login_failed_attemps_;
    j["last_login_failed"]                   = p.last_login_failed_;
    j["totp_enabled"]                        = p.totp_enabled_;
    j["email_otp_enabled"]                   = p.email_otp_enabled_;
    j["fido_enabled"]                        = p.fido_enabled_;
    j["preferred_two_factor_authentication"] = p.preferred_two_factor_authentication_;
    j["shotgun_id"]                          = p.shotgun_id_;
    j["timezone"]                            = p.timezone_;
    j["locale"]                              = p.locale_;
    j["data"]                                = p.data_;
    j["role"]                                = p.role_;
    j["has_avatar"]                          = p.has_avatar_;
    j["notifications_enabled"]               = p.notifications_enabled_;
    j["notifications_slack_enabled"]         = p.notifications_slack_enabled_;
    j["notifications_slack_userid"]          = p.notifications_slack_userid_;
    j["notifications_mattermost_enabled"]    = p.notifications_mattermost_enabled_;
    j["notifications_mattermost_userid"]     = p.notifications_mattermost_userid_;
    j["notifications_discord_enabled"]       = p.notifications_discord_enabled_;
    j["notifications_discord_userid"]        = p.notifications_discord_userid_;
    j["is_bot"]                              = p.is_bot_;
    j["expiration_date"]                     = p.expiration_date_;
    j["studio_id"]                           = p.studio_id_;
    j["is_generated_from_ldap"]              = p.is_generated_from_ldap_;
    j["ldap_uid"]                            = p.ldap_uid_;
    j["departments"]                         = p.departments_;
    j["fido_devices"]                        = nlohmann::json::array();
    j["full_name"]                           = p.first_name_ + " " + p.last_name_;
    j["id"]                                  = p.uuid_id_;
    j["remaining_completion_tokens"]         = p.remaining_completion_tokens_;
    j["remaining_inference_tokens"]          = p.remaining_inference_tokens_;
    j["ai_studio_id"]                        = p.ai_studio_id_;
  }
};
}  // namespace doodle
