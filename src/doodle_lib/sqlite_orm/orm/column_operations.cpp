#include "column_operations.h"

#include <doodle_lib/sqlite_orm/orm/bind_value.h>
#include <doodle_lib/sqlite_orm/orm/bind_value_impl.h>
#include <doodle_lib/sqlite_orm/orm/cte.h>
#include <doodle_lib/sqlite_orm/orm/storage_impl.h>
#include <doodle_lib/sqlite_orm/orm/session.h>

#include "sqlite_orm/orm/bind_value.h"
#include "sqlite_orm/orm/session.h"
#include <fmt/format.h>
#include <vector>

namespace doodle::orm {

namespace {

std::string column_of(const session& in_s, const base_column_info_t* in_column, const to_sql_ctx& in_ctx) {
  if ((in_ctx.ctx_ & to_sql_ctx::update_sql || in_ctx.ctx_ & to_sql_ctx::insert_sql) &&
      !(in_ctx.ctx_ & to_sql_ctx::where_sql))
    return in_column->get_column_name(in_s);
  return in_column->get_qualified_column_name(in_s);
}

}  // namespace

// operator_compare_t
operator_compare_t::operator_compare_t() : data_impl_ptr_(std::make_shared<data_impl>()) {}

std::string operator_compare_t::to_sql(const session& s, const to_sql_ctx& ctx) const {
  auto l_ctx = ctx;
  l_ctx.ctx_ |= to_sql_ctx::where_sql;  // 强制使用 where_sql 上下文，以确保生成正确的 SQL 片段格式
  return fmt::format(
      "({} {} {})", data_impl_ptr_->left_->to_sql(s, l_ctx), data_impl_ptr_->op_,
      data_impl_ptr_->right_->to_sql(s, l_ctx)
  );
}

void operator_compare_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  data_impl_ptr_->left_->collect_bind_variants(bind_variants);
  data_impl_ptr_->right_->collect_bind_variants(bind_variants);
}

// std::string operator_compare_t::get_column_name(const session& /*s*/, const to_sql_ctx& ctx) const {
//   // 直接抛出异常，因为 operator_compare_t 不代表一个具体的列，无法生成列名
//   throw std::runtime_error("operator_compare_t does not represent a specific column and cannot generate a column
//   name");
// }

operator_compare_t operator_compare_t::operator&&(operator_compare_t&& other) const {
  operator_compare_t compare{};
  auto l_self_ptr                = std::make_shared<operator_compare_t>(std::move(*this));
  auto l_other_ptr               = std::make_shared<operator_compare_t>(other);
  compare.data_impl_ptr_->op_    = compare_operator::and_;
  compare.data_impl_ptr_->left_  = l_self_ptr;
  compare.data_impl_ptr_->right_ = l_other_ptr;
  return compare;
}

operator_compare_t operator_compare_t::operator||(operator_compare_t&& other) const {
  operator_compare_t compare{};
  auto l_self_ptr                = std::make_shared<operator_compare_t>(std::move(*this));
  auto l_other_ptr               = std::make_shared<operator_compare_t>(other);
  compare.data_impl_ptr_->op_    = compare_operator::or_;
  compare.data_impl_ptr_->left_  = l_self_ptr;
  compare.data_impl_ptr_->right_ = l_other_ptr;
  return compare;
}

// column_operations::to_str_value_t
column_operations::to_str_value_t::to_str_value_t(std::string fmt_str) : fmt_str_(std::move(fmt_str)) {}

std::string column_operations::to_str_value_t::to_str(
    column_info_ptr& in_ptr, const session& s, const to_sql_ctx& ctx
) const {
  auto l_column_name = column_of(s, in_ptr.get(), ctx);
  return fmt::vformat(fmt_str_, fmt::make_format_args(l_column_name));
}

void column_operations::to_str_value_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  if (value_variant_) bind_variants.bind_values_.push_back(value_variant_);
}

// column_operations::to_str_value_list_t
column_operations::to_str_value_list_t::to_str_value_list_t(std::string fmt_str) : fmt_str_(std::move(fmt_str)) {}

std::string column_operations::to_str_value_list_t::to_str(
    column_info_ptr& in_ptr, const session& s, const to_sql_ctx& ctx
) const {
  auto l_column_name = column_of(s, in_ptr.get(), ctx);
  return fmt::vformat(fmt_str_, fmt::make_format_args(l_column_name));
}

void column_operations::to_str_value_list_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  bind_variants.bind_values_.insert(bind_variants.bind_values_.end(), value_variants_.begin(), value_variants_.end());
}

