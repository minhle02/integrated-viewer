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

  // Posts a request to the looper, or says why it is wrong in itself, as
  // RequestCheck does. Does not wait for it to be handled.
  std::expected<void, RequestError> post(Request i_request);

 private:
  Looper& m_looper;
};

}  // namespace iv::logcat
