#include <catch2/catch_test_macros.hpp>

#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/core/KeyNames.h"

namespace iv::plugin {

TEST_CASE("KeyNames: names are Android's, with no prefix") {
  CHECK(KeyNames::codeOf("VOLUME_UP") == 24U);
  CHECK(KeyNames::codeOf("DPAD_CENTER") == 23U);
  CHECK(KeyNames::codeOf("ALL_APPS") == 284U);
  CHECK(KeyNames::codeOf("SYSTEM_NAVIGATION_UP") == 280U);
  CHECK(KeyNames::codeOf("DPAD_UP_LEFT") == 268U);
  CHECK(KeyNames::codeOf("BACK") == 4U);
  CHECK(KeyNames::codeOf("A") == 29U);
  CHECK(KeyNames::codeOf("0") == 7U);
}

TEST_CASE("KeyNames: a wrong name has no code") {
  CHECK_FALSE(KeyNames::codeOf("KEYCODE_BACK").has_value());
  CHECK_FALSE(KeyNames::codeOf("volume_up").has_value());
  CHECK_FALSE(KeyNames::codeOf("").has_value());
}

TEST_CASE("IconNames: names are Lucide's") {
  CHECK(IconNames::codepointOf("volume-2") == 0xE1ABU);
  CHECK(IconNames::codepointOf("panel-left") == 0xE12AU);
  CHECK(IconNames::codepointOf("layout-grid") == 0xE0FFU);
  CHECK_FALSE(IconNames::codepointOf("volume-3").has_value());
  CHECK_FALSE(IconNames::codepointOf("").has_value());
}

TEST_CASE("IconNames: the glyph is the code point as UTF-8") {
  // The same bytes as ICON_CHEVRON_DOWN of the UI kit.
  CHECK(IconNames::glyphOf("chevron-down") == std::string("\xee\x81\xad"));
  CHECK(IconNames::glyphOf("search") == std::string("\xee\x85\x91"));
  CHECK_FALSE(IconNames::glyphOf("nope").has_value());
}

}  // namespace iv::plugin
