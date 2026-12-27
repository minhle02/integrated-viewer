#pragma once

// The port by which the app of a window paints rows: logcat knows nothing of
// who paints.

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/paint/PaintViews.h"
#include "iv/ui/RowStyle.h"

namespace iv::logcat {

enum PaintPanel : uint8_t {
  PAINT_PANEL_LOG = 0,
  PAINT_PANEL_SEARCH,
  PAINT_PANEL_MAX,
};

// How a row is painted.
struct RowPaint {
  // The whole row, in every column, in place of the look of a filter.
  std::optional<ui::UserLook> row;
  // Parts of the search line, as LogLineReconstructor builds it, in the order
  // they are painted: a later one is over an earlier one.
  std::vector<ui::TextPaint> spans;
};

class LogPainter {
 public:
  LogPainter() = default;
  virtual ~LogPainter() = default;
  LogPainter(const LogPainter&) = delete;
  LogPainter& operator=(const LogPainter&) = delete;
  LogPainter(LogPainter&&) = delete;
  LogPainter& operator=(LogPainter&&) = delete;

  // What is applied now: once for a frame, before its rows are drawn.
  virtual void see(const PaintView& i_view) = 0;
  // Valid until the next call.
  virtual const RowPaint& row(const Row& i_row, const PaintPanel i_panel) = 0;
  // Parts of the text of the active search. Empty with no paint. Valid until
  // the next call.
  virtual std::span<const ui::TextPaint> query() = 0;
};

}  // namespace iv::logcat
