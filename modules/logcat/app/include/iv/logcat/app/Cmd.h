#pragma once

#include <string>
#include <variant>

#include "iv/logcat/api/Request.h"
#include "iv/logcat/app/RequestOrigin.h"

// What the app wants done, as data. LogcatEffects does it.

namespace iv::logcat {

// A request to the engine.
struct PostRequest {
  Request request;
  RequestOrigin origin = REQUEST_ORIGIN_APP;
};
// Let the user choose files.
struct ChooseFiles {};
struct SetClipboard {
  std::string text;
};

using Cmd = std::variant<PostRequest, ChooseFiles, SetClipboard>;

}  // namespace iv::logcat
