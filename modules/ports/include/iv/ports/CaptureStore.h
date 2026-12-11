#pragma once

#include <expected>
#include <memory>

#include "iv/base/Error.h"
#include "iv/ports/TempFile.h"

namespace iv::ports {

// Where the logs of streams are written. A file made here is opened through a
// FileSystem, as {VOLUME_ID_CAPTURES, its path}. Any thread may call it.
class CaptureStore {
 public:
  virtual ~CaptureStore() = default;

  // A new, empty file, named after the time it is made.
  virtual std::expected<std::unique_ptr<TempFile>, base::Error> create() = 0;
};

}  // namespace iv::ports
