# The app layer of logcat: its state, messages and updates, on the Elm runtime.
# No Dear ImGui, and no calls to the operating system.
iv_add_module(iv_logcat_app
  SOURCES
    src/AppSettings.cpp
    src/AppUpdate.cpp
    src/EngineSource.cpp
    src/LoadBar.cpp
    src/LogcatEffects.cpp
    src/RecentList.cpp
    src/RecentMatch.cpp
    src/StreamSource.cpp
    src/bookmarks/BookmarkList.cpp
    src/bookmarks/BookmarksUpdate.cpp
    src/copy/CopyUpdate.cpp
    src/explorer/ExplorerRows.cpp
    src/explorer/ExplorerUpdate.cpp
    src/files/FilesUpdate.cpp
    src/filters/FilterChanges.cpp
    src/filters/FilterLayers.cpp
    src/filters/FilterRules.cpp
    src/filters/FiltersUpdate.cpp
    src/filters/RowColor.cpp
    src/log/EmptyLog.cpp
    src/log/LogUpdate.cpp
    src/rows/Highlighter.cpp
    src/rows/RowList.cpp
    src/rows/RowListUpdate.cpp
    src/rows/RowMarks.cpp
    src/rows/RowStyles.cpp
    src/rows/SelectedLines.cpp
    src/save/SaveUpdate.cpp
    src/search/SearchPattern.cpp
    src/search/SearchUpdate.cpp
    src/stream/StreamUpdate.cpp
    src/volumes/Volumes.cpp
  DEPS iv_kvstorage iv_logcat_core iv_logcat_api iv_mvu iv_ports
       iv_table_model)
