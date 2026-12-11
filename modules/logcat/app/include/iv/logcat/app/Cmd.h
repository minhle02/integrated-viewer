#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/Request.h"
#include "iv/logcat/app/RequestOrigin.h"
#include "iv/logcat/app/volumes/FolderRef.h"
#include "iv/logcat/app/volumes/VolumeFiles.h"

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
  FolderRef folder;
};
// Delete a folder of caches.
struct DeleteFolder {
  FolderRef folder;
};
// Let the user name a file to write.
struct ChooseSaveFile {
  std::string suggestedName;
};
// Write the content of these files, one after the other, to a file, or to a
// download of that name.
struct SaveFiles {
  VolumeFiles sources;
  std::filesystem::path destination;
};
// Delete these files.
struct DeleteFiles {
  VolumeFiles files;
};
struct SetClipboard {
  std::string text;
};
// Stream the log of this device.
struct StartStream {
  std::string serial;
  uint64_t ticket = 0U;  // what the stream's news is told with
};
// End the stream. What it brought stays.
struct StopStream {};
// Try to reach the devices again.
struct RetryDevices {};

using Cmd = std::variant<PostRequest, ChooseFiles, ChooseFolder, ListFolder,
                         DeleteFolder, DeleteFiles, ChooseSaveFile, SaveFiles,
                         SetClipboard, StartStream, StopStream, RetryDevices>;

}  // namespace iv::logcat
