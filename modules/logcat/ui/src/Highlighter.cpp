#include "iv/logcat/ui/Highlighter.h"

#include <algorithm>
#include <utility>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/core/ShownRow.h"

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

// The part of the shown row a column is.
std::optional<ShownField> shownFieldOf(const LogColumn i_column) {
  switch (i_column) {
    case LOG_COLUMN_TIME:
      return SHOWN_FIELD_TIME;
    case LOG_COLUMN_PID:
      return SHOWN_FIELD_PID;
    case LOG_COLUMN_TID:
      return SHOWN_FIELD_TID;
    case LOG_COLUMN_LEVEL:
      return SHOWN_FIELD_LEVEL;
    case LOG_COLUMN_TAG:
      return SHOWN_FIELD_TAG;
    case LOG_COLUMN_MESSAGE:
      return SHOWN_FIELD_MESSAGE;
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
    // Found in the row as shown, as the search is, and cut to this column's
    // part of it.
    const std::optional<ShownField> field = shownFieldOf(i_column);
    if (!field) {
      return;
    }
    ShownRow::build(RowText::logLine(i_row), m_shown, &m_parts);
    const ShownParts::Part part = m_parts.parts.at(*field);
    line->find(m_shown, m_found);
    for (const MatchSpan& span : m_found) {
      const size_t from = std::max<size_t>(span.offset, part.offset);
      const size_t to = std::min<size_t>({span.offset + span.length,
                                          part.offset + part.length,
                                          part.offset + range->length});
      if (from < to) {
        o_spans.push_back({static_cast<uint32_t>(from - part.offset),
                           static_cast<uint32_t>(to - from)});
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
