#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/logcat/api/Panel.h"
#include "iv/logcat/app/MaxLines.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/copy/CopyState.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/logcat/app/files/FilesState.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/log/LogState.h"
#include "iv/logcat/app/rows/RowMarks.h"
#include "iv/logcat/app/save/SaveState.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/logcat/app/time/TimeState.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// The source whose log shows, as SourceOpened gave it.
struct ShownSource {
  uint64_t source = 0U;
  uint64_t number = 0U;
  std::string title;
  std::vector<ports::FileRef> files;
  bool canSave = false;
};

// Everything the app shows and decides by. The log itself stays in the engine.
struct AppState {
  ExplorerState explorer;
  FilesState files;
  FiltersState filters;
  TimeState time;
  LogState log;
  SearchState search;
  SaveState save;
  BookmarksState bookmarks;
  CopyState copy;
  StreamState stream;
  // The number of the newest load asked for or heard of. The engine numbers its
  // loads from 1, one for each request that starts one, so the app knows a
  // load's number as it asks for it, and drops what is left of earlier loads.
  uint64_t run = 0U;
  // The same for the views of each panel, which the engine numbers from 0
  // within each load: a layer it takes gives a new view to the panels above it.
  // The app counts them as the engine takes the layers, and drops the events of
  // earlier views.
  std::array<uint64_t, PANEL_MAX> views{};
  // The rules the marks of the rows held were made with. When the filters give
  // others, the marks are made again.
  MarkRules marking;
  // What the status line says of a fork, such as why a capture was opened as a
  // file. It goes with the next load.
  std::optional<std::string> forkNote;
  // The source whose log shows. None: the user opened the log, or none is open.
  // To leave out some of its files, or to change their order, keeps it.
  std::optional<ShownSource> source;
  // The newest SourceOpened that the app has seen.
  uint64_t sourcesOpened = 0U;
  // By LogViewKind.
  MaxLinesOfViews maxLines{MaxLines::LEAST, MaxLines::LEAST};
  // Whether lines separate the rows and the columns, in every view.
  bool tableBorders = false;
};

}  // namespace iv::logcat
