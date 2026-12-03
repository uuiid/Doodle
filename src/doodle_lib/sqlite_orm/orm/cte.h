#pragma once

#include <doodle_core/doodle_core_fwd.h>

#include <doodle_lib/sqlite_orm/orm/alias.h>
#include <doodle_lib/sqlite_orm/orm/column.h>
#include <doodle_lib/sqlite_orm/orm/fwd.h>
#include <doodle_lib/sqlite_orm/orm/select.h>
#include <doodle_lib/sqlite_orm/orm/table_info.h>

#include <concepts>
#include <fmt/format.h>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

namespace doodle::orm {

inline std::string cte_quote_identifier(const std::string& in_name) {
  std::string l_result{};
  l_result.reserve(in_name.size() + 2);
  l_result.push_back('"');
  for (const char l_ch : in_name) {
    l_result.push_back(l_ch);
    if (l_ch == '"') l_result.push_back('"');
  }
  l_result.push_back('"');
  return l_result;
}

template <typename Table>
struct cte_object_t {
  using table_type = Table;
  std::string cte_name_;
  std::shared_ptr<cte_info_t> cte_;

  cte_object_t(std::string in_cte_name, std::shared_ptr<cte_info_t> in_cte)
      : cte_name_(std::move(in_cte_name)), cte_(std::move(in_cte)) {}
};

template <typename T>
struct is_cte_object_t : std::false_type {};
template <typename Table>
struct is_cte_object_t<cte_object_t<Table>> : std::true_type {};
template <typename T>
inline constexpr bool is_cte_object_v = is_cte_object_t<std::remove_cvref_t<T>>::value;

template <typename Table>
struct class_attr_type<cte_object_t<Table>> {
  using ptr_type    = void;
  using class_type  = Table;
  using result_type = Table;
};

struct DOODLELIB_API cte_column_info_t : public base_column_info_t {
  struct aliased_tag {};
  struct table_alias_tag {};

  table_columns_t ptr_{};
  std::string cte_name_;
  std::string column_alias_;
  std::string table_alias_;
  bool aliased_{false};

  cte_column_info_t() = default;
  template <typename Table, typename ValueType>
  explicit cte_column_info_t(ValueType Table::* in_ptr, std::string in_cte_name)
      : ptr_(in_ptr), cte_name_(std::move(in_cte_name)) {}
  explicit cte_column_info_t(const table_columns_t& in_column, std::string in_cte_name)
      : ptr_(in_column), cte_name_(std::move(in_cte_name)) {}
  template <typename Table, typename ValueType>
  explicit cte_column_info_t(ValueType Table::* in_ptr, std::string in_cte_name, std::string in_column_alias)
      : ptr_(in_ptr), cte_name_(std::move(in_cte_name)), column_alias_(std::move(in_column_alias)), aliased_(true) {}
  explicit cte_column_info_t(const table_columns_t& in_column, std::string in_cte_name, std::string in_column_alias)
      : ptr_(in_column), cte_name_(std::move(in_cte_name)), column_alias_(std::move(in_column_alias)), aliased_(true) {}
  template <typename Table, typename ValueType>
  explicit cte_column_info_t(ValueType Table::* in_ptr, std::string in_cte_name, aliased_tag)
      : ptr_(in_ptr), cte_name_(std::move(in_cte_name)), aliased_(true) {}
  template <typename Table, typename ValueType>
  explicit cte_column_info_t(ValueType Table::* in_ptr, std::string in_cte_name, std::string in_table_alias, table_alias_tag)
      : ptr_(in_ptr),
        cte_name_(std::move(in_cte_name)),
        table_alias_(std::move(in_table_alias)),
        aliased_(true) {}

  std::string get_column_name(const session& s) const override;
  void set_struct_value(const sqlite_stmt& stmt, int columnIndex, const std::any& out_value) const override;
};


struct DOODLELIB_API cte_context_t {
  std::vector<std::shared_ptr<cte_info_t>> ctes_{};

  void add(const std::shared_ptr<cte_info_t>& in_cte);
  bool has(std::string_view in_name) const;
  bool empty() const { return ctes_.empty(); }
};

struct DOODLELIB_API cte_info_t : public table_info_base_t, public std::enable_shared_from_this<cte_info_t> {
  std::string name_;
  select_t subquery_;

  cte_info_t() = default;
  explicit cte_info_t(std::string in_name, select_t in_subquery);

  std::string name() const { return name_; }

  template <typename Table>
  std::vector<std::shared_ptr<base_column_info_t>> get_columns(const session& s, const to_sql_ctx& ctx) const;

  template <typename Table, typename ValueType>
  result_column_info_t<Table, ValueType, cte_column_info_t> operator->*(ValueType Table::* in_column) {
    check_name();
    return result_column_info_t<Table, ValueType, cte_column_info_t>{
        in_column, name_, cte_column_info_t::aliased_tag{}
    };
  }

  template <typename Table>
  cte_object_t<Table> object() {
    check_name();
    return cte_object_t<Table>{name_, shared_from_this()};
  }

  template <typename Table, typename ValueType>
  result_column_info_t<Table, ValueType, cte_column_info_t> alias_column(
      const alias_info_t& in_table_alias, ValueType Table::* in_column
  ) {
    check_name();
    if (in_table_alias.table_type_index_ != std::type_index{typeid(Table)})
      throw sqlite_orm_exception{
          fmt::format("CTE {} 的别名列类型不匹配: 别名表是 {}, 列属于 {}", name_, in_table_alias.table_name_, typeid(Table).name())
      };
    return result_column_info_t<Table, ValueType, cte_column_info_t>{
        in_column, name_, in_table_alias.table_name_, cte_column_info_t::table_alias_tag{}
    };
  }

  std::string to_sql(const session& s, const to_sql_ctx& ctx) const override;
  std::string get_definition_sql(const session& s, const to_sql_ctx& ctx) const;
  void collect_bind_variants(bind_value_collector_t& bind_variants) const override;

  std::string column_alias_of(const session& s, const to_sql_ctx& ctx, const base_column_info_t* in_column) const;

 private:
  void check_name() const;

  static table_columns_t column_ptr_of(const base_column_info_t* in_column);
};

template <typename T>
inline constexpr bool is_cte_t_v =
    std::is_base_of_v<cte_info_t, std::remove_cvref_t<T>> ||
    std::is_same_v<std::shared_ptr<cte_info_t>, std::remove_cvref_t<T>>;

template <typename Table>
std::vector<std::shared_ptr<base_column_info_t>> cte_info_t::get_columns(
    const session& s, const to_sql_ctx& ctx
) const {
  std::vector<std::shared_ptr<base_column_info_t>> l_result{};
  const auto l_want     = std::type_index{typeid(Table)};
  auto l_alias_ctx      = ctx;
  l_alias_ctx.ctx_ |= to_sql_ctx::alias_sql;
  for (const auto& l_column : subquery_.result_columns()) {
    if (dynamic_cast<const alias_column_info_t*>(l_column.get())) continue;
    const auto l_ptr = column_ptr_of(l_column.get());
    if (l_ptr.table_type_index_ != l_want) continue;
    l_result.push_back(
        std::make_shared<cte_column_info_t>(
            l_ptr, name_, column_alias_of(s, l_alias_ctx, l_column.get())
        )
    );
  }
  return l_result;
}

inline std::shared_ptr<cte_info_t> cte(std::string in_name, select_t in_subquery) {
  return std::make_shared<cte_info_t>(std::move(in_name), std::move(in_subquery));
}

}  // namespace doodle::orm
