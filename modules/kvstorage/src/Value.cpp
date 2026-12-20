#include "iv/kvstorage/Value.h"

#include <algorithm>
#include <string_view>

namespace iv::kvstorage {

const Scalar* Record::find(const std::string_view i_name) const {
  const auto found = std::ranges::find_if(
      m_fields,
      [i_name](const Field& i_field) { return i_field.first == i_name; });
  return found == m_fields.end() ? nullptr : &found->second;
}

}  // namespace iv::kvstorage
