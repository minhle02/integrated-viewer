#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace iv::kvstorage {

// What a list holds: no list in a list, and no section in a list.
using Scalar = std::variant<bool, int64_t, double, std::string>;
using List = std::vector<Scalar>;

// One named field of a record.
using Field = std::pair<std::string, Scalar>;

// A group of scalars with names, such as one filter. A record cannot hold a
// list or a record. The fields keep the order in which they were read.
class Record {
 public:
  Record() = default;
  explicit Record(std::vector<Field> i_fields)
      : m_fields(std::move(i_fields)) {}

  // Null if the record has no field with this name.
  const Scalar* find(std::string_view i_name) const;

  const std::vector<Field>& fields() const { return m_fields; }

  bool operator==(const Record&) const = default;

 private:
  std::vector<Field> m_fields;
};
using Records = std::vector<Record>;

// The value of one setting. A TOML integer is an int64_t.
using Value = std::variant<bool, int64_t, double, std::string, List, Records>;

}  // namespace iv::kvstorage
