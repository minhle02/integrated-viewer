#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/app/rows/Highlighter.h"
#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/ui/RowSource.h"

namespace iv::logcat {
namespace {

constexpr ui::UserLook RED{{ui::USER_HUE_RED, ui::USER_SHADE_TRUE},
                           ui::USER_COLOR_STYLE_HIGHLIGHT};
constexpr std::array<LogColumn, 4> COLUMNS = {
    LOG_COLUMN_LINE, LOG_COLUMN_LEVEL, LOG_COLUMN_TAG, LOG_COLUMN_MESSAGE};

// Paints every row the same.
class Painter final : public LogPainter {
 public:
  void see(const PaintView&) override {}
  const RowPaint& row(const Row&, const PaintPanel) override { return paint; }
  std::span<const ui::TextPaint> query() override { return {}; }

  RowPaint paint;
};

// One row, whose search line is "01-02 03:04:05.006 10 11 I Tag: hello".
RowListState oneRow() {
  Row row;
  row.line = "01-02 03:04:05.006    10    11 I Tag     : hello";
  const auto part = [&row](const std::string_view i_text) {
    return TextRange{static_cast<uint32_t>(row.line.find(i_text)),
                     static_cast<uint32_t>(i_text.size())};
  };
  row.date = part("01-02");
  row.clockTime = part("03:04:05.006");
  row.pid = part("10");
  row.tid = part("11");
  row.levelText = part("I");
  row.tag = part("Tag");
  row.message = part("hello");
  row.level = LOG_LEVEL_INFO;
  RowListState list;
  list.rowCount = 1U;
  list.held = {row};
  list.marks = {{}};
  return list;
}

// What a cell is painted with, as the text that each paint covers.
std::vector<std::string> paintedOf(const RowSource& i_source,
                                   const uint32_t i_column) {
  const ui::TableCell cell = i_source.cell({0U, i_column});
  std::vector<std::string> parts;
  for (const ui::TextPaint& paint : cell.paints) {
    parts.emplace_back(cell.text.substr(paint.span.offset, paint.span.length));
  }
  return parts;
}

}  // namespace

TEST_CASE("RowSource: a paint of the search line goes to its columns") {
  const RowListState list = oneRow();
  const std::vector<FilterItem> filters;
  const Highlighter highlighter;
  Painter painter;
  const std::string_view line = "01-02 03:04:05.006 10 11 I Tag: hello";
  // From "ag" to "hel", over the ':' and the space between.
  const auto from = static_cast<uint32_t>(line.find("ag:"));
  painter.paint.spans = {{{from, 7U}, RED}};
  const RowSource source(list, COLUMNS, filters, highlighter, &painter,
                         PAINT_PANEL_LOG);

  CHECK(paintedOf(source, 0U).empty());  // the line number
  CHECK(paintedOf(source, 1U).empty());
  CHECK(paintedOf(source, 2U) == std::vector<std::string>{"ag"});
  CHECK(paintedOf(source, 3U) == std::vector<std::string>{"hel"});
}

TEST_CASE("RowSource: a paint of the whole row is the row's look") {
  const RowListState list = oneRow();
  const std::vector<FilterItem> filters;
  Highlighter highlighter;
  highlighter.use({TextMatch{"hello", false}, {}, {}, {}, {}});
  Painter painter;
  const RowSource source(list, COLUMNS, filters, highlighter, &painter,
                         PAINT_PANEL_LOG);
  CHECK_FALSE(source.style(0U)->look);
  CHECK(source.cell({0U, 3U}).highlights.size() == 1U);

  painter.paint.row = RED;
  CHECK(source.style(0U)->look == RED);
  CHECK(source.cell({0U, 3U}).highlights.empty());
}

}  // namespace iv::logcat
