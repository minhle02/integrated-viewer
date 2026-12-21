// Where one capture goes on from another, found byte for byte.

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "iv/logcat/capture/JoinFinder.h"

namespace iv::logcat {
namespace {

std::span<const std::byte> bytesOf(const std::string_view i_text) {
  return std::as_bytes(std::span(i_text));
}

std::string textOf(const std::span<const std::byte> i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

constexpr std::string_view LINE =
    "12-21 20:41:19.101  1748  1748 D EMDLOGGER1: ccb_init_cond\n";

TEST_CASE("The dividers of logcat are told apart from lines") {
  CHECK(JoinFinder::isDivider(bytesOf("--------- beginning of main\n")));
  CHECK(JoinFinder::isDivider(bytesOf("--------- switch to system\n")));
  CHECK_FALSE(JoinFinder::isDivider(bytesOf(LINE)));
  CHECK_FALSE(JoinFinder::isDivider(bytesOf("---------x\n")));
  CHECK_FALSE(JoinFinder::isDivider(bytesOf("---")));
}

TEST_CASE("The first line skips dividers, and needs a whole line") {
  const std::string lines =
      std::string("--------- beginning of main\n") + std::string(LINE) + "x\n";
  CHECK(textOf(JoinFinder::firstLine(bytesOf(lines))) == LINE);
  CHECK(
      JoinFinder::firstLine(bytesOf("--------- beginning of main\n")).empty());
  CHECK(JoinFinder::firstLine(bytesOf("")).empty());
  CHECK(JoinFinder::firstLine(bytesOf("no end")).empty());
}

TEST_CASE("A line is found only where a line starts") {
  const auto line = bytesOf(LINE);
  // At the very start of the capture.
  CHECK(JoinFinder::lastAt(line, bytesOf(LINE), 0U) == 0U);
  // After another line.
  const std::string two = std::string("a\n") + std::string(LINE);
  CHECK(JoinFinder::lastAt(line, bytesOf(two), 0U) == 2U);
  // Inside another line it is not a match.
  const std::string inside = std::string("a") + std::string(LINE);
  CHECK_FALSE(JoinFinder::lastAt(line, bytesOf(inside), 0U).has_value());
  // Without its end it is not whole yet.
  const std::string cut(LINE.substr(0U, LINE.size() - 1U));
  CHECK_FALSE(JoinFinder::lastAt(line, bytesOf(cut), 0U).has_value());
}

TEST_CASE("The last of two copies is found, at its place in the capture") {
  const auto line = bytesOf(LINE);
  const std::string text =
      std::string(LINE) + "b\n" + std::string(LINE) + "c\n";
  CHECK(JoinFinder::lastAt(line, bytesOf(text), 0U) == LINE.size() + 2U);
  // The same, as a piece from offset 100 of a capture.
  CHECK(JoinFinder::lastAt(line, bytesOf(text), 100U) ==
        uint64_t{100U} + LINE.size() + 2U);
}

TEST_CASE("A piece that does not start at 0 needs the byte before a line") {
  const auto line = bytesOf(LINE);
  // The piece starts with the line, but who knows what was before it.
  CHECK_FALSE(JoinFinder::lastAt(line, bytesOf(LINE), 5U).has_value());
  // With the '\n' before it, it is a line start.
  const std::string after = std::string("\n") + std::string(LINE);
  CHECK(JoinFinder::lastAt(line, bytesOf(after), 5U) == 6U);
}

}  // namespace
}  // namespace iv::logcat
