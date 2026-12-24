#include <catch2/catch_test_macros.hpp>

#include "iv/integrated/app/IntegratedUpdate.h"

namespace iv::integrated {

TEST_CASE("IntegratedUpdate: PagePicked sets the page") {
  const auto step = IntegratedUpdate::apply({}, PagePicked{PAGE_LOGCAT});
  CHECK(step.state.page == PAGE_LOGCAT);
  CHECK(step.out.empty());
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_INTEGRATED})
            .state.page == PAGE_INTEGRATED);
  // A page that is not there changes nothing.
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_MAX}).state.page ==
        PAGE_LOGCAT);
}

}  // namespace iv::integrated
