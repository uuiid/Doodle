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
  table_columns_t ptr_{};
  std::string cte_name_;

  cte_column_info_t() = default;
  template <typename Table, typename ValueType>
  explicit cte_column_info_t(ValueType Table::* in_ptr, std::string in_cte_name)
      : ptr_(in_ptr), cte_name_(std::move(in_cte_name)) {}
  explicit cte_column_info_t(const table_columns_t& in_column, std::string in_cte_name)
      : ptr_(in_column), cte_name_(std::move(in_cte_name)) {}

  std::string get_column_name(const session& s, const to_sql_ctx& ctx) const override;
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
    return result_column_info_t<Table, ValueType, cte_column_info_t>{in_column, name_};
  }

  template <typename Table>
  cte_object_t<Table> object() {
    check_name();
    return cte_object_t<Table>{name_, shared_from_this()};
  }

  std::string to_sql(const session& s, const to_sql_ctx& ctx) const override;
  std::string get_definition_sql(const session& s, const to_sql_ctx& ctx) const;
  void collect_bind_variants(bind_value_collector_t& bind_variants) const override;

 private:
  void check_name() const;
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
  const auto l_want = std::type_index{typeid(Table)};
  for (const auto& l_column : subquery_.result_columns()) {
    const auto l_cte_column = std::dynamic_pointer_cast<cte_column_info_t>(l_column);
    if (l_cte_column) {
      if (l_cte_column->ptr_.table_type_index_ != l_want) continue;
      l_result.push_back(std::make_shared<cte_column_info_t>(l_cte_column->ptr_, l_cte_column->cte_name_));
      continue;
    }
    const auto l_plain = std::dynamic_pointer_cast<column_info_t>(l_column);
    if (!l_plain) throw sqlite_orm_exception{fmt::format("CTE {} 的列无法映射到表列", name_)};
    if (l_plain->ptr_.table_type_index_ != l_want) continue;
    l_result.push_back(std::make_shared<cte_column_info_t>(l_plain->ptr_, name_));
  }
  return l_result;
}

inline std::shared_ptr<cte_info_t> cte(std::string in_name, select_t in_subquery) {
  return std::make_shared<cte_info_t>(std::move(in_name), std::move(in_subquery));
}

}  // namespace doodle::orm
