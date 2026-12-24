// The name of the window and of the tab.

#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>

#include "WindowTitle.h"

namespace iv::apps {

TEST_CASE("WindowTitle: the title comes before the name of the app") {
  CHECK(WindowTitle::of("AAOS-48213", "Integrated Viewer") ==
        "AAOS-48213 — Integrated Viewer");
}

TEST_CASE("WindowTitle: with no title, or an empty one, the app's name") {
  CHECK(WindowTitle::of(std::nullopt, "Integrated Viewer") ==
        "Integrated Viewer");
  CHECK(WindowTitle::of(std::string(), "Integrated Viewer") ==
        "Integrated Viewer");
}

}  // namespace iv::apps
