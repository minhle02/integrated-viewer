#pragma once

#include <filesystem>
#include <string>
#include <variant>
#include <vector>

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
// Let the user name a file to write.
struct ChooseSaveFile {
  std::string suggestedName;
};
// Write the content of these files, one after the other, to a file.
struct SaveFiles {
  std::vector<std::filesystem::path> sources;
  std::filesystem::path destination;
};
// Delete these captures.
struct DeleteCaptures {
  std::vector<std::filesystem::path> paths;
};
struct SetClipboard {
  std::string text;
};

using Cmd = std::variant<PostRequest, ChooseFiles, ChooseFolder, ListFolder,
                         DeleteFolder, DeleteCaptures, ChooseSaveFile, SaveFiles,
                         SetClipboard>;

}  // namespace iv::logcat