// column_operations::to_str_subquery_t
column_operations::to_str_subquery_t::to_str_subquery_t(std::shared_ptr<select_t> subquery_ptr)
    : subquery_ptr_(std::move(subquery_ptr)) {}

std::string column_operations::to_str_subquery_t::to_str(
    column_info_ptr& in_ptr, const session& s, const to_sql_ctx& ctx
) const {
  auto l_column_name = column_of(s, in_ptr.get(), ctx);
  if (is_not_in_) {
    return fmt::format("{} NOT IN ({})", l_column_name, subquery_ptr_->to_sql(s, ctx));
  } else {
    return fmt::format("{} IN ({})", l_column_name, subquery_ptr_->to_sql(s, ctx));
  }
}

void column_operations::to_str_subquery_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  if (subquery_ptr_) subquery_ptr_->collect_bind_variants(bind_variants);
}

// column_operations::to_str_compare_t
column_operations::to_str_compare_t::to_str_compare_t(std::string fmt_str, column_info_ptr other_column_ptr)
    : fmt_str_(std::move(fmt_str)), other_column_ptr_(std::move(other_column_ptr)) {}

std::string column_operations::to_str_compare_t::to_str(
    column_info_ptr& in_ptr, const session& s, const to_sql_ctx& ctx
) const {
  auto l_column_name       = column_of(s, in_ptr.get(), ctx);
  auto l_other_column_name = column_of(s, other_column_ptr_.get(), ctx);
  return fmt::vformat(fmt_str_, fmt::make_format_args(l_column_name, l_other_column_name));
}

void column_operations::to_str_compare_t::collect_bind_variants(bind_value_collector_t& in_bind_variants) const {
  in_bind_variants.bind_values_.push_back(bind_value_t{other_column_ptr_});
}

std::string column_operations::column_to_str::to_str(
    column_info_ptr& in_ptr, const session& s, const to_sql_ctx& ctx
) const {
  auto l_column_name = column_of(s, in_ptr.get(), ctx);
  return l_column_name;
}

column_operations::column_operations(const table_columns_t& in_column) : data_impl_ptr_(std::make_shared<data_impl>()) {
  data_impl_ptr_->ptr_shared_ = std::make_shared<column_info_t>(in_column);
  data_impl_ptr_->to_str_ptr_ = std::make_shared<column_to_str>();
};
column_operations::column_operations(const alias_column_info_t& in_column)
    : data_impl_ptr_(std::make_shared<data_impl>()) {
  data_impl_ptr_->ptr_shared_ = std::make_shared<alias_column_info_t>(in_column);
  data_impl_ptr_->to_str_ptr_ = std::make_shared<column_to_str>();
}
column_operations::column_operations(const cte_column_info_t& in_column)
    : data_impl_ptr_(std::make_shared<data_impl>()) {
  data_impl_ptr_->ptr_shared_ = std::make_shared<cte_column_info_t>(in_column);
  data_impl_ptr_->to_str_ptr_ = std::make_shared<column_to_str>();
}
column_operations::column_operations(any_column_info_t in_any_column) : data_impl_ptr_(std::make_shared<data_impl>()) {
  data_impl_ptr_->ptr_shared_ = std::make_shared<any_column_info_t>(std::move(in_any_column));
  data_impl_ptr_->to_str_ptr_ = std::make_shared<column_to_str>();
}
column_operations::column_operations(rowid_column_info_t in_rowid_column)
    : data_impl_ptr_(std::make_shared<data_impl>()) {
  data_impl_ptr_->ptr_shared_ = std::make_shared<rowid_column_info_t>(std::move(in_rowid_column));
  data_impl_ptr_->to_str_ptr_ = std::make_shared<column_to_str>();
}
column_operations::column_operations(rank_info_t in_rank_column)
    : data_impl_ptr_(std::make_shared<data_impl>()) {
  data_impl_ptr_->ptr_shared_ = std::make_shared<rank_info_t>(std::move(in_rank_column));
  data_impl_ptr_->to_str_ptr_ = std::make_shared<column_to_str>();
}
std::string column_operations::to_str_expr_t::to_str(
    column_info_ptr& in_ptr, const session& s, const to_sql_ctx& ctx
) const {
  auto l_column_name = column_of(s, in_ptr.get(), ctx);
  auto l_left_str    = left_->to_sql(s, ctx);
  return fmt::vformat(fmt_str_, fmt::make_format_args(l_column_name, l_left_str));
}

void column_operations::to_str_expr_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  left_->collect_bind_variants(bind_variants);
}

