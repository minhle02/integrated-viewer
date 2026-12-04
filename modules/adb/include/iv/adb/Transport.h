#pragma once

#include <expected>
#include <memory>

#include "iv/adb/Stream.h"
#include "iv/base/Error.h"

namespace iv::adb {

// A way to the adb server. Any thread may open a stream.
class Transport {
 public:
  virtual ~Transport() = default;

  // A new connection to the server. It fails if the server cannot be reached.
  virtual std::expected<std::unique_ptr<Stream>, base::Error> open() = 0;
};

}  // namespace iv::adb
