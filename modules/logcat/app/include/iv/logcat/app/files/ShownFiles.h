#pragma once

#include <span>

#include "iv/logcat/app/files/FilesState.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// The files that the lines of the log are in, by LineId::segment.
class ShownFiles {
 public:
  // A stream is one file.
  static std::span<const ports::FileRef> of(const StreamState& i_stream,
                                            const FilesState& i_files) {
    return StreamUpdate::isShown(i_stream)
               ? std::span<const ports::FileRef>(&i_stream.file, 1U)
               : std::span<const ports::FileRef>(i_files.open);
  }
};

}  // namespace iv::logcat
