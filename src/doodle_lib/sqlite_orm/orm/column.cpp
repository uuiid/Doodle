#include <doodle_lib/sqlite_orm/orm/column.h>
#include <doodle_lib/sqlite_orm/orm/fwd.h>
#include <doodle_lib/sqlite_orm/orm/session.h>

namespace doodle::orm {
std::string column_info_t::get_column_name(const session& s, const to_sql_ctx& ctx) const {
  const auto& l_column = s.get_column_info(ptr_);
  const auto l_table   = s.get_table_name(ptr_.table_type_index_);

  if (ctx.ctx_ & to_sql_ctx::alias_sql) return fmt::format(R"("{}")", l_column.name_);

  if ((ctx.ctx_ & to_sql_ctx::insert_sql || ctx.ctx_ & to_sql_ctx::update_sql || ctx.ctx_ & to_sql_ctx::delete_sql) &&
      !(ctx.ctx_ & to_sql_ctx::where_sql))
    return fmt::format(R"("{}")", l_column.name_);

  if (ctx.ctx_ & to_sql_ctx::select_sql || ctx.ctx_ & to_sql_ctx::where_sql)
    return fmt::format(R"("{}"."{}")", l_table, l_column.name_);
  return fmt::format(R"("{}")", l_column.name_);
}

// void column_info_t::set_value(const sqlite_stmt& stmt, int columnIndex, const std::any& out_value) const {
//   ptr_.set_value(stmt, columnIndex, out_value);
// }
void column_info_t::set_struct_value(const sqlite_stmt& stmt, int columnIndex, const std::any& out_value) const {
  ptr_.set_struct_value(stmt, columnIndex, out_value);
}
}  // namespace doodle::orm
