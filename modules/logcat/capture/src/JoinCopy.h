#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "iv/base/Error.h"
#include "iv/ports/FileRef.h"
#include "iv/ports/TempFile.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// The file work of a stream that joins another capture. It blocks, so it runs
// in the tasks of the file worker.
class JoinCopy {
 public:
  // Where the stream's first line, i_line, starts in the other capture, or
  // nothing. Looks only at what it has not looked at yet: o_seen is how far
  // that is.
  static std::optional<uint64_t> lookFor(ports::TempFileStore& o_store,
                                         const ports::FileRef& i_from,
                                         std::span<const std::byte> i_line,
                                         uint64_t& o_seen);

  // Appends the first i_end bytes of the other capture to o_file, or all of
  // its whole lines if i_end is nothing, and adds what it wrote to o_written.
  // False if it could not be read, or not all of it, as when it is gone; an
  // error only if o_file cannot be written.
  static std::expected<bool, base::Error> copy(ports::TempFileStore& o_store,
                                               const ports::FileRef& i_from,
                                               std::optional<uint64_t> i_end,
                                               ports::TempFile& o_file,
                                               uint64_t& o_written);
};

}  // namespace iv::logcat
