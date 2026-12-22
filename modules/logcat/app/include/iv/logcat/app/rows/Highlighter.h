#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/rows/LogColumn.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/core/LogLineReconstructor.h"
#include "iv/logcat/core/TextFinder.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/ui/RowStyle.h"

namespace iv::logcat {

// What is to be marked in a table: a pattern on the search line, as a
// search has, or patterns on fields, as the quick filter has.
struct HighlightPatterns {
  std::optional<TextMatch> line;
  std::optional<TextMatch> pid;
  std::optional<TextMatch> tid;
  std::optional<TextMatch> tag;
  std::optional<TextMatch> message;
};

// Finds what to mark in the cells of the rows drawn. It keeps the patterns
// compiled from one frame to the next.
class Highlighter {
 public:
  // What the log highlights: what its rows were chosen by, the quick filter
  // as applied.
  static HighlightPatterns patternsOf(const FiltersState& i_filters);

  // What the search results highlight: the pattern they were found with.
  static HighlightPatterns patternsOf(const SearchState& i_search);

  void use(const HighlightPatterns& i_patterns);

  // The parts of a column's text of this row to mark, in order, counted from
  // the start of that text. The column of line numbers is not part of a line.
  void find(const Row& i_row, const LogColumn i_column,
            std::vector<ui::TextSpan>& o_spans) const;

 private:
  // The whole line, then each field that has a pattern of its own.
  enum Slot : uint8_t {
    SLOT_LINE = 0,
    SLOT_PID,
    SLOT_TID,
    SLOT_TAG,
    SLOT_MESSAGE,
    SLOT_MAX,
  };
  struct Compiled {
    std::optional<TextMatch> match;
    std::optional<TextFinder> finder;  // empty if the pattern is not right
  };

  std::array<Compiled, SLOT_MAX> m_slots;
  // Kept between calls so as not to allocate each time.
  mutable std::vector<MatchSpan> m_found;
  mutable std::string m_shown;  // the search line, for the line's pattern
  mutable ShownParts m_parts;
};

}  // namespace iv::logcat
