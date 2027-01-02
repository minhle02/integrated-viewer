#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/kvstorage/SettingKey.h"
#include "iv/kvstorage/Value.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/app/RequestOrigin.h"
#include "iv/logcat/app/explorer/SourceEntry.h"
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
// Let a source, such as one of a plugin, save files in its own way, and send
// SourceSaveChanged as it goes.
struct SaveSource {
  SourceFiles files;
};
// Show files of a source, with SourceOpened.
struct OpenSource {
  SourceFiles files;
};
// End a source, with what was downloaded for it.
struct RemoveSource {
  uint64_t source = 0U;
};
// Delete these files.
struct DeleteFiles {
  VolumeFiles files;
};
struct SetClipboard {
  std::string text;
};
// Keep a setting. Its section is "<module>.<name>", such as "logcat.ui".
struct PutSetting {
  kvstorage::SettingKey setting;
  kvstorage::Value value;
};
// Keep the version of a section, which is the line "version" of its file.
struct PutVersion {
  std::string section;
  int64_t version = 0;
};
// Forget a setting.
struct RemoveSetting {
  kvstorage::SettingKey setting;
};
// Open a new window of the app with this fork ticket (ForkTicket::encode).
struct OpenWindow {
  std::string ticket;
};
using Cmd = std::variant<PostRequest, ChooseFiles, ChooseFolder, ListFolder,
                         DeleteFolder, DeleteFiles, ChooseSaveFile, SaveFiles,
                         SaveSource, OpenSource, RemoveSource, SetClipboard,
                         StartStream, StopStream, RetryDevices, PutSetting,
                         PutVersion, RemoveSetting, OpenWindow>;

}  // namespace iv::logcat
