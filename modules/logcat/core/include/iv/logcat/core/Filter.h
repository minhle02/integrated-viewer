#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TextMatch.h"

// What the user filters by. The rules are in
// docs/features/engine-filters/INTENT.md.

namespace iv::logcat {

// One bit per LogLevel, at the position of its value: 1 << LOG_LEVEL_ERROR.
using LevelMask = uint8_t;
static_assert(LOG_LEVEL_MAX <= 8, "LevelMask has too few bits");

// The lists of filters a line passes one after the other: a line passes a layer
// only if it passed every layer below it. An empty layer lets every line
// through. Layers 4 and 5 are added when something needs them.
enum Layer : uint8_t {
  LAYER_FILTERS = 0,  // the enabled positive and negative filters of the list
  LAYER_QUICK,        // the quick filter, as one positive filter
  LAYER_SEARCH,       // the search, as one positive filter on the whole line
  LAYER_MAX,
};

// Conditions on a line. A line matches if it matches all that are given.
struct Predicate {
  LevelMask levels = 0U;  // no bit set: any level
  std::optional<TextMatch> pid;
  std::optional<TextMatch> tid;
  std::optional<TextMatch> tag;
  std::optional<TextMatch> message;
  // The search line: the fields joined by one space, with a ':' after the tag
  // and no padding, as LogLineReconstructor builds it.
  std::optional<TextMatch> line;
  bool operator==(const Predicate&) const = default;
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
  bool operator==(const Filter&) const = default;
};

struct FilterSet {
  std::vector<Filter> filters;  // in the user's order
  Predicate quick;              // the column filters, which narrow further
};

}  // namespace iv::logcat
