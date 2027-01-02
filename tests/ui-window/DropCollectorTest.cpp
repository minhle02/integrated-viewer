#include <catch2/catch_test_macros.hpp>

#include "DropCollector.h"
#include "support/Required.h"

namespace iv::ui {

TEST_CASE("DropCollector: one drop has each path, and the last place") {
  DropCollector drag;
  CHECK_FALSE(drag.dragAt());
  drag.begin();
  drag.move({1.0F, 2.0F});
  drag.move({30.0F, 40.0F});
  CHECK(testsupport::Required::of(drag.dragAt()).x == 30.0F);
  drag.add("b.log");
  drag.add("a.log");
  const WindowDrop drop = drag.complete();
  CHECK(drop.at.x == 30.0F);
  CHECK(drop.at.y == 40.0F);
  CHECK(drop.paths == std::vector<std::filesystem::path>{"b.log", "a.log"});
  CHECK_FALSE(drag.dragAt());

  SECTION("the next drop does not have them") {
    drag.begin();
    drag.move({5.0F, 6.0F});
    drag.add("c.log");
    CHECK(drag.complete().paths == std::vector<std::filesystem::path>{"c.log"});
  }
  SECTION("a drag that leaves the window has no path") {
    drag.begin();
    drag.move({5.0F, 6.0F});
    CHECK(drag.complete().paths.empty());
    CHECK_FALSE(drag.dragAt());
  }
}

}  // namespace iv::ui
