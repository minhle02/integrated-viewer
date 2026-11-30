#pragma once

#include <cstdint>
#include <filesystem>
#include <variant>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/engine/LineId.h"

namespace iv::logcat {

// Closes what is open and loads these files. They are in time order, oldest
// first.
struct OpenFiles {
  std::vector<std::filesystem::path> paths;
};

// Asks for rows to show.
struct FetchRows {
  std::variant<uint64_t, LineId> start;  // a row number, or a line
  uint32_t count = 0U;
};

// Closes what is open.
struct CloseSession {};

// Shows only what these filters let through, from now on. What is open is read
// again. They also apply to what is opened later.
struct SetFilters {
  FilterSet filters;
};

// What the app can ask of the engine.
using Request = std::variant<OpenFiles, FetchRows, CloseSession, SetFilters>;

}  // namespace iv::logcat
