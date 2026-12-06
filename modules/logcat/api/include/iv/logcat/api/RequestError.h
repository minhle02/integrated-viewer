#pragma once

#include <optional>

#include "iv/base/Error.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// Why a request was rejected.
struct RequestError {
  std::optional<FilterId> filterId;  // the filter at fault, if one is
  base::Error error;
};

}  // namespace iv::logcat
