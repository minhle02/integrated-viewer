#pragma once

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace iv::base {

// A name that a word matches.
struct FuzzyHit {
  size_t index = 0U;          // in the list of names
  size_t distance = 0U;       // 0: all of the word, in order
  size_t spread = 0U;         // other characters between the marks
  std::vector<size_t> marks;  // byte offsets of the matched characters
};

// Which names of a list a word matches, and how well: its characters are in the
// name in order, with others between them, and a longer word may have a typo.
// It compares bytes, and it folds ASCII letters to one case.
class FuzzyMatch {
 public:
  // The typos allowed: 0 for a word of 1 or 2 characters, 1 for 3 to 5, 2 for 6
  // or more.
  static size_t allowedDistance(size_t i_wordLength);

  // The largest spread that matches: 3 times the length of the word.
  static size_t allowedSpread(size_t i_wordLength);

  // The names that the word matches, by distance, then spread, then in the
  // order of the list: the first i_limit of them. An empty word matches none.
  static std::vector<FuzzyHit> match(std::string_view i_word,
                                     std::span<const std::string_view> i_names,
                                     size_t i_limit);
};

}  // namespace iv::base
