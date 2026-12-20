# The screen of a terminal and the text on it: libvterm, the scrollback, the
# selection, the bytes that wait to be shown, and the quick commands. No Dear
# ImGui, no ADB, no threads but the feed's lock.
iv_add_module(iv_terminal_core
  SOURCES
    src/Emulator.cpp
    src/Feed.cpp
    src/Palette.cpp
    src/QuickCommands.cpp
    src/Scrollback.cpp
    src/Selection.cpp
    src/Utf8.cpp
  DEPS iv_base iv_libvterm iv_table_model)
