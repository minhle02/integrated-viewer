#include "iv/logcat/ui/Highlighter.h"

#include <algorithm>
#include <utility>

#include "iv/logcat/api/RowText.h"

namespace iv::logcat {
namespace {

bool same(const std::optional<TextMatch>& i_left,
          const std::optional<TextMatch>& i_right) {
  if (!i_left || !i_right) {
    return i_left.has_value() == i_right.has_value();
  }
  return i_left->pattern == i_right->pattern &&
         i_left->ignoreCase == i_right->ignoreCase;
}

// Where a column's text is in the line, if it is part of it.
std::optional<TextRange> rangeOf(const Row& i_row, const LogColumn i_column) {
  switch (i_column) {
    case LOG_COLUMN_TIME:
      return RowText::timeRange(i_row);
    case LOG_COLUMN_PID:
      return i_row.pid;
    case LOG_COLUMN_TID:
      return i_row.tid;
    case LOG_COLUMN_LEVEL:
      return i_row.levelText;
    case LOG_COLUMN_TAG:
      return i_row.tag;
    case LOG_COLUMN_MESSAGE:
      return i_row.message;
    default:
      return std::nullopt;
  }
}

}  // namespace

void Highlighter::use(const HighlightPatterns& i_patterns) {
  const std::array<const std::optional<TextMatch>*, SLOT_MAX> wanted = {
      &i_patterns.line, &i_patterns.pid, &i_patterns.tid, &i_patterns.tag,
      &i_patterns.message};
  for (size_t slot = 0U; slot < m_slots.size(); ++slot) {
    Compiled& compiled = m_slots.at(slot);
    if (same(compiled.match, *wanted.at(slot))) {
      continue;
    }
    compiled.match = *wanted.at(slot);
    compiled.finder.reset();
    if (compiled.match) {
      if (auto finder = TextFinder::create(*compiled.match)) {
        compiled.finder = std::move(*finder);
      }
    }
  }
}

void Highlighter::find(const Row& i_row, const LogColumn i_column,
                       std::vector<ui::TextSpan>& o_spans) const {
  o_spans.clear();
  const std::optional<TextRange> range = rangeOf(i_row, i_column);
  if (!range || range->length == 0U) {
    return;
  }
  m_found.clear();
  if (const auto& line = m_slots.at(SLOT_LINE).finder) {
    // Found in the line as written, and cut to this column's part of it.
    line->find(i_row.line, m_found);
    for (const MatchSpan& span : m_found) {
      const uint32_t from = std::max(span.offset, range->offset);
      const uint32_t to =
          std::min(span.offset + span.length, range->offset + range->length);
      if (from < to) {
        o_spans.push_back({from - range->offset, to - from});
      }
    }
    return;
  }
  Slot slot = SLOT_MAX;
  if (i_column == LOG_COLUMN_PID) {
    slot = SLOT_PID;
  } else if (i_column == LOG_COLUMN_TID) {
    slot = SLOT_TID;
  } else if (i_column == LOG_COLUMN_TAG) {
    slot = SLOT_TAG;
  } else if (i_column == LOG_COLUMN_MESSAGE) {
    slot = SLOT_MESSAGE;
  }
  if (slot == SLOT_MAX) {
    return;
  }
  const std::optional<TextFinder>& finder = m_slots.at(slot).finder;
  if (!finder) {
    return;
  }
  finder->find(RowText::of(i_row, *range), m_found);
  for (const MatchSpan& span : m_found) {
    o_spans.push_back({span.offset, span.length});
  }
}

}  // namespace iv::logcat
