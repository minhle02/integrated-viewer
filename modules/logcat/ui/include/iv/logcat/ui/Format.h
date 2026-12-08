#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// Values as the views word them.
class Format {
 public:
  // With a comma every three digits.
  static std::string count(const uint64_t i_count);

  // A size of a file in a few characters, such as "12 MB".
  static std::string size(const uint64_t i_bytes);

  // A file's name without its folder, as UTF-8.
  static std::string fileName(const std::filesystem::path& i_path);

  // The conditions of a filter in a line, such as "levels: W E, tag: Gps".
  // Empty if there are none.
  static std::string conditions(const Predicate& i_predicate);

  // A level's letter, as logcat writes it.
  static const char* level(const uint8_t i_level);
};

}  // namespace iv::logcat
