#include <doodle_core/doodle_core_fwd.h>

#include <doodle_lib/sqlite_orm/orm/alias_subquery.h>
#include <doodle_lib/sqlite_orm/orm/column_operations.h>
#include <doodle_lib/sqlite_orm/orm/cte.h>
#include <doodle_lib/sqlite_orm/orm/exception.h>
#include <doodle_lib/sqlite_orm/orm/fwd.h>
#include <doodle_lib/sqlite_orm/orm/select.h>
#include <doodle_lib/sqlite_orm/orm/session.h>

#include "fwd.h"
#include <fmt/base.h>
#include <fmt/format.h>
#include <string>
#include <vector>

namespace doodle::orm {

select_t select_t::from(subquery_alias_info_t subquery_alias_info) {
  impl_->from_table_name_ = std::make_shared<subquery_alias_info_t>(std::move(subquery_alias_info));
  return *this;
}

select_t select_t::from(const std::shared_ptr<cte_info_t>& in_cte) {
  if (!in_cte) throw sqlite_orm_exception{"CTE 不能为空"};
  impl_->from_table_name_ = in_cte;
  return *this;
}

select_t select_t::with(std::vector<std::shared_ptr<cte_info_t>> in_ctes) {
  if (in_ctes.empty()) return *this;
  if (!impl_->ctes_) impl_->ctes_ = std::make_shared<cte_context_t>();
  for (const auto& l_cte : in_ctes) impl_->ctes_->add(l_cte);
  return *this;
}

std::string select_t::to_sql(const session& in_s, const to_sql_ctx& in_ctx) const {
  auto l_ctx = in_ctx;
  l_ctx.ctx_ |= to_sql_ctx::select_sql;  // 强制使用 select_sql 上下文，以确保生成正确的 SQL 片段格式
  if (impl_->ctes_) l_ctx.cte_ = impl_->ctes_;

  std::string l_with_sql{};
  if (l_ctx.cte_ && !l_ctx.cte_->empty()) {
    std::vector<std::string> l_cte_defs{};
    for (const auto& l_cte : l_ctx.cte_->ctes_) l_cte_defs.push_back(l_cte->get_definition_sql(in_s, l_ctx));
    l_with_sql = fmt::format("WITH {} ", fmt::join(l_cte_defs, ", "));
  }

  std::vector<std::string> l_column_names_str{};
  for (const auto& column_name_ptr : impl_->column_names_)
    l_column_names_str.push_back(column_name_ptr->get_qualified_column_name(in_s));

  std::string l_join_sql;
  for (const auto& join : impl_->joins_) {
    l_join_sql += fmt::format(
        " {} {} {}", join.type_, join.join_table_info_->to_sql(in_s, l_ctx),
        join.on_condition_->to_sql(in_s, l_ctx)
    );
  }
  std::string l_group_by_sql{};
  {
    std::vector<std::string> l_group_by_column_names{};
    for (const auto& group_by_column : impl_->group_bys_)
      l_group_by_column_names.push_back(group_by_column->get_qualified_column_name(in_s));
    if (!l_group_by_column_names.empty())
      l_group_by_sql = fmt::format(" GROUP BY {}", fmt::join(l_group_by_column_names, ", "));
  }

  std::string l_order_by_sql{};
  {
    std::vector<std::string> l_order_by_column_names{};
    for (const auto& order_by : impl_->order_bys_) {
      std::string column_name = order_by.column_info_->get_qualified_column_name(in_s);
      if (!order_by.ascending_) column_name += " DESC";
      l_order_by_column_names.push_back(std::move(column_name));
    }
    if (!l_order_by_column_names.empty())
      l_order_by_sql = fmt::format(" ORDER BY {}", fmt::join(l_order_by_column_names, ", "));
  }
  std::string l_limit_sql = impl_->limit_ ? fmt::format(" LIMIT {}", *impl_->limit_) : "";
  l_limit_sql += impl_->offset_ ? fmt::format(" OFFSET {}", *impl_->offset_) : "";

  std::string l_sql = fmt::format(
      "{}SELECT {col} FROM {tab} {join} {where} {group_by} {order_by} {limit}",
      l_with_sql, fmt::arg("col", fmt::join(l_column_names_str, ", ")),
      fmt::arg("tab", impl_->from_table_name_->to_sql(in_s, l_ctx)), fmt::arg("join", l_join_sql),
      fmt::arg("where", impl_->wheres_ ? fmt::format("WHERE {}", impl_->wheres_->to_sql(in_s, l_ctx)) : ""),
      fmt::arg("group_by", l_group_by_sql), fmt::arg("order_by", l_order_by_sql), fmt::arg("limit", l_limit_sql)
  );
  return l_sql;
}

std::string select_t::to_sql_with_column_aliases(
    const session& in_s, const to_sql_ctx& in_ctx,
    const std::function<std::string(const base_column_info_t*)>& in_alias_of
) const {
  auto l_ctx = in_ctx;
  l_ctx.ctx_ |= to_sql_ctx::select_sql;
  if (impl_->ctes_) l_ctx.cte_ = impl_->ctes_;

  std::string l_with_sql{};
  if (l_ctx.cte_ && !l_ctx.cte_->empty()) {
    std::vector<std::string> l_cte_defs{};
    for (const auto& l_cte : l_ctx.cte_->ctes_) l_cte_defs.push_back(l_cte->get_definition_sql(in_s, l_ctx));
    l_with_sql = fmt::format("WITH {} ", fmt::join(l_cte_defs, ", "));
  }

  std::vector<std::string> l_column_names_str{};
  for (const auto& column_name_ptr : impl_->column_names_) {
    auto l_alias = in_alias_of(column_name_ptr.get());
    auto l_name  = column_name_ptr->get_qualified_column_name(in_s);
    if (l_alias.empty()) {
      l_column_names_str.push_back(std::move(l_name));
      continue;
    }
    l_column_names_str.push_back(
        fmt::format("{column} AS {alias}", fmt::arg("column", l_name), fmt::arg("alias", cte_quote_identifier(l_alias)))
    );
  }

  std::string l_join_sql;
  for (const auto& join : impl_->joins_) {
    l_join_sql += fmt::format(
        " {} {} {}", join.type_, join.join_table_info_->to_sql(in_s, l_ctx),
        join.on_condition_->to_sql(in_s, l_ctx)
    );
  }
  std::string l_group_by_sql{};
  {
    std::vector<std::string> l_group_by_column_names{};
    for (const auto& group_by_column : impl_->group_bys_)
      l_group_by_column_names.push_back(group_by_column->get_qualified_column_name(in_s));
    if (!l_group_by_column_names.empty())
      l_group_by_sql = fmt::format(" GROUP BY {}", fmt::join(l_group_by_column_names, ", "));
  }
  std::string l_order_by_sql{};
  {
    std::vector<std::string> l_order_by_column_names{};
    for (const auto& order_by : impl_->order_bys_) {
      std::string column_name = order_by.column_info_->get_qualified_column_name(in_s);
      if (!order_by.ascending_) column_name += " DESC";
      l_order_by_column_names.push_back(std::move(column_name));
    }
    if (!l_order_by_column_names.empty())
      l_order_by_sql = fmt::format(" ORDER BY {}", fmt::join(l_order_by_column_names, ", "));
  }
  std::string l_limit_sql = impl_->limit_ ? fmt::format(" LIMIT {}", *impl_->limit_) : "";
  l_limit_sql += impl_->offset_ ? fmt::format(" OFFSET {}", *impl_->offset_) : "";

  return fmt::format(
      "{}SELECT {col} FROM {tab} {join} {where} {group_by} {order_by} {limit}", l_with_sql,
      fmt::arg("col", fmt::join(l_column_names_str, ", ")),
      fmt::arg("tab", impl_->from_table_name_->to_sql(in_s, l_ctx)), fmt::arg("join", l_join_sql),
      fmt::arg("where", impl_->wheres_ ? fmt::format("WHERE {}", impl_->wheres_->to_sql(in_s, l_ctx)) : ""),
      fmt::arg("group_by", l_group_by_sql), fmt::arg("order_by", l_order_by_sql), fmt::arg("limit", l_limit_sql)
  );
}

void select_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  if (impl_->ctes_)
    for (const auto& l_cte : impl_->ctes_->ctes_) l_cte->collect_bind_variants(bind_variants);
  for (const auto& join : impl_->joins_) join.on_condition_->collect_bind_variants(bind_variants);
  if (impl_->wheres_) impl_->wheres_->collect_bind_variants(bind_variants);

