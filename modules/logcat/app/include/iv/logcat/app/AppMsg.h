#pragma once

#include <optional>
#include <variant>
#include <vector>

#include "iv/logcat/api/Event.h"
#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/RequestOrigin.h"
#include "iv/logcat/app/bookmarks/BookmarksMsg.h"
#include "iv/logcat/app/explorer/ExplorerMsg.h"
#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/log/LogMsg.h"
#include "iv/logcat/app/save/SaveMsg.h"
#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"

// Everything that can happen to the app. A feature is added with one line here
// and one branch in AppUpdate.

namespace iv::logcat {

struct ToBookmarks {
  BookmarksMsg msg;
};
struct ToExplorer {
  ExplorerMsg msg;
};
struct ToFiles {
  FilesMsg msg;
};
struct ToFilters {
  FiltersMsg msg;
};
struct ToLog {
  LogMsg msg;
};
struct ToSave {
  SaveMsg msg;
};
struct ToSearch {
  SearchMsg msg;
};
struct ToStream {
  StreamMsg msg;
};
// The app has started, with these volumes. Sent once, before all else. With
// chooseFiles, the app acts as if the user pressed "Open files" once.
struct AppStarted {
  std::vector<VolumeSpec> volumes;
  bool chooseFiles = false;
};
struct EngineEvent {
  Event event;
};

// Whether the engine took a request, for whoever asked to hear.
struct RequestReplied {
  RequestOrigin origin = REQUEST_ORIGIN_APP;
  std::optional<RequestError> error;
};

using AppMsg =
    std::variant<AppStarted, ToBookmarks, ToExplorer, ToFiles, ToFilters, ToLog,
                 ToSave, ToSearch, ToStream, EngineEvent, RequestReplied>;

}  // namespace iv::logcat
