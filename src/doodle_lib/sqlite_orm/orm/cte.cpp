#include <doodle_lib/sqlite_orm/orm/cte.h>

#include <doodle_lib/sqlite_orm/orm/exception.h>
#include <doodle_lib/sqlite_orm/orm/session.h>

#include <algorithm>
#include <fmt/format.h>

namespace doodle::orm {

void cte_context_t::add(const std::shared_ptr<cte_info_t>& in_cte) {
  if (!in_cte) throw sqlite_orm_exception{"CTE 不能为空"};
  if (in_cte->name().empty()) throw sqlite_orm_exception{"CTE 名称不能为空"};
  if (std::any_of(ctes_.begin(), ctes_.end(), [&](const auto& in_item) { return in_item == in_cte; })) return;
  if (has(in_cte->name()))
    throw sqlite_orm_exception{fmt::format("CTE 名称重复: {}, 同一条语句里每个 CTE 必须使用不同的名称", in_cte->name())};
  ctes_.push_back(in_cte);
}

bool cte_context_t::has(std::string_view in_name) const {
  return std::any_of(ctes_.begin(), ctes_.end(), [&](const auto& in_item) { return in_item->name() == in_name; });
}

cte_info_t::cte_info_t(std::string in_name, select_t in_subquery)
    : name_(std::move(in_name)), subquery_(std::move(in_subquery)) {}

void cte_info_t::check_name() const {
  if (name_.empty()) throw sqlite_orm_exception{"CTE 名称不能为空"};
}

std::string cte_info_t::to_sql(const session& s, const to_sql_ctx& ctx) const {
  check_name();
  return name_;
}

std::string cte_info_t::get_definition_sql(const session& s, const to_sql_ctx& ctx) const {
  check_name();
  to_sql_ctx l_ctx = ctx;
  l_ctx.ctx_ |= to_sql_ctx::select_sql;
  l_ctx.cte_.reset();
  return fmt::format("{} AS ({})", name_, subquery_.to_sql(s, l_ctx));
}

void cte_info_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  subquery_.collect_bind_variants(bind_variants);
}

std::vector<std::shared_ptr<base_column_info_t>> cte_info_t::get_columns(
    const session& s, const to_sql_ctx& ctx
) const {
  std::vector<std::shared_ptr<base_column_info_t>> l_result{};
  for (const auto& l_column : subquery_.result_columns()) {
    const auto l_cte_column = std::dynamic_pointer_cast<cte_column_info_t>(l_column);
    if (l_cte_column) {
      l_result.push_back(std::make_shared<cte_column_info_t>(l_cte_column->ptr_, l_cte_column->cte_name_));
      continue;
    }
    const auto l_plain = std::dynamic_pointer_cast<column_info_t>(l_column);
    if (!l_plain) throw sqlite_orm_exception{fmt::format("CTE {} 的列无法映射到表列", name_)};
    l_result.push_back(std::make_shared<cte_column_info_t>(l_plain->ptr_, name_));
  }
  return l_result;
}

std::string cte_column_info_t::get_column_name(const session& s, const to_sql_ctx& ctx) const {
  auto l_ctx = ctx;
  l_ctx.ctx_ |= to_sql_ctx::alias_sql;
  return fmt::format("{}.{}", cte_name_, s.get_column_name(ptr_, l_ctx));
}

void cte_column_info_t::set_struct_value(const sqlite_stmt& stmt, int columnIndex, const std::any& out_value) const {
  ptr_.set_struct_value(stmt, columnIndex, out_value);
}

}  // namespace doodle::orm
