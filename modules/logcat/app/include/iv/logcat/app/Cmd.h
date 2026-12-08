#pragma once

#include <filesystem>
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
// Let the user choose a folder.
struct ChooseFolder {};
// List a folder.
struct ListFolder {
  std::filesystem::path path;
};
// Delete a folder of caches.
struct DeleteFolder {
  std::filesystem::path path;
};
struct SetClipboard {
  std::string text;
};

using Cmd = std::variant<PostRequest, ChooseFiles, ChooseFolder, ListFolder,
                         DeleteFolder, SetClipboard>;

}  // namespace iv::logcat
