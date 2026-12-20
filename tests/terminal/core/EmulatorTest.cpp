#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "TermTestText.h"
#include "iv/terminal/core/Emulator.h"

namespace iv::terminal {
namespace {

void feed(Emulator& o_emulator, const std::string& i_text) {
  TermTestText::feed(o_emulator, i_text);
}

std::string row(const Emulator& i_emulator, const int32_t i_row) {
  return TermTestText::row(i_emulator, i_row);
}

}  // namespace

TEST_CASE("Emulator: text wraps at the width of the screen") {
  Emulator emulator(10U, 3U, 100U);
  feed(emulator, "hello world");
  CHECK(row(emulator, 0) == "hello worl");
  CHECK(row(emulator, 1) == "d");
  CHECK(emulator.cursor().row == 1U);
  CHECK(emulator.cursor().col == 1U);
}

TEST_CASE("Emulator: the version grows when the screen changes") {
  Emulator emulator(10U, 3U, 100U);
  const uint64_t before = emulator.version();
  feed(emulator, "a");
  CHECK(emulator.version() > before);
}

TEST_CASE("Emulator: SGR colors of 16, 256 and RGB, and the attributes") {
  Emulator emulator(20U, 3U, 100U);
  feed(emulator,
       "\x1b[31ma\x1b[0m\x1b[38;5;200mb\x1b[0m\x1b[38;2;1;2;3mc\x1b[0m"
       "\x1b[1;7md\x1b[0m\x1b[44me\x1b[0mf");
  const Cell red = TermTestText::cell(emulator, {0, 0});
  CHECK(red.style.fg.kind == COLOR_KIND_INDEXED);
  CHECK(red.style.fg.index == 1U);
  const Cell indexed = TermTestText::cell(emulator, {0, 1});
  CHECK(indexed.style.fg.index == 200U);
  const Cell rgb = TermTestText::cell(emulator, {0, 2});
  CHECK(rgb.style.fg.kind == COLOR_KIND_RGB);
  CHECK(rgb.style.fg.red == 1U);
  CHECK(rgb.style.fg.green == 2U);
  CHECK(rgb.style.fg.blue == 3U);
  const Cell bold = TermTestText::cell(emulator, {0, 3});
  CHECK(bold.style.bold);
  CHECK(bold.style.reverse);
  const Cell back = TermTestText::cell(emulator, {0, 4});
  CHECK(back.style.bg.kind == COLOR_KIND_INDEXED);
  CHECK(back.style.bg.index == 4U);
  const Cell plain = TermTestText::cell(emulator, {0, 5});
  CHECK(plain.style == Style{});
}

TEST_CASE("Emulator: a wide character takes two cells") {
  Emulator emulator(10U, 2U, 100U);
  feed(emulator,
       "\xED\x95\x9C"
       "a");  // U+D55C, then a
  const Cell wide = TermTestText::cell(emulator, {0, 0});
  CHECK(wide.ch == 0xD55CU);
  CHECK(wide.width == 2U);
  CHECK(TermTestText::cell(emulator, {0, 1}).width == 0U);
  CHECK(TermTestText::cell(emulator, {0, 2}).ch == U'a');
  CHECK(emulator.cursor().col == 3U);
}

TEST_CASE(
    "Emulator: the alternate screen has no scrollback and gives the text "
    "back") {
  Emulator emulator(10U, 3U, 100U);
  feed(emulator, "shell");
  CHECK_FALSE(emulator.altScreen());
  feed(emulator, "\x1b[?1049h");
  CHECK(emulator.altScreen());
  CHECK(row(emulator, 0).empty());
  for (uint32_t line = 0U; line < 20U; ++line) {
    feed(emulator, "vi line\r\n");
  }
  CHECK(emulator.scrollbackSize() == 0U);
  feed(emulator, "\x1b[?1049l");
  CHECK_FALSE(emulator.altScreen());
  CHECK(row(emulator, 0) == "shell");
}

TEST_CASE("Emulator: the scrollback keeps the newest lines") {
  Emulator emulator(20U, 5U, 10000U);
  for (uint32_t line = 0U; line < 10050U; ++line) {
    feed(emulator, "line " + std::to_string(line) + "\r\n");
  }
  CHECK(emulator.scrollbackSize() == 10000U);
  CHECK(row(emulator, -1) == "line 10045");
  CHECK(row(emulator, -10000) == "line 46");
  CHECK(row(emulator, 0) == "line 10046");
  CHECK(row(emulator, 3) == "line 10049");
}

TEST_CASE("Emulator: a taller screen takes lines back from the scrollback") {
  Emulator emulator(10U, 3U, 100U);
  feed(emulator, "a\r\nb\r\nc\r\nd");
  CHECK(emulator.scrollbackSize() == 1U);
  CHECK(row(emulator, 0) == "b");
  emulator.resize(10U, 5U);
  CHECK(emulator.size().rows == 5U);
  CHECK(emulator.scrollbackSize() == 0U);
  CHECK(row(emulator, 0) == "a");
  CHECK(row(emulator, 3) == "d");
}

TEST_CASE("Emulator: a shorter screen pushes lines to the scrollback") {
  Emulator emulator(10U, 4U, 100U);
  feed(emulator, "a\r\nb\r\nc\r\nd");
  emulator.resize(10U, 2U);
  CHECK(emulator.scrollbackSize() == 2U);
  CHECK(row(emulator, -2) == "a");
  CHECK(row(emulator, -1) == "b");
  CHECK(row(emulator, 0) == "c");
}

TEST_CASE("Emulator: the scrollback keeps styles and wide characters") {
  Emulator emulator(10U, 2U, 100U);
  feed(emulator,
       "\x1b[1;32m\xED\x95\x9C"
       "x\x1b[0m end\r\n\r\n\r\n");
  REQUIRE(emulator.scrollbackSize() == 2U);
  const Cell wide = TermTestText::cell(emulator, {-2, 0});
  CHECK(wide.ch == 0xD55CU);
  CHECK(wide.width == 2U);
  CHECK(wide.style.bold);
  CHECK(wide.style.fg.index == 2U);
  CHECK(TermTestText::cell(emulator, {-2, 2}).ch == U'x');
  CHECK(row(emulator, -2) ==
        "\xED\x95\x9C"
        "x end");
}

TEST_CASE("Emulator: the keys in normal and application cursor mode") {
  Emulator emulator(10U, 3U, 100U);
  CHECK(emulator.key(KEY_UP, {}) == "\x1b[A");
  CHECK(emulator.key(KEY_ENTER, {}) == "\r");
  CHECK(emulator.key(KEY_TAB, {}) == "\t");
  CHECK(emulator.key(KEY_ESCAPE, {}) == "\x1b");
  CHECK(emulator.key(KEY_BACKSPACE, {}) == "\x7f");
  CHECK(emulator.key(KEY_DELETE, {}) == "\x1b[3~");
  CHECK(emulator.key(KEY_HOME, {}) == "\x1b[H");
  CHECK(emulator.key(KEY_END, {}) == "\x1b[F");
  CHECK(emulator.key(KEY_PAGE_UP, {}) == "\x1b[5~");
  CHECK(emulator.key(KEY_PAGE_DOWN, {}) == "\x1b[6~");
  CHECK(emulator.key(KEY_F1, {}) == "\x1bOP");
  CHECK(emulator.key(KEY_F5, {}) == "\x1b[15~");
  CHECK(emulator.key(KEY_F12, {}) == "\x1b[24~");
  feed(emulator, "\x1b[?1h");
  CHECK(emulator.key(KEY_UP, {}) == "\x1bOA");
  feed(emulator, "\x1b[?1l");
  CHECK(emulator.key(KEY_UP, {}) == "\x1b[A");
}

TEST_CASE("Emulator: text, control letters and alt") {
  Emulator emulator(10U, 3U, 100U);
  CHECK(emulator.text("ls") == "ls");
  CHECK(emulator.text("\xED\x95\x9C") == "\xED\x95\x9C");
  CHECK(emulator.text("c", Mods{false, false, true}) == "\x03");
  CHECK(emulator.text("d", Mods{false, false, true}) == "\x04");
  CHECK(emulator.text("x", Mods{false, true, false}) == "\x1bx");
}

TEST_CASE(
    "Emulator: paste is plain, or marked when the shell asked for marks") {
  Emulator emulator(10U, 3U, 100U);
  CHECK(emulator.paste("a\nb") == "a\rb");
  CHECK(emulator.paste("a\r\nb") == "a\rb");
  feed(emulator, "\x1b[?2004h");
  CHECK(emulator.paste("ls -la\n") == "\x1b[200~ls -la\r\x1b[201~");
  feed(emulator, "\x1b[?2004l");
  CHECK(emulator.paste("x") == "x");
}

TEST_CASE("Emulator: the answer to a question about the cursor") {
  Emulator emulator(10U, 3U, 100U);
  feed(emulator, "ab\x1b[6n");
  CHECK(emulator.takeAnswers() == "\x1b[1;3R");
  CHECK(emulator.takeAnswers().empty());
}

TEST_CASE("Emulator: a key does not take the answers that wait") {
  Emulator emulator(10U, 3U, 100U);
  feed(emulator, "\x1b[6n");
  CHECK(emulator.key(KEY_UP, {}) == "\x1b[A");
  CHECK(emulator.takeAnswers() == "\x1b[1;1R");
}

TEST_CASE("Emulator: a note stands between two pieces of output") {
  Emulator emulator(40U, 6U, 100U);
  feed(emulator, "abc\x1b[1m");
  emulator.note("The shell ended (exit code 0)", false);
  feed(emulator, "z");
  CHECK(row(emulator, 0) == "abc");
  CHECK(row(emulator, 1) == "The shell ended (exit code 0)");
  CHECK(row(emulator, 2) == "z");
  CHECK(TermTestText::cell(emulator, {1, 0}).style.fg.index == 8U);
  // The style of the shell's text is back after the note.
  CHECK(TermTestText::cell(emulator, {2, 0}).style.bold);
  CHECK(TermTestText::cell(emulator, {2, 0}).style.fg.kind ==
        COLOR_KIND_DEFAULT);
}

TEST_CASE("Emulator: a note of an error is red") {
  Emulator emulator(40U, 4U, 100U);
  emulator.note("It broke", true);
  CHECK(TermTestText::cell(emulator, {1, 0}).style.fg.index == 1U);
}

TEST_CASE("Emulator: reset clears the screen and the scrollback") {
  Emulator emulator(10U, 2U, 100U);
  feed(emulator, "a\r\nb\r\nc");
  REQUIRE(emulator.scrollbackSize() > 0U);
  emulator.reset();
  CHECK(emulator.scrollbackSize() == 0U);
  CHECK(row(emulator, 0).empty());
  CHECK(emulator.cursor().row == 0U);
  CHECK(emulator.size().cols == 10U);
}

TEST_CASE("Emulator: a command that clears the scrollback does") {
  Emulator emulator(10U, 2U, 100U);
  feed(emulator, "a\r\nb\r\nc");
  REQUIRE(emulator.scrollbackSize() > 0U);
  feed(emulator, "\x1b[3J");
  CHECK(emulator.scrollbackSize() == 0U);
}

TEST_CASE("Emulator: the cursor can be hidden") {
  Emulator emulator(10U, 2U, 100U);
  CHECK(emulator.cursor().visible);
  feed(emulator, "\x1b[?25l");
  CHECK_FALSE(emulator.cursor().visible);
}

// Not a test of behavior: it prints how fast the emulator takes colored log
// lines, for the limit of what one frame feeds.
TEST_CASE("Emulator: throughput on colored log lines") {
#ifdef NDEBUG
  constexpr size_t TOTAL = size_t{10} * 1024U * 1024U;
#else
  constexpr size_t TOTAL = size_t{1} * 1024U * 1024U;
#endif
  const std::string line =
      "\x1b[32m2026-12-20 10:11:12.345\x1b[0m \x1b[1;33mW\x1b[0m "
      "ActivityManager: Slow operation: 120ms so far, now at "
      "\x1b[36mstartProcess\x1b[0m pid=1234 uid=10056 \x1b[31merror\x1b[0m\r\n";
  std::string block;
  while (block.size() < size_t{64} * 1024U) {
    block += line;
  }
  Emulator emulator(120U, 40U, 10000U);
  size_t fed = 0U;
  const auto start = std::chrono::steady_clock::now();
  while (fed < TOTAL) {
    feed(emulator, block);
    fed += block.size();
  }
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - start;
  const double speed =
      static_cast<double>(fed) / (1024.0 * 1024.0) / took.count();
  std::cerr << "libvterm throughput: " << speed << " MB/s ("
            << static_cast<double>(fed) / (1024.0 * 1024.0) << " MB in "
            << took.count() << " s)\n";
  // No limit on the speed: a sanitizer build is many times slower. Each line
  // but the 39 still on the screen goes to the scrollback, up to its limit.
  const size_t lines = fed / line.size();
  CHECK(emulator.scrollbackSize() == std::min<size_t>(lines - 39U, 10000U));
}

TEST_CASE("Emulator: the cursor ends after a prompt that the device sent") {
  Emulator emulator(135U, 40U, 100U);
  feed(emulator, "emulator_car64_arm64:/ # ");
  feed(emulator, "echo abcdefghijklmnopqrstuvwxyz0123456789\r\r\n");
  feed(emulator,
       "abcdefghijklmnopqrstuvwxyz0123456789\r\nemulator_car64_arm64:/ # ");
  CHECK(emulator.cursor().row == 2U);
  CHECK(emulator.cursor().col == 25U);
}

}  // namespace iv::terminal
