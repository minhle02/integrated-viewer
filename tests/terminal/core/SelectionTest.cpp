#include <catch2/catch_test_macros.hpp>
#include <string>

#include "TermTestText.h"
#include "iv/terminal/core/Emulator.h"
#include "iv/terminal/core/Selection.h"

namespace iv::terminal {
namespace {

void feed(Emulator& o_emulator, const std::string& i_text) {
  TermTestText::feed(o_emulator, i_text);
}

}  // namespace

TEST_CASE("Selection: a drag across rows gives the text, row by row") {
  Emulator emulator(20U, 4U, 100U);
  feed(emulator, "hello world\r\nsecond line\r\nthird");
  Selection selection;
  selection.start(emulator, {0, 6}, SELECTION_UNIT_CHAR);
  selection.extend(emulator, {1, 5});
  CHECK(selection.text(emulator) == "world\nsecond");
  CHECK(selection.contains({0, 6}));
  CHECK(selection.contains({1, 5}));
  CHECK_FALSE(selection.contains({1, 6}));
  CHECK_FALSE(selection.contains({0, 5}));
}

TEST_CASE("Selection: a drag backwards is the same selection") {
  Emulator emulator(20U, 4U, 100U);
  feed(emulator, "hello world");
  Selection selection;
  selection.start(emulator, {0, 4}, SELECTION_UNIT_CHAR);
  selection.extend(emulator, {0, 0});
  CHECK(selection.text(emulator) == "hello");
}

TEST_CASE("Selection: a word, and a drag of words") {
  Emulator emulator(20U, 4U, 100U);
  feed(emulator, "hello world again");
  Selection selection;
  selection.start(emulator, {0, 2}, SELECTION_UNIT_WORD);
  CHECK(selection.text(emulator) == "hello");
  selection.extend(emulator, {0, 8});
  CHECK(selection.text(emulator) == "hello world");
}

TEST_CASE("Selection: a line") {
  Emulator emulator(20U, 4U, 100U);
  feed(emulator, "hello world\r\nnext");
  Selection selection;
  selection.start(emulator, {0, 3}, SELECTION_UNIT_LINE);
  CHECK(selection.text(emulator) == "hello world");
  selection.extend(emulator, {1, 0});
  CHECK(selection.text(emulator) == "hello world\nnext");
}

TEST_CASE("Selection: into the scrollback") {
  Emulator emulator(10U, 2U, 100U);
  feed(emulator, "aaa\r\nbbb\r\nccc");
  REQUIRE(emulator.scrollbackSize() == 1U);
  Selection selection;
  selection.start(emulator, {0, 0}, SELECTION_UNIT_CHAR);
  selection.extend(emulator, {2, 2});
  CHECK(selection.text(emulator) == "aaa\nbbb\nccc");
}

TEST_CASE("Selection: the spaces at the end of a row are not text") {
  Emulator emulator(10U, 3U, 100U);
  feed(emulator, "ab\r\ncd");
  Selection selection;
  selection.start(emulator, {0, 0}, SELECTION_UNIT_CHAR);
  selection.extend(emulator, {1, 9});
  CHECK(selection.text(emulator) == "ab\ncd");
}

TEST_CASE("Selection: a wide character is one character, from either half") {
  Emulator emulator(10U, 2U, 100U);
  feed(emulator,
       "\xED\x95\x9C"
       "a");
  Selection selection;
  selection.start(emulator, {0, 1}, SELECTION_UNIT_CHAR);
  CHECK(selection.text(emulator) == "\xED\x95\x9C");
}

TEST_CASE("Selection: select all, and clear") {
  Emulator emulator(10U, 2U, 100U);
  feed(emulator, "aaa\r\nbbb\r\nccc");
  Selection selection;
  CHECK(selection.empty());
  selection.selectAll(emulator);
  CHECK_FALSE(selection.empty());
  CHECK(selection.text(emulator) == "aaa\nbbb\nccc");
  selection.clear();
  CHECK(selection.empty());
  CHECK(selection.text(emulator).empty());
}

}  // namespace iv::terminal
