#pragma once

#include <cstdint>

#include "iv/logcat/app/files/FilesState.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/log/LogState.h"

namespace iv::logcat {

// Everything the app shows and decides by. The log itself stays in the engine.
struct AppState {
  FilesState files;
  FiltersState filters;
  LogState log;
  // The number of the newest load asked for or heard of. The engine numbers its
  // loads from 1, one for each request that starts one, so the app knows a
  // load's number as it asks for it, and drops what is left of earlier loads.
  uint64_t run = 0U;
};

}  // namespace iv::logcat
