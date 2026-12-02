#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/ui/TableSource.h"
#include "iv/ui/TableTypes.h"

namespace iv::gallery {

// What has happened since the last frame, for the made-up rows to act on.
struct DemoStep {
  // Seconds.
  double now = 0.0;
  double elapsed = 0.0;
  // The rows the table drew last.
  ui::RowRange visible;
  bool following = false;
  // Rows arrive only some time after they come into view.
  bool delay = false;
  // Rows keep being added, as while a log loads.
  bool grow = false;
};

// 75 million made-up log rows. None is stored: each is made from its number
// when asked for.
class DemoRows final : public ui::TableSource {
 public:
  uint64_t rowCount() const override { return m_shown; }
  std::optional<ui::RowStyle> style(const uint64_t i_row) const override;
  ui::TableCell cell(const ui::CellId& i_cell) const override;

  void advance(const DemoStep& i_step);

  // Whether "timeout" and "failed" are highlighted in the messages, as a
  // search would.
  void highlight(const bool i_on) { m_highlight = i_on; }

  // Whether rows are on their way.
  bool waiting() const { return m_asked.has_value(); }

 private:
  static constexpr uint64_t START_COUNT = 75'000'000U;

  // Every row there is, and those the table is told of. While following with a
  // delay, the table is told only of rows that have arrived, as the app will.
  uint64_t m_total = START_COUNT;
  uint64_t m_shown = START_COUNT;
  // A part of a row still to be added.
  double m_part = 0.0;
  bool m_delay = false;
  bool m_highlight = false;
  ui::RowRange m_loaded;
  std::optional<ui::RowRange> m_asked;
  double m_askedAt = 0.0;
  // The text and highlights of the cell asked for last.
  mutable std::string m_text;
  mutable std::vector<ui::TextSpan> m_spans;
};

}  // namespace iv::gallery
