#pragma once

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include "iv/options/OptionCatalog.h"

namespace iv::options {

// The entries of one part that a search found.
struct PartMatch {
  size_t part = 0U;             // the index of the part
  std::vector<size_t> entries;  // the indexes of its entries, in order

  bool operator==(const PartMatch&) const = default;
};

// The search of the settings page.
class OptionSearch {
 public:
  // For each part that has a match, in order, the entries whose title,
  // description or key has the text. ASCII case is ignored. An empty text
  // matches all entries, and gives all parts, also those with no entries.
  static std::vector<PartMatch> find(std::span<const OptionPart> i_parts,
                                     std::string_view i_text);

  // The count of entries in the matches.
  static size_t count(std::span<const PartMatch> i_matches);
};

}  // namespace iv::options
