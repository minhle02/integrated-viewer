#include <catch2/catch_test_macros.hpp>

#include "iv/kvstorage/Names.h"

namespace iv::kvstorage {
namespace {

TEST_CASE("Names: a section is lowercase letters, digits, '.' and '-'") {
  CHECK(Names::isSection("logcat"));
  CHECK(Names::isSection("logcat.filters"));
  CHECK(Names::isSection("logcat.ui-2"));
  CHECK_FALSE(Names::isSection(""));
  CHECK_FALSE(Names::isSection("Logcat"));
  CHECK_FALSE(Names::isSection("a_b"));
  CHECK_FALSE(Names::isSection("a b"));
  CHECK_FALSE(Names::isSection("a/b"));
  CHECK_FALSE(Names::isSection("a\\b"));
  CHECK_FALSE(Names::isSection(".a"));
  CHECK_FALSE(Names::isSection("a."));
  CHECK_FALSE(Names::isSection("a..b"));
  CHECK_FALSE(Names::isSection(".."));
}

TEST_CASE("Names: a section cannot end in .bad") {
  CHECK_FALSE(Names::isSection("logcat.bad"));
  CHECK(Names::isSection("logcat.badge"));
}

TEST_CASE("Names: a key is letters, digits, '_' and '-'") {
  CHECK(Names::isKey("wrapLines"));
  CHECK(Names::isKey("column-widths_2"));
  CHECK_FALSE(Names::isKey(""));
  CHECK_FALSE(Names::isKey("a b"));
  CHECK_FALSE(Names::isKey("a.b"));
  CHECK_FALSE(Names::isKey("a=b"));
}

}  // namespace
}  // namespace iv::kvstorage
