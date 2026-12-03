#include <doodle_lib/sqlite_orm/orm/column.h>
#include <doodle_lib/sqlite_orm/orm/fwd.h>
#include <doodle_lib/sqlite_orm/orm/session.h>

namespace doodle::orm {
std::string qualified_column_of(const session& in_s, const base_column_info_t* in_column) {
  const auto* l_plain = dynamic_cast<const column_info_t*>(in_column);
  if (!l_plain) return in_column->get_column_name(in_s);
  return fmt::format(
      R"("{}".{})", in_s.get_table_name(l_plain->ptr_.table_type_index_), l_plain->get_column_name(in_s)
  );
}

std::string column_info_t::get_column_name(const session& s) const {
  return fmt::format(R"("{}")", s.get_column_info(ptr_).name_);
}

// void column_info_t::set_value(const sqlite_stmt& stmt, int columnIndex, const std::any& out_value) const {
//   ptr_.set_value(stmt, columnIndex, out_value);
// }
void column_info_t::set_struct_value(const sqlite_stmt& stmt, int columnIndex, const std::any& out_value) const {
  ptr_.set_struct_value(stmt, columnIndex, out_value);
}
}  // namespace doodle::orm
