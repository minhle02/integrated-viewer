#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TextMatch.h"

// What the user filters by. The rules are in docs/INTENT.md, section 5.2.

namespace iv::logcat {

// One bit per LogLevel, at the position of its value: 1 << LOG_LEVEL_ERROR.
using LevelMask = uint8_t;
static_assert(LOG_LEVEL_MAX <= 8, "LevelMask has too few bits");

// Conditions on a line. A line matches if it matches all that are given.
struct Predicate {
  LevelMask levels = 0U;       // no bit set: any level
  std::vector<uint32_t> pids;  // one of these. Empty: any
  std::vector<uint32_t> tids;  // one of these. Empty: any
  std::optional<TextMatch> tag;
  std::optional<TextMatch> message;
};

enum FilterKind : uint8_t {
  FILTER_KIND_POSITIVE = 0,
  FILTER_KIND_NEGATIVE,
  FILTER_KIND_COLOR,
  FILTER_KIND_MAX,
};

// Made by the UI, and unique within a FilterSet.
using FilterId = uint32_t;

struct Filter {
  FilterId id = 0U;
  FilterKind kind = FILTER_KIND_POSITIVE;
  bool enabled = true;
  Predicate when;
};

struct FilterSet {
  std::vector<Filter> filters;  // in the user's order
  Predicate quick;              // the column filters, which narrow further
};

}  // namespace iv::logcat
