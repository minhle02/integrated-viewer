# The views of logcat: Dear ImGui, drawn from the UI kit. They read the app's
# state and send it messages, and keep none of their own but what is on screen.
iv_add_module(iv_logcat_ui
  SOURCES
    src/AppView.cpp
    src/BookmarkPanel.cpp
    src/CacheCheckDialog.cpp
    src/DetailPanel.cpp
    src/ExplorerPanel.cpp
    src/FieldDropDown.cpp
    src/FilesPanel.cpp
    src/FilterDialog.cpp
    src/FilterPanel.cpp
    src/Format.cpp
    src/LogcatWidgetView.cpp
    src/LogView.cpp
    src/QuickFilterBar.cpp
    src/RecentRows.cpp
    src/RowMenu.cpp
    src/RowSource.cpp
    src/RowTable.cpp
    src/SearchPanel.cpp
    src/StatusLine.cpp
    src/StreamControls.cpp
    src/StreamPanel.cpp
    src/TimeButton.cpp
    src/TopBar.cpp
  DEPS iv_logcat_app iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_logcat_ui PRIVATE iv_imgui)
