#pragma once

#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// What is known of the lines of a block without reading them: what
// FilterEvaluator::mayPass looks at.
struct BlockSummary {
  LevelMask levels = 0U;  // a bit for each level its lines have

  bool operator==(const BlockSummary&) const = default;
};

}  // namespace iv::logcat
