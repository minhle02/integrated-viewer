#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <vector>

#include "iv/base/Error.h"

namespace iv::platform {

// Puts the content of files into one. Not for the web. Any thread may call it,
// and it waits for the disk.
class FileConcat {
 public:
  // Writes the sources one after the other to i_destination, and gives the
  // bytes written. The file is made beside it under another name and renamed at
  // the end, so a failure leaves what was there as it was. A source that is the
  // destination is refused, as writing would lose it. A source that grows
  // while it is read is copied as far as its end when read.
  static std::expected<uint64_t, base::Error> write(
      const std::vector<std::filesystem::path>& i_sources,
      const std::filesystem::path& i_destination);
};

}  // namespace iv::platform
