#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/FilterEvaluator.h"

namespace iv::logcat {

// What a block is read into, and the compiled filters of whoever checks it. It
// is lent to one task at a time, so the evaluators are never used by two
// threads at once.
struct ReadBuffer {
  // The filters of a layer as they were when compiled.
  struct CompiledLayer {
    uint64_t version = 0U;
    FilterEvaluator evaluator;
  };

  std::vector<std::byte> bytes;
  // Compiled by the first block checked, and again when a layer's version is
  // another.
  std::array<std::optional<CompiledLayer>, LAYER_MAX> layers;
};

}  // namespace iv::logcat
