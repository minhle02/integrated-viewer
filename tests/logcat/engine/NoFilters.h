#pragma once

#include "iv/logcat/core/FilterEvaluator.h"

namespace iv::logcat {

// An evaluator of no filters, which shows every line that parses.
inline FilterEvaluator noFilters() {
  return FilterEvaluator::create(FilterSet{}).value();
}

}  // namespace iv::logcat
