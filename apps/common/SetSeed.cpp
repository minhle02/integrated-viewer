#include "SetSeed.h"

#include <cstdint>
#include <limits>
#include <random>

namespace iv::apps {

logcat::SetId SetSeed::make() {
  std::random_device device;
  // 0 is no set and 1 the first one. Room is left to count up from the seed.
  std::uniform_int_distribution<uint32_t> seeds(
      2U, std::numeric_limits<uint32_t>::max() / 2U);
  return seeds(device);
}

}  // namespace iv::apps
