#pragma once

#include <cstddef>
#include <cstdint>

namespace iv::base {

// How a read that may wait for data came out.
enum ReadState : uint8_t {
  READ_STATE_DATA = 0,
  READ_STATE_TIMEOUT,  // nothing came in time
  READ_STATE_END,      // nothing will come any more
  READ_STATE_MAX,
};

struct ReadResult {
  ReadState state = READ_STATE_DATA;
  size_t size = 0U;  // bytes read, with READ_STATE_DATA
};

}  // namespace iv::base
