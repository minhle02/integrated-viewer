#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Event.h"
#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/ForkTicket.h"
#include "iv/logcat/app/MaxLines.h"
#include "iv/logcat/app/RequestOrigin.h"
#include "iv/logcat/app/bookmarks/BookmarksMsg.h"
#include "iv/logcat/app/explorer/ExplorerMsg.h"
#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/log/LogMsg.h"
#include "iv/logcat/app/save/SaveMsg.h"
#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/time/TimeMsg.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"
#include "iv/ports/FileRef.h"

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
struct ToTime {
  TimeMsg msg;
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

// Open the log in a new window, which goes on from its capture.
struct NewWindowPressed {};
// The host could not open the new window, such as when a browser blocks it.
struct NewWindowFailed {
  base::Error why;
};
// This window was opened by another, with its ticket: streaming says whether
// the other window still writes the capture. Sent once, after AppStarted.
struct ForkArrived {
  ForkTicket ticket;
  bool streaming = false;
};
// This window was opened by another, but its capture cannot be checked.
struct ForkFailed {
  base::Error why;
};
// Show the log of a source, such as one that a plugin made, with no question
// to the user.
struct SourceOpened {
  uint64_t number = 0U;  // of this open: each has a greater one
  std::string title;
  std::vector<ports::FileRef> files;  // in time order, oldest first
  bool canSave = false;  // the source saves its log: see SaveSource
};
// The source of this open is gone: its log closes, if it shows.
struct SourceClosed {
  uint64_t number = 0U;
};
// The user gave a view another number of lines for each message. One that does
// not fit is dropped.
struct MaxLinesSet {
  LogViewKind view = LOG_VIEW_KIND_PAGE;
  uint32_t lines = MaxLines::LEAST;
};
// The user turned the lines between rows and columns on or off, in every view.
struct TableBordersSet {
  bool on = false;
};
// The user turned the recent values of the quick filter and the search on or
// off. While off, none is added and none shows, but those there are stay.
struct RecentShownSet {
  bool on = true;
};

using AppMsg =
    std::variant<AppStarted, ToBookmarks, ToExplorer, ToFiles, ToFilters, ToLog,
                 ToSave, ToSearch, ToStream, ToTime, EngineEvent,
                 RequestReplied, NewWindowPressed, NewWindowFailed, ForkArrived,
                 ForkFailed, SourceOpened, SourceClosed, MaxLinesSet,
                 TableBordersSet, RecentShownSet>;

}  // namespace iv::logcat
