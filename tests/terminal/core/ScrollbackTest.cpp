#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/terminal/core/Scrollback.h"
#include "iv/terminal/core/Utf8.h"

namespace iv::terminal {
namespace {

std::vector<Cell> cellsOf(const std::string& i_text, const uint16_t i_cols) {
  std::vector<Cell> cells(i_cols);
  for (size_t col = 0U; col < i_text.size() && col < i_cols; ++col) {
    cells[col].ch = static_cast<char32_t>(i_text[col]);
  }
  return cells;
}

std::string textOf(const std::vector<Cell>& i_cells) {
  std::string text;
  for (const Cell& cell : i_cells) {
    if (cell.width != 0U) {
      Utf8::append(text, cell.ch);
    }
  }
  text.erase(text.find_last_not_of(' ') + 1U);
  return text;
}

}  // namespace

TEST_CASE("Scrollback: the ring drops the oldest line when it is full") {
  Scrollback scrollback(3U);
  for (const char* const word : {"a", "b", "c", "d", "e"}) {
    scrollback.push(cellsOf(word, 5U));
  }
  CHECK(scrollback.size() == 3U);
  std::vector<Cell> cells;
  Scrollback::decode(scrollback.line(0U), 5U, cells);
  CHECK(textOf(cells) == "c");
  Scrollback::decode(scrollback.line(2U), 5U, cells);
  CHECK(textOf(cells) == "e");
}

TEST_CASE("Scrollback: pop gives the newest line back, with its width") {
  Scrollback scrollback(3U);
  scrollback.push(cellsOf("one", 5U));
  scrollback.push(cellsOf("two", 5U));
  std::vector<Cell> cells;
  REQUIRE(scrollback.pop(8U, cells));
  CHECK(cells.size() == 8U);
  CHECK(textOf(cells) == "two");
  REQUIRE(scrollback.pop(2U, cells));
  CHECK(cells.size() == 2U);
  CHECK(textOf(cells) == "on");
  CHECK_FALSE(scrollback.pop(2U, cells));
}

TEST_CASE("Scrollback: a line keeps runs of styles and a wide character") {
  std::vector<Cell> cells(10U);
  Style red;
  red.fg = {COLOR_KIND_INDEXED, 1U, 0U, 0U, 0U};
  cells[0] = {U'a', 1U, {}};
  cells[1] = {0xD55CU, 2U, red};
  cells[2] = {U'\0', 0U, red};
  cells[3] = {U'b', 1U, red};
  cells[4] = {U'c', 1U, {}};
  Scrollback scrollback(2U);
  scrollback.push(cells);
  const ScrollLine& line = scrollback.line(0U);
  CHECK(line.runs.size() == 3U);
  CHECK(line.cols == 10U);
  std::vector<Cell> back;
  Scrollback::decode(line, 10U, back);
  CHECK(back == cells);
}

TEST_CASE("Scrollback: a wide character that does not fit is blanked") {
  std::vector<Cell> cells(4U);
  cells[2] = {0xD55CU, 2U, {}};
  cells[3] = {U'\0', 0U, {}};
  Scrollback scrollback(2U);
  scrollback.push(cells);
  std::vector<Cell> back;
  Scrollback::decode(scrollback.line(0U), 3U, back);
  CHECK(back.size() == 3U);
  CHECK(back[2] == Cell{});
}

TEST_CASE("Scrollback: blanks with a background at the end are kept") {
  std::vector<Cell> cells(6U);
  cells[5].style.bg = {COLOR_KIND_INDEXED, 4U, 0U, 0U, 0U};
  Scrollback scrollback(2U);
  scrollback.push(cells);
  std::vector<Cell> back;
  Scrollback::decode(scrollback.line(0U), 6U, back);
  CHECK(back == cells);
}

TEST_CASE("Scrollback: 10,000 lines of 120 columns take less than 10 MB") {
  Scrollback scrollback(10000U);
  const std::string text =
      "2026-12-20 10:11:12.345  1234  5678 W ActivityManager: Slow operation "
      "at startProcess pid=1234 uid=10056 error";
  for (uint32_t line = 0U; line < 10000U; ++line) {
    std::vector<Cell> cells = cellsOf(text + std::to_string(line), 120U);
    for (size_t col = 0U; col < 23U; ++col) {
      cells[col].style.fg = {COLOR_KIND_INDEXED, 2U, 0U, 0U, 0U};
    }
    scrollback.push(cells);
  }
  CHECK(scrollback.size() == 10000U);
  CHECK(scrollback.memoryBytes() < size_t{10} * 1024U * 1024U);
}

TEST_CASE("Scrollback: clear empties it") {
  Scrollback scrollback(3U);
  scrollback.push(cellsOf("a", 3U));
  scrollback.clear();
  CHECK(scrollback.size() == 0U);
}

TEST_CASE("Utf8: characters of one to four bytes, and bad bytes") {
  std::string text;
  Utf8::append(text, U'a');
  Utf8::append(text, 0xE9U);
  Utf8::append(text, 0xD55CU);
  Utf8::append(text, 0x1F600U);
  CHECK(text.size() == 1U + 2U + 3U + 4U);
  size_t at = 0U;
  CHECK(Utf8::next(text, at) == U'a');
  CHECK(Utf8::next(text, at) == 0xE9U);
  CHECK(Utf8::next(text, at) == 0xD55CU);
  CHECK(Utf8::next(text, at) == 0x1F600U);
  CHECK(at == text.size());
  const std::string bad = "\xFF\xE2\x82";
  at = 0U;
  CHECK(Utf8::next(bad, at) == 0xFFFDU);
  CHECK(Utf8::next(bad, at) == 0xFFFDU);
  CHECK(at == 2U);
}

}  // namespace iv::terminal
