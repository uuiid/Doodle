#include <doodle_lib/sqlite_orm/orm/cte.h>

#include <doodle_lib/sqlite_orm/orm/alias.h>
#include <doodle_lib/sqlite_orm/orm/exception.h>
#include <doodle_lib/sqlite_orm/orm/session.h>

#include <algorithm>
#include <fmt/format.h>

namespace doodle::orm {

std::string cte_normalize_identifier(const std::string& in_name) {
  if (in_name.size() >= 2 && in_name.front() == '"' && in_name.back() == '"') return in_name.substr(1, in_name.size() - 2);
  return in_name;
}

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
  auto l_body = subquery_.to_sql_with_column_aliases(
      s, l_ctx, [this, &s](const base_column_info_t* in_column) { return column_alias_of(s, to_sql_ctx{}, in_column); }
  );
  return fmt::format("{} AS ({})", name_, l_body);
}

std::string cte_info_t::column_alias_of(
    const session& s, const to_sql_ctx& ctx, const base_column_info_t* in_column
) const {
  const auto l_ptr     = column_ptr_of(in_column);
  auto l_alias_ctx     = to_sql_ctx{};
  l_alias_ctx.ctx_ |= to_sql_ctx::alias_sql;
  return fmt::format(
      "{}_{}", s.get_table_name(l_ptr.table_type_index_), cte_normalize_identifier(s.get_column_name(l_ptr, l_alias_ctx))
  );
}

table_columns_t cte_info_t::column_ptr_of(const base_column_info_t* in_column) {
  if (const auto* l_cte = dynamic_cast<const cte_column_info_t*>(in_column)) return l_cte->ptr_;
  if (const auto* l_alias = dynamic_cast<const alias_column_info_t*>(in_column)) return l_alias->ptr_;
  if (const auto* l_plain = dynamic_cast<const column_info_t*>(in_column)) return l_plain->ptr_;
  throw sqlite_orm_exception{"CTE 的列不支持生成别名: 只支持表列、别名列与 CTE 列"};
}

void cte_info_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  subquery_.collect_bind_variants(bind_variants);
}

std::string cte_column_info_t::get_column_name(const session& s, const to_sql_ctx& ctx) const {
  if (!aliased_) {
    auto l_ctx = ctx;
    l_ctx.ctx_ |= to_sql_ctx::alias_sql;
    return fmt::format("{}.{}", cte_name_, s.get_column_name(ptr_, l_ctx));
  }
  const auto l_alias =
      column_alias_.empty()
          ? fmt::format(
                "{}_{}", s.get_table_name(ptr_.table_type_index_),
                cte_normalize_identifier(s.get_column_name(ptr_, to_sql_ctx{.ctx_ = to_sql_ctx::alias_sql}))
            )
          : column_alias_;
  return fmt::format("{}.{}", cte_name_, cte_quote_identifier(l_alias));
}

void cte_column_info_t::set_struct_value(const sqlite_stmt& stmt, int columnIndex, const std::any& out_value) const {
  ptr_.set_struct_value(stmt, columnIndex, out_value);
}

}  // namespace doodle::orm
