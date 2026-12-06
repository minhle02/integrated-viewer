#pragma once

#include <optional>
#include <string_view>

#include "iv/logcat/core/Filter.h"

namespace iv::bench {

// Fixed filter sets, so that runs can be compared. Their patterns are written
// for the words, tags and ids that scripts/log_gen.py uses.
class FilterSets {
 public:
  // The set of this name, or nothing if there is none:
  //   none    no filters
  //   plain   10 filters that are one text pattern, none of which matches, so
  //           that every one is tried on every line and every line is shown
  //   mixed   18 negative and positive ones, on level, pid, tag and message:
  //           the heaviest. Color filters are the app's, not the engine's.
  //   sparse  10 filters that together show under 1% of the lines
  static std::optional<logcat::FilterSet> named(const std::string_view i_name);

 private:
  static logcat::FilterSet plain();
  static logcat::FilterSet mixed();
  static logcat::FilterSet sparse();
};

}  // namespace iv::bench
