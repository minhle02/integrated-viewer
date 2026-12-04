#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace iv::platform {

// What the files of a TempFileStore are called: <prefix>-<ns>.log, where <ns>
// is the time the file was made, in nanoseconds since 1970, so that the names
// sort in time order.
class TempFileName {
 public:
  static std::string make(const std::string_view i_prefix,
                          const int64_t i_time);

  // Whether a store with this prefix could have given a file this name.
  static bool isOwn(const std::string_view i_prefix,
                    const std::string_view i_name);
};

}  // namespace iv::platform
