#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace iv::base {

// Names that the user gives to things, such as filter sets. Two names are the
// same with no case for ASCII letters.
class UniqueName {
 public:
  // The most characters of a name.
  static constexpr size_t MOST_CHARS = 64U;

  static bool same(std::string_view i_left, std::string_view i_right);
  // i_name with no space at its ends, cut to MOST_CHARS characters.
  static std::string tidy(std::string_view i_name);
  // i_name, or i_name with " (2)", " (3)" and so on if i_taken has it.
  static std::string free(std::string_view i_name,
                          std::span<const std::string> i_taken);
  // For each name of i_wanted, the index of its name in i_have, or none. Equal
  // names pair in their order, each index once.
  static std::vector<std::optional<size_t>> pairs(
      std::span<const std::string> i_have,
      std::span<const std::string> i_wanted);
};

}  // namespace iv::base