  if (!impl_->from_table_name_) return;
  if (std::dynamic_pointer_cast<cte_info_t>(impl_->from_table_name_)) return;
  impl_->from_table_name_->collect_bind_variants(bind_variants);
}

void select_t::prepare(session& in_s, const to_sql_ctx& ctx) {
  for (const auto& l_column : impl_->column_names_) {
    const auto l_cte_column = dynamic_cast<const cte_column_info_t*>(l_column.get());
    if (!l_cte_column) continue;
    if (impl_->ctes_ && impl_->ctes_->has(l_cte_column->cte_name_)) continue;
    throw sqlite_orm_exception{fmt::format("CTE 列引用了未声明的 CTE: {}", l_cte_column->cte_name_)};
  }
  auto l_sql   = to_sql(in_s, ctx);
  impl_->stmt_ = std::make_shared<sqlite_stmt>();
  impl_->stmt_->prepare_read_only(in_s.get_storage(), in_s.get_read_connection(), l_sql);
  collect_bind_variants(impl_->bind_variants_);
}
void select_t::run() {
  if (!impl_->stmt_) {
    prepare(impl_->s_, to_sql_ctx{.ctx_ = to_sql_ctx::select_sql});
  }
  impl_->stmt_->reset_bind();
  for (const auto& val : impl_->bind_variants_.bind_values_) val.bind(*impl_->stmt_);
}
}  // namespace doodle::orm