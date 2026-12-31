#pragma once

#include "iv/logcat/app/filters/FiltersState.h"

namespace iv::apps {

// Where the IDs of new filter sets start in one run. It is random, so that two
// windows of one profile do not give two sets one ID.
class SetSeed {
 public:
  static logcat::SetId make();
};

}  // namespace iv::apps