std::string column_operations::to_str_unary_t::to_str(
    column_info_ptr& /*in_ptr*/, const session& s, const to_sql_ctx& ctx
) const {
  auto l_operand_str = operand_->to_sql(s, ctx);
  return fmt::vformat(fmt_str_, fmt::make_format_args(l_operand_str));
}

void column_operations::to_str_unary_t::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  operand_->collect_bind_variants(bind_variants);
}

// column_operations public methods
column_info_ptr column_operations::get_column_info_ptr() const { return data_impl_ptr_->ptr_shared_; }

void column_operations::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  data_impl_ptr_->to_str_ptr_->collect_bind_variants(bind_variants);
}

std::string column_operations::to_sql(const session& s, const to_sql_ctx& ctx) const {
  auto l_ctx = ctx;
  if (!data_impl_ptr_->is_set_operation_) {
    l_ctx.ctx_ |= to_sql_ctx::where_sql;  // 强制使用 where_sql 上下文，以确保生成正确的 SQL 片段格式
  }
  return data_impl_ptr_->to_str_ptr_->to_str(data_impl_ptr_->ptr_shared_, s, l_ctx);
}

// std::string column_operations::get_column_name(const session& s, const to_sql_ctx& ctx) const {
//   return data_impl_ptr_->ptr_shared_->get_column_name(s, ctx);
// }

column_operations column_operations::operator=(bind_value_t&& value) const {
  auto l_ptr                        = std::make_shared<to_str_value_t>("{} = ?");
  l_ptr->value_variant_             = std::move(value);
  data_impl_ptr_->to_str_ptr_       = l_ptr;
  data_impl_ptr_->is_set_operation_ = true;  // 标记为 SET 操作
  return *this;
}

column_operations column_operations::operator=(std::nullptr_t) const {
  auto l_ptr                        = std::make_shared<to_str_value_t>("{} = NULL");
  data_impl_ptr_->to_str_ptr_       = l_ptr;
  data_impl_ptr_->is_set_operation_ = true;  // 标记为 SET 操作
  return *this;
}
column_operations column_operations::operator=(const expression_t& other) const {
  auto l_to_str                     = std::make_shared<to_str_expr_t>("{} = ({})", other.column_op_);
  data_impl_ptr_->to_str_ptr_       = l_to_str;
  data_impl_ptr_->is_set_operation_ = true;  // 标记为 SET 操作
  return *this;
}

column_operations column_operations::operator!() const {
  auto l_operand              = std::make_shared<column_operations>(*this);
  l_operand->data_impl_ptr_   = std::make_shared<data_impl>(*data_impl_ptr_);
  auto l_ptr                  = std::make_shared<to_str_unary_t>("NOT ({})", l_operand);
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return *this;
}

column_operations column_operations::like(std::string_view pattern) const {
  auto l_ptr                  = std::make_shared<to_str_value_t>("{} LIKE ?");
  l_ptr->value_variant_       = bind_value_t{std::string(pattern)};
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return *this;
}

column_operations column_operations::in(const select_t& subquery) const {
  auto l_ptr                  = std::make_shared<to_str_subquery_t>(std::make_shared<select_t>(subquery));
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return *this;
}

column_operations column_operations::not_in(const select_t& subquery) const {
  auto l_ptr                  = std::make_shared<to_str_subquery_t>(std::make_shared<select_t>(subquery));
  l_ptr->is_not_in_           = true;  // 设置 NOT IN 标志
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return *this;
}

column_operations column_operations::match(std::string pattern) const {
  auto l_ptr                  = std::make_shared<to_str_value_t>("{} MATCH ?");
  l_ptr->value_variant_       = bind_value_t{std::move(pattern)};
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return *this;
}

