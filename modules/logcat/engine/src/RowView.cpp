#include "RowView.h"

#include <algorithm>
#include <utility>
#include <variant>

namespace iv::logcat {

RowView::RowView(const uint32_t i_fileCount,
                 std::unique_ptr<RowReader> i_reader)
    : m_rows(i_fileCount), m_reader(std::move(i_reader)) {}

void RowView::add(std::shared_ptr<const FilteredBlock> i_block) {
  m_rows.add(std::move(i_block));
}

void RowView::replaceLast(std::shared_ptr<const FilteredBlock> i_block) {
  m_rows.replaceLast(std::move(i_block));
}

void RowView::removeLast(const uint32_t i_fileIndex) {
  m_rows.removeLast(i_fileIndex);
}

uint64_t RowView::rowCount() const { return m_rows.rowCount(); }

void RowView::fetch(const FetchRows& i_request) { m_fetch = i_request; }

void RowView::copy(const FetchCopy& i_request) { m_copy = i_request; }

std::optional<RowJob> RowView::next(const RowGrowth i_growth) {
  if (m_reader && m_copy) {
    RowSelection selection = select(*m_copy);
    m_copy.reset();
    return RowJob{std::move(m_reader), std::move(selection)};
  }
  if (!m_reader || !m_fetch) {
    return std::nullopt;  // rows are being read, or none are asked for
  }
  std::optional<RowSelection> selection = select(*m_fetch, i_growth);
  if (!selection) {
    return std::nullopt;
  }
  m_fetch.reset();
  return RowJob{std::move(m_reader), std::move(*selection)};
}

void RowView::done(std::unique_ptr<RowReader> i_reader) {
  m_reader = std::move(i_reader);
}

RowSelection RowView::select(const FetchCopy& i_request) const {
  RowSelection selection;
  selection.rowCount = m_rows.rowCount();
  selection.ticket = i_request.ticket;
  selection.forCopy = true;
  if (!i_request.spans.empty()) {
    selection.firstRow = i_request.spans.front().first;
  }
  for (const RowSpan& span : i_request.spans) {
    const uint64_t end = std::min(span.first + span.count, selection.rowCount);
    for (uint64_t row = span.first; row < end; ++row) {
      if (auto location = m_rows.find(row)) {
        selection.locations.push_back(std::move(*location));
      }
    }
  }
  return selection;
}

std::optional<RowSelection> RowView::select(const FetchRows& i_request,
                                            const RowGrowth i_growth) const {
  RowSelection selection;
  selection.rowCount = m_rows.rowCount();
  selection.ticket = i_request.ticket;
  uint64_t first = 0U;
  if (const auto* const line = std::get_if<LineId>(&i_request.start)) {
    // A hidden line has the row of the next visible one.
    const std::optional<uint64_t> row = m_rows.rowOf(*line);
    if (row && *row < selection.rowCount) {
      selection.anchorRow = row;
      first = *row;
    } else if (i_growth == ROW_GROWTH_OPEN) {
      return std::nullopt;  // no visible line there yet
    } else {
      first = selection.rowCount;
    }
  } else {
    first = std::get<uint64_t>(i_request.start);
  }

  const uint64_t count =
      std::min<uint64_t>(i_request.count, selection.rowCount);
  if (first >= selection.rowCount) {
    first = selection.rowCount - count;  // the last page
  }
  selection.firstRow = first;
  const uint64_t end = std::min(first + count, selection.rowCount);
  selection.locations.reserve(static_cast<size_t>(end - first));
  for (uint64_t row = first; row < end; ++row) {
    if (auto location = m_rows.find(row)) {
      selection.locations.push_back(std::move(*location));
    }
  }
  return selection;
}

}  // namespace iv::logcat
