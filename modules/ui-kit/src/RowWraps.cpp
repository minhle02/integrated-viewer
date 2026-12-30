#include "RowWraps.h"

#include <string_view>

#include "iv/ui/TextWrap.h"
#include "iv/ui/Tokens.h"

namespace iv::ui {

RowWraps::RowWraps(const TableSource& i_source, const WrapSpec& i_spec)
    : m_source(i_source), m_spec(i_spec) {}

double RowWraps::of(const uint64_t i_row) const {
  if (!wraps()) {
    return 1.0;
  }
  const auto more = static_cast<double>(kept(i_row).count - 1U);
  return 1.0 + more * static_cast<double>(ROW_LINE_STEP / ROW_HEIGHT);
}

WrappedText RowWraps::lines(const uint64_t i_row) const {
  const Kept& row = kept(i_row);
  return {std::span(m_lines).subspan(row.first, row.count), row.cut};
}

const RowWraps::Kept& RowWraps::kept(const uint64_t i_row) const {
  const auto [found, isNew] = m_rows.try_emplace(i_row);
  Kept& row = found->second;
  if (isNew) {
    row.first = m_lines.size();
    const std::string_view text =
        m_source.text({i_row, m_spec.column}).value_or(std::string_view());
    row.cut = TextWrap::lines(m_spec.font, text,
                              {m_spec.width, m_spec.maxLines}, m_lines);
    row.count = m_lines.size() - row.first;
  }
  return row;
}

}  // namespace iv::ui
