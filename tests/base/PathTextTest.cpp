#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>

#include "iv/base/PathText.h"

namespace iv::base {
namespace {

TEST_CASE("PathText: a path in Korean is the same UTF-8 both ways") {
  const std::string text = "로그/한글 😀.log";

  const std::filesystem::path path = PathText::fromUtf8(text);

  CHECK(path == std::filesystem::path(u8"로그/한글 😀.log"));
  CHECK(path.filename() == std::filesystem::path(u8"한글 😀.log"));
  CHECK(PathText::utf8(path) == text);
}

}  // namespace
}  // namespace iv::base
