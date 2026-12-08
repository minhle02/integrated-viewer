#pragma once

#include <expected>

#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/RequestError.h"

namespace iv::logcat {

// What a request is checked for in itself, before it reaches an engine: the
// engine on this thread, or one at the other end of a connection.
class RequestCheck {
 public:
  // Files to open, a fetch of 1 to 10,000 rows of a panel there is, a copy of
  // as many rows in order, a device to stream from, and a layer that is right.
  static std::expected<void, RequestError> check(const Request& i_request);

 private:
  // The layer must be one there is, its filters must compile, and each enabled
  // filter must have a condition: one without would match every line. It must
  // have no color filter: colors are the app's. A search has no empty pattern.
  static std::expected<void, RequestError> checkLayer(const SetLayer& i_set);
};

}  // namespace iv::logcat