operator_compare_t column_operations::operator&&(column_operations&& other) const {
  operator_compare_t compare{};
  auto l_self_ptr                = std::make_shared<column_operations>(std::move(*this));
  auto l_other_ptr               = std::make_shared<column_operations>(other);
  compare.data_impl_ptr_->op_    = compare_operator::and_;
  compare.data_impl_ptr_->left_  = l_self_ptr;
  compare.data_impl_ptr_->right_ = l_other_ptr;
  return compare;
}
operator_compare_t column_operations::operator||(column_operations&& other) const {
  operator_compare_t compare{};
  auto l_self_ptr                = std::make_shared<column_operations>(std::move(*this));
  auto l_other_ptr               = std::make_shared<column_operations>(other);
  compare.data_impl_ptr_->op_    = compare_operator::or_;
  compare.data_impl_ptr_->left_  = l_self_ptr;
  compare.data_impl_ptr_->right_ = l_other_ptr;
  return compare;
}
expression_t column_operations::operator+(const std::int64_t& value) const {
  auto l_ptr                  = std::make_shared<to_str_value_t>("{} + ?");
  l_ptr->value_variant_       = bind_value_t{value};
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return expression_t{std::make_shared<column_operations>(*this)};
}
expression_t column_operations::operator-(const std::int64_t& value) const {
  auto l_ptr                  = std::make_shared<to_str_value_t>("{} - ?");
  l_ptr->value_variant_       = bind_value_t{value};
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return expression_t{std::make_shared<column_operations>(*this)};
}
expression_t column_operations::operator*(const std::int64_t& value) const {
  auto l_ptr                  = std::make_shared<to_str_value_t>("{} * ?");
  l_ptr->value_variant_       = bind_value_t{value};
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return expression_t{std::make_shared<column_operations>(*this)};
}
expression_t column_operations::operator/(const std::int64_t& value) const {
  auto l_ptr                  = std::make_shared<to_str_value_t>("{} / ?");
  l_ptr->value_variant_       = bind_value_t{value};
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return expression_t{std::make_shared<column_operations>(*this)};
}
expression_t column_operations::operator%(const std::int64_t& value) const {
  auto l_ptr                  = std::make_shared<to_str_value_t>("{} % ?");
  l_ptr->value_variant_       = bind_value_t{value};
  data_impl_ptr_->to_str_ptr_ = l_ptr;
  return expression_t{std::make_shared<column_operations>(*this)};
}

dynamic_column_operations::dynamic_column_operations() = default;
std::string dynamic_column_operations::to_sql(const session& s, const to_sql_ctx& ctx) const {
  auto l_ctx = ctx;
  l_ctx.ctx_ |= to_sql_ctx::where_sql;  // 强制使用 where_sql 上下文，以确保生成正确的 SQL 片段格式
  std::vector<std::string> l_sql_parts{};
  for (const auto& operation : operations_) {
    l_sql_parts.push_back(fmt::format("({})", operation->to_sql(s, l_ctx)));
  }

  return l_sql_parts.empty()
             ? "TRUE"
             : fmt::format("({})", fmt::join(l_sql_parts, " AND "));  // 如果没有条件，返回一个永远为真的条件
}
void dynamic_column_operations::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  for (const auto& operation : operations_) {
    operation->collect_bind_variants(bind_variants);
  }
}
// std::string dynamic_column_operations::get_column_name(const session& /*s*/, const to_sql_ctx& ctx) const {
//   // 直接抛出异常，因为 dynamic_column_operations 不代表一个具体的列，无法生成列名
//   throw std::runtime_error(
//       "dynamic_column_operations does not represent a specific column and cannot generate a column name"
//   );
// }

on_operations::on_operations() = default;
std::string on_operations::to_sql(const session& s, const to_sql_ctx& ctx) const {
  auto l_ctx = ctx;
  l_ctx.ctx_ |= to_sql_ctx::where_sql;  // 强制使用 where_sql 上下文，以确保生成正确的 SQL 片段格式
  if (expr_) {
    return fmt::format("ON {}", expr_->to_sql(s, l_ctx));
  } else {
    return "ON 1=1";  // 默认返回一个永远为真的条件
  }
}
void on_operations::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  if (expr_) expr_->collect_bind_variants(bind_variants);
}

exists_operations::exists_operations() = default;
exists_operations::exists_operations(std::shared_ptr<select_t> subquery_ptr) : subquery_ptr_(std::move(subquery_ptr)) {}
std::string exists_operations::to_sql(const session& s, const to_sql_ctx& ctx) const {
  auto l_ctx = ctx;
  l_ctx.ctx_ &= ~to_sql_ctx::where_sql;  // 清除 where_sql 上下文标志,
  l_ctx.ctx_ |= to_sql_ctx::select_sql;  // 使用 select_sql 上下文以确保生成正确的 SQL 片段格式

  if (subquery_ptr_) {
    return fmt::format("EXISTS ({})", subquery_ptr_->to_sql(s, l_ctx));
  } else {
    return "EXISTS (SELECT 1)";  // 默认返回一个永远为真的 EXISTS 条件
  }
}
void exists_operations::collect_bind_variants(bind_value_collector_t& bind_variants) const {
  if (subquery_ptr_) subquery_ptr_->collect_bind_variants(bind_variants);
}

}  // namespace doodle::orm