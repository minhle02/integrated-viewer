#pragma once

#include <string>
#include <variant>

#include "iv/logcat/app/RequestOrigin.h"
#include "iv/logcat/engine/Request.h"

// What the app wants done, as data. LogcatEffects does it.

namespace iv::logcat {

// A request to the engine.
struct PostRequest {
  Request request;
  RequestOrigin origin = REQUEST_ORIGIN_APP;
  // Whether the engine starts a load if it takes it. The answer repeats this.
  bool startsLoad = false;
};
// Let the user choose files.
struct ChooseFiles {};
struct SetClipboard {
  std::string text;
};

using Cmd = std::variant<PostRequest, ChooseFiles, SetClipboard>;

}  // namespace iv::logcat
