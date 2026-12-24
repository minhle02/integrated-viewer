#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>

#include "iv/ui/UserColor.h"

namespace iv::ui {
namespace {

TEST_CASE("A true color is named by its hue, the others by the shade too") {
  REQUIRE(UserColors::name({USER_HUE_BLUE, USER_SHADE_TRUE}) == "blue");
  REQUIRE(UserColors::name({USER_HUE_BLUE, USER_SHADE_LIGHTER}) ==
          "blue-lighter");
  REQUIRE(UserColors::name({USER_HUE_MAGENTA, USER_SHADE_DARKEST}) ==
          "magenta-darkest");
}

TEST_CASE("Every user color is found again by its name") {
  for (uint8_t shade = 0U; shade < USER_SHADE_MAX; ++shade) {
    for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
      const UserColor color{static_cast<UserHue>(hue),
                            static_cast<UserShade>(shade)};
      REQUIRE(UserColors::find(UserColors::name(color)) == color);
    }
  }
}

TEST_CASE("Other text is no user color") {
  for (const char* const text :
       {"", "blue-", "-lighter", "blue-true", "Blue", "teal", "olive",
        "blue-lighter-lighter", "blue lighter"}) {
    INFO(text);
    REQUIRE_FALSE(UserColors::find(text));
  }
}

TEST_CASE("The styles have names") {
  REQUIRE(UserColors::styleName(USER_COLOR_STYLE_TEXT) == "text");
  REQUIRE(UserColors::styleName(USER_COLOR_STYLE_HIGHLIGHT) == "highlight");
  REQUIRE(UserColors::findStyle("text") == USER_COLOR_STYLE_TEXT);
  REQUIRE(UserColors::findStyle("highlight") == USER_COLOR_STYLE_HIGHLIGHT);
  REQUIRE_FALSE(UserColors::findStyle("Highlight"));
  REQUIRE_FALSE(UserColors::findStyle(""));
}

TEST_CASE("Each old mark has a user color in its place") {
  const auto of = [](const MarkColor i_mark) {
    return UserColors::fromMark(i_mark);
  };
  REQUIRE(of(MARK_COLOR_RED) == UserColor{USER_HUE_RED, USER_SHADE_TRUE});
  REQUIRE(of(MARK_COLOR_ORANGE) ==
          UserColor{USER_HUE_ORANGE, USER_SHADE_TRUE});
  REQUIRE(of(MARK_COLOR_YELLOW) ==
          UserColor{USER_HUE_YELLOW, USER_SHADE_TRUE});
  REQUIRE(of(MARK_COLOR_OLIVE) ==
          UserColor{USER_HUE_YELLOW, USER_SHADE_DARKER});
  REQUIRE(of(MARK_COLOR_GREEN) == UserColor{USER_HUE_GREEN, USER_SHADE_TRUE});
  REQUIRE(of(MARK_COLOR_TEAL) == UserColor{USER_HUE_CYAN, USER_SHADE_DARKER});
  REQUIRE(of(MARK_COLOR_BLUE) == UserColor{USER_HUE_BLUE, USER_SHADE_TRUE});
  REQUIRE(of(MARK_COLOR_VIOLET) ==
          UserColor{USER_HUE_PURPLE, USER_SHADE_TRUE});
  REQUIRE(of(MARK_COLOR_PINK) ==
          UserColor{USER_HUE_MAGENTA, USER_SHADE_LIGHTER});
  REQUIRE(of(MARK_COLOR_BROWN) ==
          UserColor{USER_HUE_ORANGE, USER_SHADE_DARKEST});
}

}  // namespace
}  // namespace iv::ui
