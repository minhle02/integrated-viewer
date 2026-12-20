#pragma once

#include <expected>
#include <string>
#include <string_view>

#include "iv/base/Error.h"
#include "iv/kvstorage/Section.h"

namespace iv::kvstorage {

// Changes a section to TOML text and back. A string is a literal string,
// '...', where the text allows it, so a regular expression has no escapes. A
// value that a Value cannot hold, such as a date or a table, stays as TOML text
// and is written back as it is. Comments are not kept.
class TomlCodec {
 public:
  // The text is one level of keys. A table in it is kept as a value that the
  // codec does not read. An error says where the text is wrong.
  static std::expected<Section, base::Error> parse(std::string_view i_text);

  // The version is the first line, if it is not 0. The keys follow in the order
  // of the section.
  static std::string print(const Section& i_section);
};

}  // namespace iv::kvstorage
