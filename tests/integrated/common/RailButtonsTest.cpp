// The buttons of a site as the rail shows them.

#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "RailButtons.h"
#include "iv/plugin/core/IconNames.h"
#include "support/Required.h"

namespace iv::apps {

TEST_CASE("RailButtons: a Lucide name gives that icon, and the title stays") {
  const std::vector<platform::NavButton> site{{1U, "house", "Home"},
                                              {2U, "volume-2", "Sound"}};
  const auto buttons = RailButtons::of(site);
  REQUIRE(buttons.size() == 2U);
  CHECK(buttons[0].icon == plugin::IconNames::glyphOf("house"));
  CHECK(buttons[0].title == "Home");
  CHECK(buttons[1].icon == plugin::IconNames::glyphOf("volume-2"));
  CHECK(buttons[1].title == "Sound");
}

TEST_CASE("RailButtons: a name that is not Lucide's gives the unknown icon") {
  const std::vector<platform::NavButton> site{
      {1U, "no-such-icon", "A"}, {2U, "", "B"}, {3U, "House", "C"}};
  const auto buttons = RailButtons::of(site);
  REQUIRE(buttons.size() == 3U);
  const auto unknown = plugin::IconNames::glyphOf(RailButtons::UNKNOWN_ICON);
  REQUIRE(unknown.has_value());
  for (const auto& button : buttons) {
    CHECK(button.icon == testsupport::Required::of(unknown));
  }
}

TEST_CASE("RailButtons: no buttons give none") {
  CHECK(RailButtons::of({}).empty());
}

}  // namespace iv::apps
