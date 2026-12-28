#include "reg.h"

#include <doodle_core/metadata/department.h>
#include <doodle_core/metadata/person.h>
#include <doodle_core/metadata/project.h>

#include <doodle_lib/mcp/tool_argument.h>
#include <doodle_lib/mcp/tool_registry.h>
#include <doodle_lib/sqlite_orm/sqlite_database.h>

#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/trim.hpp>

#include <string>

namespace doodle::mcp {
namespace {

using json = nlohmann::json;

class get_current_user_tool final : public mcp_tool_template<get_current_user_tool> {
 public:
  get_current_user_tool()
      : mcp_tool_template("get_current_user", "获取当前用户", "获取当前登录用户的 ID、姓名、角色和所属部门。") {}

  json call_impl(const mcp_user_t& in_user) const;
};

json get_current_user_tool::call_impl(const mcp_user_t& in_user) const {
  using namespace orm;
  const auto& l_person = in_user.person_;
  json l_departments   = json::array();
  if (!l_person.departments_.empty()) {
    for (auto&& [l_id, l_name] : select(get_sqlite_database())
                                     .columns(&department::uuid_id_, &department::name_)
                                     .from<department>()
                                     .where(c(&department::uuid_id_).in(l_person.departments_))
                                     .order_by(&department::name_)
                                     .order_by(&department::uuid_id_)()) {
      l_departments.push_back(json{{"id", l_id}, {"name", l_name}});
    }
  }
  return json{
      {"id", l_person.uuid_id_}, {"name", l_person.get_full_name()}, {"role", l_person.role_},
      {"departments", std::move(l_departments)}
  };
}

struct search_person_arg {
  static constexpr pagination_option k_page{};
  uuid project_id_{};
  std::string query_{};
  page_arg page_{};

  static json input_schema() {
    auto l_properties          = k_page.properties();
    l_properties["project_id"] = uuid_property("项目 UUID，可从 list_projects 获取");
    l_properties["query"]      = {{"type", "string"}, {"minLength", 1}, {"description", "姓名或姓名片段"}};
    return make_input_schema(std::move(l_properties), {"project_id", "query"});
  }

  friend void from_json(const json& in_json, search_person_arg& io_arg) {
    io_arg.project_id_ = require_uuid(in_json, "project_id");
    io_arg.query_      = boost::trim_copy(require_string(in_json, "query"));
    DOODLE_CHICK(!io_arg.query_.empty(), "姓名关键词不能为空");
    io_arg.page_ = k_page.parse(in_json);
  }
};

class search_person_tool final : public mcp_tool_template<search_person_tool> {
 public:
  search_person_tool()
      : mcp_tool_template(
            "search_person", "搜索项目成员", "按姓名分页查找项目成员，返回可用于任务负责人筛选的 ID。外包账号不可用。"
        ) {}

  json call_impl(const mcp_user_t& in_user, const search_person_arg& in_arg) const;
};

json search_person_tool::call_impl(const mcp_user_t& in_user, const search_person_arg& in_arg) const {
  using namespace orm;
  in_user.check_not_outsourcer();
  in_user.check_in_project(in_arg.project_id_);
  auto l_sql = get_sqlite_database();
  DOODLE_CHICK_HTTP(l_sql.uuid_to_id<project>(in_arg.project_id_) != 0, not_found, "未找到对应记录");
  const auto& [l_limit, l_offset] = in_arg.page_;
  const auto l_member_ids = select(l_sql)
                                .columns(&project_person_link::person_id_)
                                .from<project_person_link>()
                                .where(c(&project_person_link::project_id_) == in_arg.project_id_);
  json l_items = json::array();
  std::size_t l_matches{};
  bool l_has_more{false};
  for (auto&& [l_id, l_first, l_last, l_role, l_active] :
       select(l_sql)
           .columns(&person::uuid_id_, &person::first_name_, &person::last_name_, &person::role_, &person::active_)
           .from<person>()
           .where(c(&person::uuid_id_).in(l_member_ids))
           .order_by(&person::first_name_)
           .order_by(&person::last_name_)
           .order_by(&person::uuid_id_)()) {
    const person l_person{.first_name_ = l_first, .last_name_ = l_last};
    const auto l_name = l_person.get_full_name();
    if (!boost::icontains(l_name, in_arg.query_) && !boost::icontains(l_first + l_last, in_arg.query_)) continue;
    if (l_matches++ < l_offset) continue;
    if (l_items.size() == l_limit) {
      l_has_more = true;
      break;
    }
    l_items.push_back(json{{"id", l_id}, {"name", l_name}, {"role", l_role}, {"active", l_active}});
  }
  return json{{"items", std::move(l_items)}, {"offset", l_offset}, {"limit", l_limit}, {"has_more", l_has_more}};
}

}

void register_person_tools(tool_registry& io_registry) {
  io_registry.add<get_current_user_tool>();
  io_registry.add<search_person_tool>();
}

}
