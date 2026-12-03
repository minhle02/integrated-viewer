#pragma once

#include <variant>

#include "iv/logcat/engine/Request.h"

// What the app wants done, as data. LogcatEffects does it.

namespace iv::logcat {

// A request to the engine. It must be one the engine accepts.
struct PostRequest {
  Request request;
};
// Let the user choose files.
struct ChooseFiles {};

using Cmd = std::variant<PostRequest, ChooseFiles>;

}  // namespace iv::logcat
