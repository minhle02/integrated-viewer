#pragma once

#include <expected>

#include "Looper.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/RequestError.h"

namespace iv::logcat {

// Where the app's requests enter the engine.
class InputManager {
 public:
  // i_looper must outlive this object.
  explicit InputManager(Looper& i_looper);

  // Posts a request to the looper, or says why it is wrong in itself. Does not
  // wait for it to be handled.
  std::expected<void, RequestError> post(Request i_request);

 private:
  // The layer must be one there is, its filters must compile, and each enabled
  // filter must have a condition: one without would match every line. It must
  // have no color filter: colors are the app's. A search has no empty pattern.
  static std::expected<void, RequestError> check(const SetLayer& i_set);

  Looper& m_looper;
};

}  // namespace iv::logcat
