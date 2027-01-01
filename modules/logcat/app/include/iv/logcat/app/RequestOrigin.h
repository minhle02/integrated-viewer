#pragma once

#include <cstdint>

namespace iv::logcat {

// Who a request is from, and so who hears whether the engine took it.
enum RequestOrigin : uint8_t {
  // The app itself, which sends only what is taken: nothing is sent back.
  REQUEST_ORIGIN_APP = 0,
  REQUEST_ORIGIN_FILTERS,
  REQUEST_ORIGIN_SEARCH,
  REQUEST_ORIGIN_TIME,
  REQUEST_ORIGIN_MAX,
};

}  // namespace iv::logcat
