#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "iv/logcat/core/LineAssembler.h"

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

TEST_CASE("LineAssembler gives whole lines, whatever the pieces are") {
  const std::string text = "one\ntwo\n\nthree\nrest";

  for (size_t size = 1U; size <= text.size(); ++size) {
    CAPTURE(size);
    LineAssembler assembler;
    std::string taken;
    for (size_t start = 0U; start < text.size(); start += size) {
      assembler.add(bytesOf(std::string_view(text).substr(start, size)));
      const std::string lines = textOf(assembler.lines());
      CHECK((lines.empty() || lines.back() == '\n'));
      taken += lines;
      assembler.takeLines();
      CHECK(assembler.lines().empty());
    }

    CHECK(taken == "one\ntwo\n\nthree\n");
    CHECK(textOf(assembler.unfinished()) == "rest");
  }
}

TEST_CASE("LineAssembler keeps lines until they are taken") {
  LineAssembler assembler;

  assembler.add(bytesOf("a\nb"));
  assembler.add(bytesOf("c"));
  CHECK(textOf(assembler.lines()) == "a\n");
  CHECK(textOf(assembler.unfinished()) == "bc");

  assembler.add(bytesOf("\nd\ne"));
  CHECK(textOf(assembler.lines()) == "a\nbc\nd\n");
  CHECK(textOf(assembler.unfinished()) == "e");

  assembler.add({});
  CHECK(textOf(assembler.lines()) == "a\nbc\nd\n");
}

}  // namespace
}  // namespace iv::logcat
