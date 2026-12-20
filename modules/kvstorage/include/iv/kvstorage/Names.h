#pragma once

#include <string_view>

namespace iv::kvstorage {

// The rules for the names of sections and keys.
class Names {
 public:
  // Lowercase letters, digits, '.' and '-', in parts that are not empty and
  // that '.' separates. The first part is the module. A name that ends in
  // ".bad" is not a section: that is how a section that does not parse is kept.
  static bool isSection(std::string_view i_name);

  // Letters, digits, '_' and '-'. The key "version" is not for a feature: it
  // is the version of the section.
  static bool isKey(std::string_view i_name);

  // The key of the version of a section.
  static std::string_view versionKey();

  // The end of the name that a set-aside section has.
  static std::string_view badSuffix();
};

}  // namespace iv::kvstorage
