#pragma once

#include <expected>

#include "iv/base/Error.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/Request.h"

namespace iv::logcat {

// Where the app's requests enter the engine.
class InputManager {
 public:
  // i_looper must outlive this object.
  explicit InputManager(Looper& i_looper);

  // Posts a request to the looper, or says why it is wrong in itself. Does not
  // wait for it to be handled.
  std::expected<void, base::Error> post(Request i_request);

 private:
  Looper& m_looper;
};

}  // namespace iv::logcat
