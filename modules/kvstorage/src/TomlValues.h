#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <toml++/toml.hpp>
#include <utility>
#include <vector>

#include "iv/kvstorage/Value.h"

namespace iv::kvstorage {

// Reads and writes the parts of TOML text that the two codecs share. Only the
// sources of this module see it.
class TomlValues {
 public:
  using Node = std::pair<std::string, const toml::node*>;

  // Where the text is wrong: "line 3, column 1: ...".
  static std::string where(const toml::parse_error& i_error);

  // The keys of a table in the order of the text. The table itself is in the
  // order of its keys.
  static std::vector<Node> inOrder(const toml::table& i_table);

  // None for a table, a date or a time.
  static std::optional<Scalar> scalarOf(const toml::node& i_node);

  // A table that holds scalars only, else none.
  static std::optional<Record> recordOf(const toml::table& i_table);

  // None if a Value cannot hold the node.
  static std::optional<Value> valueOf(const toml::node& i_node);

  // The text of a value that a Value cannot hold. A table is written in one
  // line, so that it stays a value of its key.
  static std::string rawOf(toml::node& o_node);

  // A key, with quotes if TOML needs them.
  static std::string keyText(std::string_view i_key);

  // A value after "key = ". A string is a literal string where the text allows
  // it. A Value of records gives "[]": records are written as blocks.
  static std::string valueText(const Value& i_value);
  static std::string scalarText(const Scalar& i_scalar);

  // One "key = value" line for each field of a record.
  static void appendFields(std::string& o_text, const Record& i_record);
};

}  // namespace iv::kvstorage
